// The vcpkg Win32 StormLib build uses narrow file paths. Keep that ABI
// limited to this TU. Storm hosts mount an archive. CASC hosts serve declared files.
#undef UNICODE
#undef _UNICODE
#include <windows.h>
#define __STORMLIB_NO_STATIC_LINK__
#include <StormLib.h>
#include "engine/classic/objects/assets.h"
#include "engine/classic/detour.h"
#include <detours/detours.h>
#include <memory>
#include <atomic>
#include <cstring>

namespace classic {
  namespace {
    using Open = BOOL(WINAPI*)(const char*, DWORD, DWORD, HANDLE*);
    using Close = BOOL(WINAPI*)(HANDLE);
    // The executable host links Storm internally using caller cleanup.
    using OpenC = BOOL(__cdecl*)(const char*, DWORD, DWORD, HANDLE*);
    using CloseC = BOOL(__cdecl*)(HANDLE);
    OpenC openC;
    CloseC closeC;
    Close closeArchive;
    HANDLE mounted;
    char file[MAX_PATH];
    // 1.31 accepts a string view by value. Keep a private immutable copy
    // for reads on resource threads. Only declared SHW3 paths participate.
    struct Path {
      const char* text;
      size_t length;
    };
    using Files = std::vector<packages::Asset>;
    std::atomic<std::shared_ptr<const Files>> files;
    using Exists = int(__cdecl*)(Path, int, void*);
    using Load = bool(__cdecl*)(Path, void**, size_t*, size_t, int, void*, void*);
    using Alloc = void*(__stdcall*)(size_t, const char*, int, int);
    Exists exists;
    Load load;
    Alloc alloc;
    std::shared_ptr<const packages::Asset> asset(Path path) {
      if (!path.text || path.length < 6 || _strnicmp(path.text, "SHW3", 4))
        return {};
      auto list = files.load();
      if (list)
        for (const auto& entry : *list)
          if (path.length == entry.path.size() &&
              !_strnicmp(path.text, entry.path.data(), path.length))
            return {list, &entry};
      return {};
    }
    int __cdecl onExists(Path path, int flags, void* scope) {
      if (!scope && asset(path))
        return 1;
      return exists(path, flags, scope);
    }
    bool __cdecl onLoad(Path path, void** out, size_t* size, size_t tail, int flags, void* scope,
                        void* completion) {
      if (!scope && !completion && out && size) {
        if (auto entry = asset(path)) {
          const auto n = entry->bytes.size();
          *size = 0;
          *out = nullptr;
          if (tail > SIZE_MAX - n)
            return false;
          auto p = static_cast<char*>(alloc(n + tail, "SHW3", 0, 0));
          if (!p)
            return false;
          memcpy(p, entry->bytes.data(), n);
          memset(p + n, 0, tail);
          *out = p;
          *size = n;
          return true;
        }
      }
      return load(path, out, size, tail, flags, scope, completion);
    }
  } // namespace
  bool bindCasc(size_t fileExists, size_t fileRead, size_t fileAlloc) {
    exists = reinterpret_cast<Exists>(fileExists);
    load = reinterpret_cast<Load>(fileRead);
    alloc = reinterpret_cast<Alloc>(fileAlloc);
    return classic::AttachDetour(reinterpret_cast<PVOID*>(&exists), reinterpret_cast<PVOID>(onExists)) ==
               NO_ERROR &&
           classic::AttachDetour(reinterpret_cast<PVOID*>(&load), reinterpret_cast<PVOID>(onLoad)) ==
               NO_ERROR;
  }
  void bindArchive(size_t open, size_t close) {
    openC = reinterpret_cast<OpenC>(open);
    closeC = reinterpret_cast<CloseC>(close);
  }
  void unmountAssets() {
    if (load)
      files.store(nullptr);
    if (mounted && !(closeC ? closeC(mounted) : closeArchive(mounted)))
      return;
    mounted = nullptr;
    if (file[0])
      DeleteFileA(file);
    file[0] = 0;
  }
  bool mountAssets(const packages::Plan& plan) {
    size_t count = 0;
    for (auto& p : plan)
      count += p.assets.size();
    if (!count)
      return true;
    if (load) {
      auto list = std::make_shared<Files>();
      for (const auto& pkg : plan)
        for (const auto& [name, a] : pkg.assets)
          list->push_back(a);
      files.store(list);
      return true;
    }
    if (mounted || count > 4096)
      return false;
    Open open{};
    if (!openC) {
      auto storm = GetModuleHandleW(L"Storm.dll");
      if (!storm)
        return false;
      open = reinterpret_cast<Open>(GetProcAddress(storm, MAKEINTRESOURCEA(266)));
      closeArchive = reinterpret_cast<Close>(GetProcAddress(storm, MAKEINTRESOURCEA(252)));
      if (!open || !closeArchive)
        return false;
    }
    char temp[MAX_PATH];
    auto len = GetTempPathA(MAX_PATH, temp);
    if (!len || len >= MAX_PATH || !GetTempFileNameA(temp, "shw", 0, file))
      return false;
    HANDLE archive = nullptr;
    bool ok =
        SFileCreateArchive(file, MPQ_CREATE_ARCHIVE_V1, static_cast<DWORD>(count + 4), &archive);
    for (auto& p : plan)
      for (auto& [alias, asset] : p.assets) {
        if (!ok)
          break;
        HANDLE entry = nullptr;
        DWORD size = static_cast<DWORD>(asset.bytes.size());
        ok = SFileCreateFile(archive, asset.path.c_str(), 0, size, 0, 0, &entry);
        if (ok) {
          ok = SFileWriteFile(entry, asset.bytes.data(), size, 0);
          if (!SFileFinishFile(entry))
            ok = false;
        }
      }
    if (archive && !SFileCloseArchive(archive))
      ok = false;
    if (ok && (openC ? openC(file, 8, 0, &mounted) : open(file, 8, 0, &mounted)) && mounted)
      return true;
    unmountAssets();
    return false;
  }
} // namespace classic
