#include "pch.h"
#include "engine/classic/objects/objects.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/objects/publication_native.h"
#include <algorithm>
#include <detours/detours.h>
#include <intrin.h>
#include <map>
#include <type_traits>
#include <vector>

namespace classic::publication {
  namespace {
    constexpr Ptr w = sizeof(Ptr);
    template <class F> F native(Ptr rva) { return reinterpret_cast<F>(g_engineBase + rva); }
    const PublicationLayout* layout;
    const DefinitionLayout& definitions() { return *g_build->definitions; }
    using Init = void(__thiscall*)(Ptr);
    using Count = int(__thiscall*)(Ptr, int);
    using Row = Ptr(__thiscall*)(Ptr, Ptr, int, int);
    Count countRows;
    Row readRow;
    int rowId(Ptr db, int index, int kind) {
      Ptr words[3]{};
      auto p = reinterpret_cast<Ptr>(words);
      readRow(db, p, index, kind);
      auto text = native<const char*(__thiscall*)(Ptr, Ptr)>(layout->key)(db, p);
      uint32_t raw = 0;
      if (text && strlen(text) == 4) memcpy(&raw, text, sizeof raw);
      native<void(__thiscall*)(Ptr, Ptr)>(layout->drop)(db, p);
      return static_cast<int>(_byteswap_ulong(raw));
    }

    // Check the native keys independently for UnitData and UnitUI. A miss
    // leaves the entire pass on its original enumeration path.
    bool matches(Ptr db, int kind, int count, const Units& units) {
      for (auto [id, distance] : units)
        if (!distance || distance > count || rowId(db, count - distance, kind) != id)
          return false;
      return true;
    }

    struct Binding {
      Ptr db;
      const Units& units;
      std::vector<int> indices;
    };
    thread_local Binding* binding;
    bool narrowPaths;
    struct Filter {
      Ptr db;
      int index, hits;
    };
    thread_local Filter* selection;
#ifdef _M_X64
#define DB_THIS Ptr db
#else
// Match x86 thiscall with a fastcall detour. EDX is unused.
#define DB_THIS Ptr db, Ptr
#endif
    int __fastcall filteredCount(DB_THIS, int kind) {
      if (selection && db == selection->db && kind == 1 &&
          reinterpret_cast<Ptr>(_ReturnAddress()) == g_engineBase + layout->countReturn)
        return 1;
      int count = countRows(db, kind);
      if (binding && db == binding->db && kind == 0 && narrowPaths &&
          reinterpret_cast<Ptr>(_ReturnAddress()) == g_engineBase + layout->pathCountReturn) {
        auto& indices = binding->indices;
        indices.clear();
        if (matches(db, kind, count, binding->units)) {
          for (auto [id, distance] : binding->units) indices.push_back(count - distance);
          std::sort(indices.begin(), indices.end());
          return static_cast<int>(indices.size());
        }
      }
      return count;
    }
    Ptr __fastcall filteredRow(DB_THIS, Ptr out, int idx, int kind) {
      if (selection && db == selection->db && kind == 1 &&
          reinterpret_cast<Ptr>(_ReturnAddress()) == g_engineBase + layout->rowReturn) {
        ++selection->hits;
        idx = selection->index;
      }
      if (binding && db == binding->db && kind == 0 && static_cast<size_t>(idx) < binding->indices.size() &&
          reinterpret_cast<Ptr>(_ReturnAddress()) == g_engineBase + layout->pathRowReturn)
        idx = binding->indices[idx];
      return readRow(db, out, idx, kind);
    }
#undef DB_THIS
    // Binding a database enumerates pathing textures even before the first
    // Definition is built. Do not register unrelated buildings a second time.
    using FastPath = void(__fastcall*)(int, const char*, int, int);
    using StackPath = void(__cdecl*)(int, const char*, int, int);
    using ExtendedPath = void(__cdecl*)(int, const char*, int, int, Ptr);
    FastPath fastPath;
    StackPath stackPath;
    ExtendedPath extendedPath;
    bool allowPath(int id, void* caller) {
      return !binding || reinterpret_cast<Ptr>(caller) != g_engineBase + layout->pathReturn ||
             binding->units.contains(id);
    }
    void __fastcall filterFast(int id, const char* path, int a, int b) {
      if (allowPath(id, _ReturnAddress()))
        fastPath(id, path, a, b);
    }
    void __cdecl filterStack(int id, const char* path, int a, int b) {
      if (allowPath(id, _ReturnAddress()))
        stackPath(id, path, a, b);
    }
    void __cdecl filterExtended(int id, const char* path, int a, int b, Ptr p) {
      if (allowPath(id, _ReturnAddress()))
        extendedPath(id, path, a, b, p);
    }
  } // namespace

  // Validate the required call sites before installing the filters together.
  // The thread-local selectors are only set during synchronous native calls.
  bool install() {
    if (layout)
      return true;
    if (!g_build->view || !g_build->definitions || !g_build->publication)
      return false;
    const auto& l = *g_build->publication;
    auto calls = [](Ptr ret, Ptr target) {
      auto p = g_engineBase + ret;
      return MemRead<BYTE>(p - 5) == 0xe8 && MemReadOffsetPtr<Ptr>(p - 4) == g_engineBase + target;
    };
    if (!calls(l.countReturn, l.count) || !calls(l.rowReturn, l.row) || !calls(l.pathReturn, l.path))
      return false;
    narrowPaths = l.pathCountReturn && l.pathRowReturn &&
                  calls(l.pathCountReturn, l.count) && calls(l.pathRowReturn, l.row);
    countRows = native<Count>(l.count);
    readRow = native<Row>(l.row);
    if (DetourTransactionBegin() != NO_ERROR)
      return false;
    auto attach = [&](auto& original, auto detour) {
      original = native<std::remove_reference_t<decltype(original)>>(l.path);
      return DetourAttach(reinterpret_cast<PVOID*>(&original), reinterpret_cast<PVOID>(detour));
    };
    auto attachPath = [&]() -> LONG {
      switch (l.pathAbi) {
      case PathAbi::Fastcall4: return attach(fastPath, filterFast);
      case PathAbi::Cdecl4: return attach(stackPath, filterStack);
      case PathAbi::Cdecl5: return attach(extendedPath, filterExtended);
      }
      return ERROR_INVALID_PARAMETER;
    };
    if (DetourUpdateThread(GetCurrentThread()) != NO_ERROR ||
        DetourAttach(reinterpret_cast<PVOID*>(&countRows), reinterpret_cast<PVOID>(filteredCount)) !=
            NO_ERROR ||
        DetourAttach(reinterpret_cast<PVOID*>(&readRow), reinterpret_cast<PVOID>(filteredRow)) !=
            NO_ERROR ||
        attachPath() != NO_ERROR) {
      DetourTransactionAbort();
      return false;
    }
    if (DetourTransactionCommit() != NO_ERROR)
      return false;
    layout = &l;
    return true;
  }

  namespace {
    struct Context {
      alignas(16) unsigned char storage[DefinitionLayout::storage]{};
      Ptr db = 0;
      bool init(const Units& ids) {
        Ptr sheets[5]{};
        int i = 0;
        for (auto path : {"units\\UnitData", "units\\unitUI", "units\\UnitAbilities",
                          "units\\UnitWeapons", "units\\UnitBalance"}) {
          sheets[i] = openSheet(path);
          if (!sheets[i++])
            return false;
        }
        db = reinterpret_cast<Ptr>(storage);
        native<Init>(definitions().init)(db);
        Binding active{db, ids, {}};
        binding = &active;
        native<void(__thiscall*)(Ptr, Ptr, Ptr, Ptr, Ptr, Ptr)>(definitions().bind)(
            db, sheets[0], sheets[1], sheets[2], sheets[3], sheets[4]);
        binding = nullptr;
        return true;
      }
      ~Context() {
        if (db)
          reinterpret_cast<void(__thiscall*)(Ptr, int)>(
              MemRead(MemRead(db) + definitions().destructorSlot * w))(db, 0);
      }
      // Fall back to a reverse scan so later custom rows shadow stock entries.
      bool locate(const Units& units, std::map<int, int>& rows) {
        int count = countRows(db, 1);
        if (matches(db, 1, count, units)) {
          for (auto [id, distance] : units) rows.emplace(id, count - distance);
          return true;
        }
        for (auto [id, _] : units) rows.emplace(id, -1);
        auto missing = rows.size();
        for (int i = count - 1; i >= 0; --i) {
          auto it = rows.find(rowId(db, i, 1));
          if (it != rows.end() && it->second == -1) {
            it->second = i;
            --missing;
          }
          if (!missing)
            return true;
        }
        return false;
      }
      bool display(int index) {
        Filter only{db, index, 0};
        selection = &only;
        if (layout->globals == PublicationCall::Cdecl)
          native<void(__cdecl*)(Ptr)>(layout->display)(db);
        else
          native<void(__fastcall*)(Ptr)>(layout->display)(db);
        selection = nullptr;
        return only.hits == 1;
      }
    };
    Ptr pool(int k) {
      return k < 2 ? definitions().tables[k] : std::get<ProfilePools>(layout->profiles).tables[k - 2];
    }
  } // namespace

  Ptr find(int k, int id) {
    auto t = g_engineBase + pool(k);
    auto hash = native<unsigned(__thiscall*)(int*)>(definitions().hash)(&id);
    auto mask = MemRead<unsigned>(t + definitions().maskWord * w);
    auto lists = MemRead(t + definitions().listsWord * w);
    if (!lists || mask > 65535)
      return 0;
    auto p = MemRead(lists + (definitions().bucketWords * (hash & mask) + definitions().headWord) * w);
    auto offset = k < 2 ? layout->definitionLinkWord : layout->profileLinkWord;
    for (int i = 0; i < 65536 && intptr_t(p) > 0 && !(p & 1); ++i, p = MemRead(p + (offset + 1) * w))
      if (MemRead<int>(p + (offset + 4) * w) == id)
        return p;
    return 0;
  }
  // 1.31 embeds the Profile after {next, key} in a chained map. Looking up
  // by scan here avoids a get-or-create miss for a secondary name cache.
  Ptr peekProfile(int k, int id) {
    auto profiles = std::get_if<InlineProfiles>(&layout->profiles);
    if (!profiles)
      return find(k + 2, id);
    auto map = g_engineBase + profiles->maps[k];
    auto heads = MemRead(map + profiles->headsWord * w);
    auto count = MemRead<unsigned>(map);
    if (!heads || count > 65536)
      return 0;
    for (unsigned i = 0; i < count; ++i)
      for (auto node = MemRead(heads + i * w); node; node = MemRead(node))
        if (MemRead<int>(node + profiles->keyWord * w) == id)
          return node + profiles->payloadWord * w;
    return 0;
  }

  namespace {
    void release(int k, Ptr p) {
      auto t = g_engineBase + pool(k);
      reinterpret_cast<void(__thiscall*)(Ptr, Ptr)>(MemRead(MemRead(t)))(t, p);
    }
    Ptr buildUnit(Ptr db, int id) {
      auto build = definitions().build;
      return layout->globals == PublicationCall::Cdecl
          ? native<Ptr(__cdecl*)(Ptr, int)>(build)(db, id)
          : native<Ptr(__fastcall*)(Ptr, int)>(build)(db, id);
    }
    Ptr get(Ptr rva, int id) {
      return layout->globals == PublicationCall::Cdecl
          ? native<Ptr(__cdecl*)(int, int)>(rva)(id, 0)
          : native<Ptr(__fastcall*)(int, int)>(rva)(id, 0);
    }
  } // namespace

  Ptr loadProfile(int kind, int id) { return get(layout->ui[kind], id); }

  static bool refreshProfile(Record& record) {
    auto& [kind, id, body, ui] = record;
    // A miss must materialize only after the new source is visible.
    if (!ui) {
      ui = loadProfile(kind, id);
      return ui != 0;
    }
    if (auto profiles = std::get_if<InlineProfiles>(&layout->profiles)) {
      // Preserve the map node and links. Unit has a non-freeing virtual
      // destructor. Ability uses the destructor from the native map sweep.
      if (kind)
        native<Init>(profiles->destroyAbility)(ui);
      else
        reinterpret_cast<void(__thiscall*)(Ptr, int)>(
            MemRead(MemRead(ui) + profiles->unitDestructorSlot * w))(ui, 0);
      native<Init>(profiles->ctor[kind])(ui);
      reinterpret_cast<void(__thiscall*)(Ptr, int)>(
          MemRead(MemRead(ui) + profiles->initializeSlot * w))(ui, id);
    } else
      release(kind + 2, ui);
    return loadProfile(kind, id) == ui;
  }

  static bool rebuildDefinition(Ptr db, Record& record) {
    auto& [kind, id, body, ui] = record;
    // Native pools reuse the most recently returned slot on the six tested
    // builds. Check this after every rebuild, including keyed membership.
    if (body)
      release(kind, body);
    auto next = kind ? get(definitions().ability, id) : buildUnit(db, id);
    if (!body)
      body = next;
    return body && next == body && find(kind, id) == body;
  }

  bool rebuild(const Units& units, std::vector<Record>& batch,
               std::vector<Record>& refresh) {
    for (auto& r : refresh)
      if (!refreshProfile(r))
        return false;
    Context context;
    if (!units.empty()) {
      std::map<int, int> rows;
      if (!context.init(units) || !context.locate(units, rows))
        return false;
      for (const auto& [id, index] : rows)
        if (!context.display(index))
          return false;
    }
    for (auto& r : batch)
      if (!rebuildDefinition(context.db, r))
        return false;
    for (auto& r : batch) {
      if (find(r.kind, r.id) != r.body)
        return false;
      if (!r.ui)
        r.ui = peekProfile(r.kind, r.id);
      if (!r.ui || (r.kind && MemRead(r.body + layout->abilityProfileWord * w) != r.ui))
        return false;
    }
    for (auto& r : refresh)
      if (peekProfile(r.kind, r.id) != r.ui)
        return false;
    return true;
  }
} // namespace classic::publication
