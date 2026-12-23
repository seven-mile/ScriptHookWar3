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
    // Tables are ordered Unit Definition, Ability Definition, Unit Profile,
    // Ability Profile. 1.31 supplies inline profiles instead of pool tables.
    struct Layout {
      DWORD stamp;
      Ptr tables[4], hash, ui[2], ability;
      Ptr init, bind, build;
      Ptr display, count, row, drop, key, countReturn, rowReturn;
      Ptr path, pathReturn;
    };
    constexpr Layout layouts[] = {
#ifdef _M_X64
        {0x5cf873d1,
         {0x20bd9e0, 0x20b9b50},
         0x10d8e70,
         {0xc19a20, 0xc0b960},
         0x348970,
         0xdda160,
         0xdddd50,
         0xd26a20,
         0xd34d90,
         0xddd990,
         0xddd7b0,
         0xddcf70,
         0xde17f0,
         0xd34dc9,
         0xd34e63,
         0xc1cb90,
         0xde0e5f},
#else
        {0x448e538c,
         {0x870ac0, 0x86fd80, 0x86e7a8, 0x86e524},
         0x414d0,
         {0x111700, 0x1118d0},
         0x18c6c0,
         0x18e3f0,
         0x18fa20,
         0x1a55d0,
         0x1bf5a0,
         0x191f60,
         0x192000,
         0x1920e0,
         0x192f50,
         0x1bf5b3,
         0x1bf5d8,
         0x1121a0,
         0x190dd8},
        {0x4b88323b,
         {0xacb2b4, 0xacaca0, 0xacc72c, 0xacc754},
         0x4c9020,
         {0x32d3c0, 0x32d420},
         0x2669e0,
         0x257120,
         0x264360,
         0x2a7270,
         0x27b470,
         0x25c5f0,
         0x263a20,
         0x2534a0,
         0x260e50,
         0x27b48f,
         0x27b4b2,
         0x32da60,
         0x265594},
        {0x56bd0e1c,
         {0xbec470, 0xbecd28, 0xbe6114, 0xbe613c},
         0x17a710,
         {0x327020, 0x322c30},
         0x68edf0,
         0x682b00,
         0x693130,
         0x64e810,
         0x66ba00,
         0x691040,
         0x690f00,
         0x68b500,
         0x6983f0,
         0x66ba23,
         0x66ba51,
         0x335730,
         0x6944ac},
        {0x5ae8f617,
         {0xd3e8d8, 0xd3f048, 0xd3d410, 0xd3d2a8},
         0x55c860,
         {0x1c76b0, 0x1bfc80},
         0x2aefb0,
         0x2a71e0,
         0x2b3bf0,
         0x27c4c0,
         0x295070,
         0x2b19a0,
         0x2b1780,
         0x2adef0,
         0x2b8f10,
         0x295096,
         0x2950c1,
         0x1d26e0,
         0x2b612c},
        {0x5cf8737a,
         {0x1ab21f8, 0x1aaf8d4},
         0xefc930,
         {0xad5490, 0xacc050},
         0x2f1a00,
         0xc61830,
         0xc66b40,
         0xbc39b0,
         0xbcea30,
         0xc66780,
         0xc665f0,
         0xc65e10,
         0xc6a1b0,
         0xbcea58,
         0xbcea81,
         0xad7ff0,
         0xc695ba}
#endif
    };
    const Layout* layout;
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
      for (auto& l : layouts)
        if (l.stamp == g_build->timestamp) {
          auto calls = [](Ptr ret, Ptr target) {
            auto p = g_engineBase + ret;
            return MemRead<BYTE>(p - 5) == 0xe8 && MemReadOffsetPtr<Ptr>(p - 4) == g_engineBase + target;
          };
          if (!calls(l.countReturn, l.count) || !calls(l.rowReturn, l.row) ||
              !calls(l.pathReturn, l.path))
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
              DetourAttach(reinterpret_cast<PVOID*>(&countRows),
                           reinterpret_cast<PVOID>(filteredCount)) != NO_ERROR ||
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
      return false;
    }
    bool modern() { return g_build->source->api == SourceApi::SharedDb; }
    struct Context {
      alignas(16) unsigned char storage[0xc28]{};
      Ptr db = 0;
      bool init(const std::set<int>& ids) {
        Ptr sheets[5]{};
        auto open = g_build->source->slkOpen;
        int i = 0;
        for (auto path : {"units\\UnitData", "units\\unitUI", "units\\UnitAbilities",
                          "units\\UnitWeapons", "units\\UnitBalance"}) {
          sheets[i] = modern() ? native<Ptr(__cdecl*)(const char*)>(open)(path)
                      : g_build->stackGlobals
                          ? native<Ptr(__cdecl*)(const char*, int)>(open)(path, 0)
                          : native<Ptr(__fastcall*)(const char*, int)>(open)(path, 0);
          if (!sheets[i++])
            return false;
        }
        db = reinterpret_cast<Ptr>(storage);
        native<Init>(layout->init)(db);
        paths = &ids;
        native<void(__thiscall*)(Ptr, Ptr, Ptr, Ptr, Ptr, Ptr)>(layout->bind)(
            db, sheets[0], sheets[1], sheets[2], sheets[3], sheets[4]);
        paths = nullptr;
        return true;
      }
      ~Context() {
        if (db)
          reinterpret_cast<void(__thiscall*)(Ptr, int)>(MemRead(MemRead(db) + (modern() ? 0 : 3 * w)))(
              db, 0);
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
    Ptr find(int k, int id) {
      auto t = g_engineBase + layout->tables[k];
      auto hash = native<unsigned(__thiscall*)(int*)>(layout->hash)(&id);
      auto mask = MemRead<unsigned>(t + 9 * w);
      auto lists = MemRead(t + (g_build->stackGlobals ? 6 : 7) * w);
      if (!lists || mask > 65535)
        return 0;
      auto p = MemRead(lists + (3 * (hash & mask) + 2) * w);
      int offset = k < 2 ? 1 : 2;
      for (int i = 0; i < 65536 && intptr_t(p) > 0 && !(p & 1); ++i, p = MemRead(p + (offset + 1) * w))
        if (MemRead<int>(p + (offset + 4) * w) == id)
          return p;
      return 0;
    }
    // 1.31 embeds the Profile after {next, key} in a chained map. Looking up
    // by scan here avoids a get-or-create miss for a secondary name cache.
    Ptr peekProfile(int k, int id) {
      if (!modern())
        return find(k + 2, id);
      auto map =
          g_engineBase + (k ? (w == 8 ? 0x20bc660 : 0x1ab17b0) : (w == 8 ? 0x20bc640 : 0x1ab17a0));
      auto heads = MemRead(map + w);
      auto count = MemRead<unsigned>(map);
      if (!heads || count > 65536)
        return 0;
      for (unsigned i = 0; i < count; ++i)
        for (auto node = MemRead(heads + i * w); node; node = MemRead(node))
          if (MemRead<int>(node + w) == id)
            return node + 2 * w;
      return 0;
    }
    void release(int k, Ptr p) {
      auto t = g_engineBase + layout->tables[k];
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
        if (modern()) {
          // Preserve the map node and links. Unit has a non-freeing virtual
          // destructor. Ability uses the destructor from the native map sweep.
          if (kind)
            native<Init>(w == 8 ? 0xc05770 : 0xac5640)(ui);
          else
            reinterpret_cast<void(__thiscall*)(Ptr, int)>(MemRead(MemRead(ui) + w))(ui, 0);
          native<Init>(kind ? (w == 8 ? 0xc02f20 : 0xac2cd0) : (w == 8 ? 0xc03940 : 0xac3900))(ui);
          reinterpret_cast<void(__thiscall*)(Ptr, int)>(MemRead(MemRead(ui)))(ui, id);
        } else
          release(kind + 2, ui);
        return get(layout->ui[kind], id) == ui;
      }
      bool build(Ptr db) {
        // Native pools reuse the most recently returned slot on the six tested
        // builds. Check this after every rebuild, including keyed membership.
        release(kind, body);
        auto next = kind                    ? get(layout->ability, id)
                    : g_build->stackGlobals ? native<Ptr(__cdecl*)(Ptr, int)>(layout->build)(db, id)
                                            : native<Ptr(__fastcall*)(Ptr, int)>(layout->build)(db, id);
        return next == body && find(kind, id) == body;
      }
    };
  } // namespace
  Publication publishRecords(const objects::Source& source, const objects::Candidate& candidate,
                             const std::string (&map)[2]) {
    if (!install())
      return Publication::Rejected;
    auto& changes = candidate.changes;
    auto keys = changes.modified;
    keys.insert(changes.consumers.begin(), changes.consumers.end());
    std::vector<Record> batch;
    std::set<int> units;
    std::set<std::pair<int, int>> profiles;
    // Resolve existing nodes before switching sources. A typed reference can
    // point to a pseudo-unit (HERO) or a cold skill without a Definition.
    for (auto family : {objects::Kind::Ability, objects::Kind::Unit})
      for (auto& key : keys)
        if (key.kind == family) {
          int k = family == objects::Kind::Ability;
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
      if (r.kind && MemRead(r.body + 10 * w) != r.ui)
        return Publication::Fault;
    }
    for (auto& r : refresh)
      if (peekProfile(r.kind, r.id) != r.ui)
        return Publication::Fault;
    return Publication::Applied;
  }
} // namespace classic
