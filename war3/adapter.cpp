#include "../pch.h"
#include "../engine/classic/object_abi.h"
#include <cstring>

// Optional test log. Never assume that a debugger is attached.
void SessionTrace(const char* message) {
  wchar_t path[MAX_PATH];
  const auto n = GetEnvironmentVariableW(L"SHW3_SESSION_LOG", path, MAX_PATH);
  if (!n || n >= MAX_PATH) return;
  const auto file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return;
  DWORD written;
  WriteFile(file, message, static_cast<DWORD>(strlen(message)), &written, nullptr);
  WriteFile(file, "\n", 1, &written, nullptr);
  CloseHandle(file);
}

namespace {
#include "../engine/classic/builds.inc"

  bool Validate(size_t base, const GameBuild& b) {
    // A matching timestamp and image size alone do not identify intact code.
    auto readableCode = [base, &b](size_t offset, size_t bytes) {
      if (offset >= b.imageSize || bytes > b.imageSize - offset) return false;
      const auto address = base + offset;
      MEMORY_BASIC_INFORMATION page{};
      if (!VirtualQuery(reinterpret_cast<void*>(address), &page, sizeof(page)) ||
          page.AllocationBase != reinterpret_cast<void*>(base) || page.State != MEM_COMMIT ||
          (page.Protect & PAGE_GUARD) ||
          !(page.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
        return false;
      return address - reinterpret_cast<size_t>(page.BaseAddress) <= page.RegionSize - bytes;
    };
    auto matches = [&](size_t offset, std::string_view bytes) {
      return readableCode(offset, bytes.size()) &&
        !memcmp(reinterpret_cast<const void*>(base + offset), bytes.data(), bytes.size());
    };
    auto calls = [&](size_t site, size_t target) {
      if (!readableCode(site, 5) || !readableCode(target, 1) || MemRead<BYTE>(base + site) != 0xe8)
        return false;
      int32_t displacement;
      memcpy(&displacement, reinterpret_cast<const void*>(base + site + 1), sizeof(displacement));
      return site + 5 + displacement == target;
    };
    const auto site = base + b.stringSite;
    if (!readableCode(b.stringSite, 5) || !readableCode(b.internString, 5) ||
        MemRead<BYTE>(site) != (sizeof(void*) == 8 ? 0xe9 : 0xe8) ||
        MemReadOffsetPtr<size_t>(site + 1) != base + b.internString) {
      SessionTrace("string interner mismatch");
      return false;
    }
    auto handler = b.update + b.framePrefix.size();
    if (!matches(b.update, b.framePrefix) || !calls(b.clockCall, b.clockSetter) ||
        (b.frameHandler && (!readableCode(handler, 4) || MemRead(base + handler) != base + b.frameHandler))) {
      SessionTrace("frame mismatch");
      OutputDebugStringA("ScriptHookWar3: frame mismatch\n");
      return false;
    }
#ifdef _M_X64
    if (!matches(b.reset, "\x48\x83\xec\x28\xb9\x05\x00\x00\x00"sv) ||
        !calls(b.reset + 9, b.getInstance) || !calls(0x1379446, 0x315090) ||
        !calls(0x1028060, b.reset) || !calls(0x10289f7, b.reset) ||
        !matches(b.lookupNative, b.lookupPrefix) || !calls(b.lookupCall, b.getInstance) ||
        !calls(0x13791b4, b.getInstance) ||
        !matches(0x1028b60, "\x8b\x49\x08\xe9"sv) ||
        MemReadOffsetPtr<size_t>(base + 0x1028b64) != base + 0x13791a0 ||
        MemRead(base + 0x1c03a08 + 12 * sizeof(size_t)) != base + b.update) {
      SessionTrace("x64 manager mismatch");
      return false;
    }
#else
    auto resetPrefix = b.stackGlobals ? "\x6a\x05"sv : "\xb9\x05\x00\x00\x00"sv;
    if (!matches(b.reset, resetPrefix) || !calls(b.reset + resetPrefix.size(), b.getInstance) ||
        !matches(b.lookupNative, b.lookupPrefix) || !calls(b.lookupCall, b.getInstance)) {
      SessionTrace("manager mismatch");
      OutputDebugStringA("ScriptHookWar3: JASS manager mismatch\n");
      return false;
    }
    if (b.timestamp == sessionTimestamp) {
      if (!(calls(0x11576fc, b.reverseInsert) && calls(0x115770a, b.assignName) &&
        matches(0x1157707, "\x89\x70\x14"sv) &&
        matches(0x115a1be, "\x8b\x88\x60\x28\x00\x00"sv) &&
        matches(0x1151441, "\x8b\x48\x14\x8b\x40\x08\x8b\x4c\x88\xfc"sv) &&
        calls(0x114f43a, 0x2bfb70) &&
        calls(0xe5f523, b.reset) && calls(0xe5fd9a, b.reset) &&
        calls(0xe5fec9, 0x114f240) &&
        calls(0x114f245, b.getInstance) &&
        matches(0x11588e3, "\x8b\x89\x80\x28\x00\x00"sv) &&
        MemRead(base + 0x1825828 + 12 * 4) == base + b.update)) return false;
    } else if (b.reverseInsert && (!calls(0x4d2cc4, b.reverseInsert) || !calls(0x4d2ccf, b.assignName)))
      return false;
#endif
    if (!matches(b.internCode, b.internPrefix) || !calls(b.internCall, b.internCode) ||
        !matches(b.codeName, b.namePrefix) || !calls(b.writeCodeCall, b.codeName) ||
        !matches(b.resolveCode, b.resolvePrefix) || !calls(b.readCodeCall, b.resolveCode)) {
      SessionTrace("code table mismatch");
      OutputDebugStringA("ScriptHookWar3: code table mismatch\n");
      return false;
    }
    return true;
  }
}

bool StartAdapter(size_t base) {
  SessionTrace("module");
  if (g_build) return false;
  // The module is already mapped by the Windows loader.
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != (sizeof(void*) == 8 ? IMAGE_FILE_MACHINE_AMD64 : IMAGE_FILE_MACHINE_I386) ||
      nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR_MAGIC) return false;
  for (const auto& build : builds) {
    if (nt->FileHeader.TimeDateStamp != build.timestamp ||
        nt->OptionalHeader.SizeOfImage != build.imageSize) continue;
    if (!Validate(base, build)) {
      SessionTrace("ABI mismatch");
      return false;
    }
    const bool installed = InstallSessionHooks(base, build);
    SessionTrace(installed ? "installed" : "install failed");
    return installed;
  }
  OutputDebugStringA("ScriptHookWar3: unsupported engine image\n");
  return false;
}
