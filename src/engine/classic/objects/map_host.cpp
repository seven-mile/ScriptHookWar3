#include "pch.h"
#include "engine/classic/adapter.h"
#include "engine/classic/build.h"
#include "engine/classic/detour.h"
#include "engine/classic/memory.h"
#include "engine/classic/objects/assets.h"
#include "objects/source.h"
#include <bit>
#include "engine/classic/objects/objects.h"
#include <detours/detours.h>

namespace {
  void(__cdecl* clearLayers)();
  void __cdecl onClearLayers() {
    // Both ruleset selection and archive shutdown drop the balance layers.
    // Forget the previous baseline before any reads from the next mount.
    classic::objectSessionEnd();
    clearLayers();
  }
} // namespace

// Validate each backend against native call sites before the transaction commits.
bool AttachMapLayers(size_t base, const GameBuild& build) {
  const auto& objects = build.objects;
  auto calls = [base](size_t site, size_t target) {
    return MemRead<BYTE>(base + site) == 0xe8 &&
           MemReadOffsetPtr<size_t>(base + site + 1) == base + target;
  };
  const auto& f = *build.source;
  const size_t targets[]{f.slkOpen, f.slkClose, f.create, f.release, f.load,
                         f.keys, f.sections, f.count, f.value};
  for (size_t i = 0; i < std::size(targets); ++i)
    if (!calls(f.sites[i], targets[i])) return false;
  // Existing Win32 readers compare a byte offset, Win64 counts entries.
  auto pointerAt = [base](size_t operand) {
#ifdef _M_X64
    return MemReadOffsetPtr<size_t>(base + operand);
#else
    return MemRead(base + operand);
#endif
  };
  const auto count = sizeof(void*) == 8 ? f.profileCount : 4 * f.profileCount;
  if (!count || pointerAt(f.sites[9]) != base + f.paths ||
      MemRead<uint32_t>(base + f.pathCountSite) != count) return false;
  if (f.api == SourceApi::SharedDb) {
#ifdef _M_X64
    if (MemRead<uint32_t>(base + f.retainSite) != 0xb10f41f0) return false;
#else
    if (!calls(f.retainSite, f.copyDb)) return false;
#endif
  }

  if (std::holds_alternative<StormDll>(objects.assets)) return true;
  if (const auto* files = std::get_if<CascFiles>(&objects.assets))
    return pointerAt(files->streamOperand) == base + objects.streamVtable &&
           calls(files->existsCall, files->exists) && calls(files->readCall, files->read) &&
           calls(files->allocCall, files->alloc) &&
           classic::bindCasc(base + files->exists, base + files->read, base + files->alloc);

  const auto* archive = std::get_if<StormArchive>(&objects.assets);
  if (!archive || !calls(archive->openCall, archive->open) ||
      !calls(archive->closeCall, archive->close) ||
      !calls(archive->clearCalls[0], archive->clearLayers) ||
      !calls(archive->clearCalls[1], archive->clearLayers) ||
      pointerAt(archive->streamOperand) != base + objects.streamVtable ||
      memcmp(reinterpret_cast<void*>(base + archive->stackCleanup), "\x83\xc4\x14", 3))
    return false;
  classic::bindArchive(base + archive->open, base + archive->close);
  clearLayers = reinterpret_cast<decltype(clearLayers)>(base + archive->clearLayers);
  return classic::AttachDetour(reinterpret_cast<PVOID*>(&clearLayers),
                               reinterpret_cast<PVOID>(onClearLayers)) == NO_ERROR;
}

// Return the native handle. Snapshot readers release it directly, while
// the unit builder passes its sheets to the native database binding.
size_t classic::openSheet(const char* path) {
  const auto& source = *g_build->source;
  auto open = g_engineBase + source.slkOpen;
  switch (source.sheets) {
  case SheetAbi::Fastcall: return reinterpret_cast<size_t(__fastcall*)(const char*, int)>(open)(path, 0);
  case SheetAbi::Cdecl: return reinterpret_cast<size_t(__cdecl*)(const char*, int)>(open)(path, 0);
  case SheetAbi::CdeclPathOnly: return reinterpret_cast<size_t(__cdecl*)(const char*)>(open)(path);
  }
  return 0;
}

// Read the same typed grid used by the unit source constructor. Snapshot
// values synchronously; no SLK cell or file handle escapes into Lua.
namespace {
  const SourceBindings& nativeSource() { return *g_build->source; }

  bool ReadGameSheet(const std::string& path, objects::Source::Sheet& out, bool metadata) {
    using Dim = int(__thiscall*)(size_t);
    struct Cell {
      unsigned type;
      union {
        uint32_t bits;
        const char* text;
      };
    };
    using Get = const Cell*(__thiscall*)(size_t, int, int);
    const auto& bindings = nativeSource();
    auto table = classic::openSheet(path.c_str());
    if (!table)
      return false;
    struct Release {
      size_t table;
      ~Release() {
        if (nativeSource().sheets == SheetAbi::Fastcall) {
          reinterpret_cast<void(__fastcall*)(size_t)>(g_engineBase + nativeSource().slkClose)(table);
          return;
        }
        reinterpret_cast<void(__cdecl*)(size_t)>(
            g_engineBase + nativeSource().slkClose)(table);
      }
    } release{table};
    auto v = MemRead(table);
    if (v != g_engineBase + bindings.slkVtable)
      return false;
    auto cols = MemRead<Dim>(v + 3 * sizeof(size_t))(table), rows = MemRead<Dim>(v + 4 * sizeof(size_t))(table);
    auto cell = MemRead<Get>(v + 5 * sizeof(size_t));
    if (cols < 1 || rows < 2 || cols > 4096 || rows > 16000000 / cols)
      return false;
    std::vector<std::string> header(cols);
    for (int y = 0; y < rows; ++y) {
      objects::Source::Row row;
      std::string key;
      for (int x = 0; x < cols; ++x) {
        auto c = cell(table, x, y);
        if (!c)
          continue;
        std::string text;
        switch (c->type & 255) {
        case 'S':
          if (c->text)
            text = c->text;
          break;
        case 'I':
          text = std::to_string(int(c->bits));
          break;
        case 'F':
          text = std::format("{}", std::bit_cast<float>(c->bits));
          break;
        default:
          continue;
        }
        if (!y) {
          for (auto& ch : text)
            if (ch >= 'A' && ch <= 'Z')
              ch += 'a' - 'A';
          header[x] = std::move(text);
        } else if (!header[x].empty()) {
          if (!x)
            key = text;
          row[header[x]] = std::move(text);
        }
      }
      if (!key.empty() && (metadata || key.size() == 4))
        out.insert_or_assign(key, std::move(row));
    }
    OutputDebugStringA(
        std::format("SHW3 sheet {} {}x{} ids {}\n", path, cols, rows, out.size()).c_str());
    SessionTrace(std::format("sheet {} {}", path, out.size()).c_str());
    return !out.empty();
  }

  // TXT consumers changed from a raw pointer to a two-word shared owner
  // passed by value. Each native consumes its argument, even on failure.
  struct SharedDb {
    size_t object, control;
  };
  template <SourceApi Api> struct ProfileReader {
    static constexpr bool Shared = Api == SourceApi::SharedDb;
    static constexpr bool Fast = Api == SourceApi::Fastcall;
    template <typename R, typename... Args>
    using Fn = std::conditional_t<Fast, R(__fastcall*)(Args...), R(__cdecl*)(Args...)>;
    using Db = std::conditional_t<Shared, SharedDb, size_t>;
    Db db{};
    objects::Source::Profile& profile;
    const char* section{};
    bool ok = true;

    Db argument() {
      if constexpr (Shared) {
#ifdef _M_X64
        // The Win64 caller inlines the retain. We hold a strong reference
        // for the whole enumeration. Each by-value callee releases its copy.
        if (db.control) InterlockedIncrement(reinterpret_cast<volatile LONG*>(db.control + 8));
        return db;
#else
        SharedDb copy{};
        using Copy = SharedDb*(__thiscall*)(SharedDb*, const SharedDb*);
        reinterpret_cast<Copy>(g_engineBase + nativeSource().copyDb)(&copy, &db);
        return copy;
#endif
      } else
        return db;
    }
    static void __fastcall fastField(const char* key, const char* value, ProfileReader* self) {
      field(key, value, self);
    }
    static void __fastcall fastRow(const char* id, ProfileReader* self) { row(id, self); }
    static void __cdecl field(const char* key, const char*, ProfileReader* self) {
      if (!self->ok || !key)
        return;
      using Count = Fn<int, Db, const char*, const char*>;
      using Get = Fn<const char*, Db, const char*, const char*, int>;
      auto count = reinterpret_cast<Count>(g_engineBase + nativeSource().count);
      auto get = reinterpret_cast<Get>(g_engineBase + nativeSource().value);
      auto n = count(self->argument(), self->section, key);
      if (n <= 0 || n > 65536) {
        self->ok = false;
        return;
      }
      std::string name = key;
      for (auto& c : name)
        if (c >= 'A' && c <= 'Z')
          c += 'a' - 'A';
      auto& parts = self->profile[self->section][name];
      if (!parts.empty())
        return;
      for (int i = 0; i < n; i++) {
        auto s = get(self->argument(), self->section, key, i);
        parts.emplace_back(s ? s : "");
      }
    }
    static void __cdecl row(const char* id, ProfileReader* self) {
      if (!id || strlen(id) != 4 || !self->ok)
        return;
      self->section = id;
      using Field = Fn<void, const char*, const char*, ProfileReader*>;
      using Fields = Fn<void, Db, const char*, Field, ProfileReader*>;
      auto visit = reinterpret_cast<Fields>(g_engineBase + nativeSource().keys);
      if constexpr (Fast) visit(self->argument(), id, fastField, self);
      else visit(self->argument(), id, field, self);
    }
    ~ProfileReader() {
      if constexpr (Shared) {
        SharedDb empty{};
        using Move = SharedDb*(__thiscall*)(SharedDb*, SharedDb*);
        reinterpret_cast<Move>(g_engineBase + nativeSource().release)(&db, &empty);
      } else if (db)
        reinterpret_cast<Fn<void, Db>>(g_engineBase + nativeSource().release)(db);
    }
    bool read() {
      if constexpr (Shared) {
        reinterpret_cast<SharedDb*(__cdecl*)(SharedDb*)>(g_engineBase + nativeSource().create)(&db);
        if (!db.object)
          return false;
      } else {
        db = reinterpret_cast<size_t(__cdecl*)()>(g_engineBase + nativeSource().create)();
        if (!db)
          return false;
      }
      // Same order as the native profile pass. The shared database stays
      // private throughout enumeration, including nested value queries.
      auto paths = reinterpret_cast<const char* const*>(g_engineBase + nativeSource().paths);
      for (size_t i = 0; i < nativeSource().profileCount; ++i) {
        if constexpr (Shared) {
          using Load = void(__cdecl*)(Db, const char*, int, int);
          reinterpret_cast<Load>(g_engineBase + nativeSource().load)(argument(), paths[i], 0, 0);
        } else {
          using Load = Fn<int, Db, const char*, int>;
          reinterpret_cast<Load>(g_engineBase + nativeSource().load)(argument(), paths[i], 0);
        }
      }
      using Row = Fn<void, const char*, ProfileReader*>;
      using Rows = Fn<void, Db, Row, ProfileReader*>;
      auto visit = reinterpret_cast<Rows>(g_engineBase + nativeSource().sections);
      if constexpr (Fast) visit(argument(), fastRow, this);
      else visit(argument(), row, this);
      const auto msg = std::format("SHW3 profiles {} {}\n", profile.size(), ok);
      OutputDebugStringA(msg.c_str());
      SessionTrace(msg.c_str());
      return ok && !profile.empty();
    }
  };
  bool readProfiles(objects::Source::Profile& profile) {
    if (nativeSource().api == SourceApi::SharedDb)
      return ProfileReader<SourceApi::SharedDb>{{}, profile}.read();
    if (nativeSource().api == SourceApi::Fastcall) return ProfileReader<SourceApi::Fastcall>{{}, profile}.read();
    return ProfileReader<SourceApi::Cdecl>{{}, profile}.read();
  }
} // namespace
const objects::Source::Backend& GameSource() {
  static const objects::Source::Backend backend{ReadGameSheet, readProfiles};
  return backend;
}
