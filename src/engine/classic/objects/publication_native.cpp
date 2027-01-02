#include "pch.h"
#include "engine/classic/objects/objects.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/objects/publication_native.h"
#include "engine/classic/detour.h"
#include "objects/rawcode.h"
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
    constexpr int unitUI = 1;

    // Caller-owned scratch storage for one native UnitUI row. All six
    // clients use three pointer-sized words. The key is borrowed until drop.
    struct UnitUiRow {
      Ptr storage[3]{};
      Ptr db;
      Ptr address() { return reinterpret_cast<Ptr>(storage); }

      UnitUiRow(Ptr db, int index) : db(db) { readRow(db, address(), index, unitUI); }
      UnitUiRow(const UnitUiRow&) = delete;
      UnitUiRow& operator=(const UnitUiRow&) = delete;
      ~UnitUiRow() { native<void(__thiscall*)(Ptr, Ptr)>(layout->drop)(db, address()); }

      int id() {
        auto text = native<const char*(__thiscall*)(Ptr, Ptr)>(layout->key)(db, address());
        return text ? objects::rawcode::toEngine(text) : 0;
      }
    };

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
      if (selection && db == selection->db && kind == unitUI &&
          reinterpret_cast<Ptr>(_ReturnAddress()) == g_engineBase + layout->countReturn)
        return 1;
      return countRows(db, kind);
    }
    Ptr __fastcall filteredRow(DB_THIS, Ptr out, int idx, int kind) {
      if (selection && db == selection->db && kind == unitUI &&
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
    using ExtendedPath = void(__cdecl*)(int, const char*, int, int, Ptr);
    FastPath fastPath;
    StackPath stackPath;
    ExtendedPath extendedPath;
    thread_local const Units* paths;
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
    void __cdecl filterExtended(int id, const char* path, int a, int b, Ptr p) {
      if (allowPath(id, _ReturnAddress()))
        extendedPath(id, path, a, b, p);
    }
  } // namespace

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
      return classic::AttachDetour(reinterpret_cast<PVOID*>(&original), reinterpret_cast<PVOID>(detour));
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
        classic::AttachDetour(reinterpret_cast<PVOID*>(&countRows), reinterpret_cast<PVOID>(filteredCount)) !=
            NO_ERROR ||
        classic::AttachDetour(reinterpret_cast<PVOID*>(&readRow), reinterpret_cast<PVOID>(filteredRow)) !=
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
      bool locate(const Units& units, std::map<int, int>& rows) {
        int count = countRows(db, unitUI);
        for (auto [id, distance] : units) {
          if (!distance || distance > count || UnitUiRow(db, count - distance).id() != id)
            break;
          rows.emplace(id, count - distance);
        }
        if (rows.size() == units.size()) return true;

        // Discard all hints on a miss. Later custom rows shadow stock entries.
        rows.clear();
        for (auto [id, _] : units) rows.emplace(id, -1);
        auto missing = rows.size();
        for (int i = count - 1; i >= 0; --i) {
          auto it = rows.find(UnitUiRow(db, i).id());
          if (it != rows.end() && it->second == -1) {
            it->second = i;
            if (!--missing) return true;
          }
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
    int profileColumn(Kind kind) { return profileKind(kind) == Kind::Ability ? 1 : 0; }
  } // namespace

  bool acceptsVersion(int version) {
    // The engine indexes a two-column compatibility table without bounds checks.
    if (version != 0 && version != 1) return false;
    const auto rva = definitions().acceptsVersion;
    switch (definitions().ruleAbi) {
    case RuleAbi::FastcallInt: return native<int(__fastcall*)(int)>(rva)(version) != 0;
    case RuleAbi::CdeclInt: return native<int(__cdecl*)(int)>(rva)(version) != 0;
    case RuleAbi::CdeclBool: return native<bool(__cdecl*)(int)>(rva)(version);
    }
    return false;
  }

  static Ptr lookup(Ptr table, Ptr offset, int id) {
    auto t = g_engineBase + table;
    auto hash = native<unsigned(__thiscall*)(int*)>(definitions().hash)(&id);
    auto mask = MemRead<unsigned>(t + definitions().maskWord * w);
    auto lists = MemRead(t + definitions().listsWord * w);
    if (!lists || mask > 65535)
      return 0;
    auto p = MemRead(lists + (definitions().bucketWords * (hash & mask) + definitions().headWord) * w);
    for (int i = 0; i < 65536 && intptr_t(p) > 0 && !(p & 1); ++i, p = MemRead(p + (offset + 1) * w))
      if (MemRead<int>(p + (offset + 4) * w) == id)
        return p;
    return 0;
  }
  Ptr find(Kind kind, int id) {
    return lookup(definitions().tables[kind], PublicationLayout::definitionLinkWord, id);
  }
  // 1.31 embeds the Profile after {next, key} in a chained map. Looking up
  // by scan here avoids a get-or-create miss for a secondary name cache.
  Ptr peekProfile(Kind kind, int id) {
    auto k = profileColumn(kind);
    auto profiles = std::get_if<InlineProfiles>(&layout->profiles);
    if (!profiles)
      return lookup(std::get<ProfilePools>(layout->profiles).tables[k], layout->profileLinkWord, id);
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
    void release(Ptr table, Ptr p) {
      auto t = g_engineBase + table;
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

  Ptr loadProfile(Kind kind, int id) { return get(layout->ui[profileColumn(kind)], id); }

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
      if (kind == Kind::Ability)
        native<Init>(profiles->destroyAbility)(ui);
      else
        reinterpret_cast<void(__thiscall*)(Ptr, int)>(
            MemRead(MemRead(ui) + profiles->unitDestructorSlot * w))(ui, 0);
      native<Init>(profiles->ctor[profileColumn(kind)])(ui);
      reinterpret_cast<void(__thiscall*)(Ptr, int)>(
          MemRead(MemRead(ui) + profiles->initializeSlot * w))(ui, id);
    } else
      release(std::get<ProfilePools>(layout->profiles).tables[profileColumn(kind)], ui);
    return loadProfile(kind, id) == ui;
  }

  // 1.24e optimized this internal call to use EAX/ESI and one callee-popped argument.
#ifndef _M_X64
  static __declspec(noinline) Ptr callItemEaxEsi(Ptr fn, int id, Ptr context, Ptr row) {
    Ptr result;
    __asm {
      mov esi, context
      mov eax, id
      push row
      call fn
      mov result, eax
    }
    return result;
  }
#endif

  struct ItemContext {
    alignas(16) unsigned char storage[ItemLayout::storage]{};
    Ptr db = 0;
    bool init() {
      auto sheet = openSheet("units\\ItemData");
      if (!sheet) return false;
      db = reinterpret_cast<Ptr>(storage);
      native<Init>(definitions().item.init)(db);
      const auto slot = definitions().item.bindSlot;
      reinterpret_cast<void(__thiscall*)(Ptr, Ptr)>(MemRead(MemRead(db) + slot * w))(db, sheet);
      return true;
    }
    ~ItemContext() {
      if (db)
        reinterpret_cast<void(__thiscall*)(Ptr, int)>(
            MemRead(MemRead(db) + definitions().destructorSlot * w))(db, 0);
    }
    Ptr build(int id, bool replacing) {
      const auto& a = definitions().item;
      auto key = objects::rawcode::fromEngine(id);
      Ptr storageRow[ItemLayout::rowWords]{};
      auto row = reinterpret_cast<Ptr>(storageRow);
      native<Ptr(__thiscall*)(Ptr, Ptr, const char*)>(a.row)(db, row, key.data());
      auto& count = *native<uint32_t*>(a.count);
      const auto before = count;
      Ptr result = 0;
      switch (a.call) {
#ifndef _M_X64
      case ItemCall::EaxEsi: result = callItemEaxEsi(g_engineBase + a.build, id, db, row); break;
#endif
      case ItemCall::Fastcall: result = native<Ptr(__fastcall*)(int, Ptr, Ptr)>(a.build)(id, db, row); break;
      case ItemCall::Cdecl: result = native<Ptr(__cdecl*)(int, Ptr, Ptr)>(a.build)(id, db, row); break;
      default: break;
      }
      native<void(__thiscall*)(Ptr, Ptr)>(a.drop)(db, row);
      if (!result || count != before + 1) return 0;
      // The pool's release operation does not update the random item enumeration count.
      if (replacing) count = before;
      return result;
    }
  };

  static bool rebuildDefinition(Ptr db, ItemContext& items, Record& record) {
    auto& [kind, id, body, ui] = record;
    // Native pools reuse the most recently returned slot on the six tested
    // builds. Check this after every rebuild, including keyed membership.
    if (body)
      release(definitions().tables[kind], body);
    Ptr next = 0;
    switch (kind) {
    case Kind::Unit: next = buildUnit(db, id); break;
    case Kind::Ability: next = get(definitions().ability, id); break;
    case Kind::Item: next = items.build(id, body != 0); break;
    default: return false;
    }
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
    ItemContext items;
    if (std::ranges::find(batch, Kind::Item, &Record::kind) != batch.end() && !items.init())
      return false;
    for (auto& r : batch)
      if (!rebuildDefinition(context.db, items, r))
        return false;
    for (auto& r : batch) {
      if (find(r.kind, r.id) != r.body)
        return false;
      if (!r.ui)
        r.ui = peekProfile(r.kind, r.id);
      if (!r.ui || (r.kind == Kind::Ability && MemRead(r.body + layout->abilityProfileWord * w) != r.ui))
        return false;
    }
    for (auto& r : refresh)
      if (peekProfile(r.kind, r.id) != r.ui)
        return false;
    return true;
  }
} // namespace classic::publication
