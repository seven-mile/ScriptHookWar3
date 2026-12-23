#include "pch.h"
#include "engine/classic/objects/objects.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "objects/map_wire.h"
#include <detours/detours.h>
#include <intrin.h>
#include <map>
#include <type_traits>
#include <vector>

namespace classic {
  namespace {
    using Ptr = size_t;
    constexpr Ptr w = sizeof(Ptr);
    template <class F> F native(Ptr rva) { return reinterpret_cast<F>(g_engineBase + rva); }
    const PublicationLayout* layout;
    const DefinitionLayout& definitions() { return *g_build->definitions; }
    using Init = void(__thiscall*)(Ptr);
    using Count = int(__thiscall*)(Ptr, int);
    using Row = Ptr(__thiscall*)(Ptr, Ptr, int, int);
    Count countRows;
    Row readRow;
    struct Filter {
      Ptr db;
      int index, hits;
    };
    thread_local Filter* selection;
#ifdef _M_X64
#define DB_THIS Ptr db
#else
#define DB_THIS Ptr db, Ptr
#endif
    int __fastcall filteredCount(DB_THIS, int kind) {
      if (selection && db == selection->db && kind == 1 &&
          reinterpret_cast<Ptr>(_ReturnAddress()) == g_engineBase + layout->countReturn)
        return 1;
      return countRows(db, kind);
    }
    Ptr __fastcall filteredRow(DB_THIS, Ptr out, int idx, int kind) {
      if (selection && db == selection->db && kind == 1 &&
          reinterpret_cast<Ptr>(_ReturnAddress()) == g_engineBase + layout->rowReturn) {
        ++selection->hits;
        idx = selection->index;
      }
      return readRow(db, out, idx, kind);
    }
#undef DB_THIS
    // Binding a database enumerates pathing textures even before the first
    // Definition is built. Do not register unrelated buildings a second time.
    using FastPath = void(__fastcall*)(int, const char*, int, int);
    using StackPath = void(__cdecl*)(int, const char*, int, int);
    using SharedPath = void(__cdecl*)(int, const char*, int, int, Ptr);
    FastPath fastPath;
    StackPath stackPath;
    SharedPath sharedPath;
    thread_local const std::set<int>* paths;
    bool allowPath(int id, void* caller) {
      return !paths || reinterpret_cast<Ptr>(caller) != g_engineBase + layout->pathReturn ||
             paths->contains(id);
    }
    void __fastcall filterFast(int id, const char* path, int a, int b) {
      if (allowPath(id, _ReturnAddress()))
        fastPath(id, path, a, b);
    }
    void __cdecl filterStack(int id, const char* path, int a, int b) {
      if (allowPath(id, _ReturnAddress()))
        stackPath(id, path, a, b);
    }
    void __cdecl filterShared(int id, const char* path, int a, int b, Ptr p) {
      if (allowPath(id, _ReturnAddress()))
        sharedPath(id, path, a, b, p);
    }
    // Validate all three call sites before installing the filters together.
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
      countRows = native<Count>(l.count);
      readRow = native<Row>(l.row);
      if (DetourTransactionBegin() != NO_ERROR)
        return false;
      auto attach = [&](auto& original, auto detour) {
        original = native<std::remove_reference_t<decltype(original)>>(l.path);
        return DetourAttach(reinterpret_cast<PVOID*>(&original), reinterpret_cast<PVOID>(detour));
      };
      if (DetourUpdateThread(GetCurrentThread()) != NO_ERROR ||
          DetourAttach(reinterpret_cast<PVOID*>(&countRows), reinterpret_cast<PVOID>(filteredCount)) !=
              NO_ERROR ||
          DetourAttach(reinterpret_cast<PVOID*>(&readRow), reinterpret_cast<PVOID>(filteredRow)) !=
              NO_ERROR ||
          (g_build->source->api == SourceApi::SharedDb ? attach(sharedPath, filterShared)
           : g_build->stackGlobals                     ? attach(stackPath, filterStack)
                                                       : attach(fastPath, filterFast)) != NO_ERROR) {
        DetourTransactionAbort();
        return false;
      }
      if (DetourTransactionCommit() != NO_ERROR)
        return false;
      layout = &l;
      return true;
    }
    struct Context {
      alignas(16) unsigned char storage[DefinitionLayout::storage]{};
      Ptr db = 0;
      bool init(const std::set<int>& ids) {
        Ptr sheets[5]{};
        auto open = g_build->source->slkOpen;
        int i = 0;
        for (auto path : {"units\\UnitData", "units\\unitUI", "units\\UnitAbilities",
                          "units\\UnitWeapons", "units\\UnitBalance"}) {
          sheets[i] = g_build->source->api == SourceApi::SharedDb
                          ? native<Ptr(__cdecl*)(const char*)>(open)(path)
                      : g_build->stackGlobals
                          ? native<Ptr(__cdecl*)(const char*, int)>(open)(path, 0)
                          : native<Ptr(__fastcall*)(const char*, int)>(open)(path, 0);
          if (!sheets[i++])
            return false;
        }
        db = reinterpret_cast<Ptr>(storage);
        native<Init>(definitions().init)(db);
        paths = &ids;
        native<void(__thiscall*)(Ptr, Ptr, Ptr, Ptr, Ptr, Ptr)>(definitions().bind)(
            db, sheets[0], sheets[1], sheets[2], sheets[3], sheets[4]);
        paths = nullptr;
        return true;
      }
      ~Context() {
        if (db)
          reinterpret_cast<void(__thiscall*)(Ptr, int)>(
              MemRead(MemRead(db) + definitions().destructorSlot * w))(db, 0);
      }
      // One reverse scan. Later custom rows shadow stock entries.
      bool locate(std::map<int, int>& rows) {
        auto missing = rows.size();
        for (int i = countRows(db, 1) - 1; i >= 0; --i) {
          Ptr words[3]{};
          auto p = reinterpret_cast<Ptr>(words);
          readRow(db, p, i, 1);
          auto text = native<const char*(__thiscall*)(Ptr, Ptr)>(layout->key)(db, p);
          if (text && strlen(text) == 4) {
            uint32_t raw;
            memcpy(&raw, text, sizeof raw);
            auto it = rows.find(static_cast<int>(_byteswap_ulong(raw)));
            if (it != rows.end() && it->second == -1) {
              it->second = i;
              --missing;
            }
          }
          native<void(__thiscall*)(Ptr, Ptr)>(layout->drop)(db, p);
          if (!missing)
            return true;
        }
        return false;
      }
      bool display(int index) {
        Filter only{db, index, 0};
        selection = &only;
        if (g_build->stackGlobals)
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
    void release(int k, Ptr p) {
      auto t = g_engineBase + pool(k);
      reinterpret_cast<void(__thiscall*)(Ptr, Ptr)>(MemRead(MemRead(t)))(t, p);
    }
    Ptr get(Ptr rva, int id) {
      return g_build->stackGlobals ? native<Ptr(__cdecl*)(int, int)>(rva)(id, 0)
                                   : native<Ptr(__fastcall*)(int, int)>(rva)(id, 0);
    }
    struct Record {
      int kind, id;
      Ptr body = 0, ui = 0;
      bool profile() {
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
        return get(layout->ui[kind], id) == ui;
      }
      bool build(Ptr db) {
        // Native pools reuse the most recently returned slot on the six tested
        // builds. Check this after every rebuild, including keyed membership.
        release(kind, body);
        auto next = kind ? get(definitions().ability, id)
                    : g_build->stackGlobals
                        ? native<Ptr(__cdecl*)(Ptr, int)>(definitions().build)(db, id)
                        : native<Ptr(__fastcall*)(Ptr, int)>(definitions().build)(db, id);
        return next == body && find(kind, id) == body;
      }
    };
  } // namespace
  Publication publishRecords(const objects::Source& source, const objects::Candidate& candidate,
                             const objects::ByKind<std::string>& map) {
    auto& changes = candidate.changes;
    auto keys = changes.modified;
    keys.insert(changes.consumers.begin(), changes.consumers.end());
    // The native rebuild order and table columns are independent of the
    // editable file catalog. Never silently skip an unsupported consumer.
    struct Pass { objects::Kind kind; int column; };
    constexpr Pass passes[] = {{objects::Kind::Ability, 1}, {objects::Kind::Unit, 0}};
    for (const auto& key : keys) {
      bool supported = false;
      for (auto pass : passes)
        if (pass.kind == key.kind) supported = true;
      if (!supported)
        return Publication::Rejected;
    }
    if (!install())
      return Publication::Rejected;
    std::vector<Record> batch;
    std::set<int> units;
    std::set<std::pair<int, int>> profiles;
    // Resolve existing nodes before switching sources. A typed reference can
    // point to a pseudo-unit (HERO) or a cold skill without a Definition.
    for (auto [family, k] : passes)
      for (auto& key : keys)
        if (key.kind == family) {
          int id = _byteswap_ulong(objects::wire::literal(key.id));
          auto body = find(k, id);
          if (!body && !k && changes.modified.contains(key))
            return Publication::Rejected;
          if (body && !k)
            units.insert(id);
          auto ui = peekProfile(k, id);
          if (!ui && body)
            ui = get(layout->ui[k], id);
          if (body && !ui)
            return Publication::Rejected;
          if (ui)
            profiles.emplace(k, id);
          // GetObjectName can cache the name of a skill in a unit Profile.
          if (k && peekProfile(0, id))
            profiles.emplace(0, id);
          if (body)
            batch.push_back({k, id, body, ui});
        }
    std::vector<Record> refresh;
    for (auto [kind, id] : profiles) {
      auto ui = peekProfile(kind, id);
      if (!ui)
        return Publication::Rejected;
      refresh.push_back({kind, id, 0, ui});
    }
    if (!activateSource(source, candidate.edits, map, true))
      return Publication::Rejected;
    // Past this point an engine failure can leave partially rebuilt records.
    // The caller blocks further publication until World teardown.
    for (auto& r : refresh)
      if (!r.profile())
        return Publication::Fault;
    Context context;
    if (!units.empty()) {
      std::map<int, int> rows;
      for (int id : units)
        rows.emplace(id, -1);
      if (!context.init(units) || !context.locate(rows))
        return Publication::Fault;
      for (const auto& [id, index] : rows)
        if (!context.display(index))
          return Publication::Fault;
    }
    for (auto& r : batch)
      if (!r.build(context.db))
        return Publication::Fault;
    for (auto& r : batch) {
      if (find(r.kind, r.id) != r.body)
        return Publication::Fault;
      if (r.kind && MemRead(r.body + layout->abilityProfileWord * w) != r.ui)
        return Publication::Fault;
    }
    for (auto& r : refresh)
      if (peekProfile(r.kind, r.id) != r.ui)
        return Publication::Fault;
    return Publication::Applied;
  }
} // namespace classic
