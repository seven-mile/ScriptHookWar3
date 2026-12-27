#include "pch.h"
#include "engine/classic/objects/variant_native.h"
#include "engine/classic/objects/publication_native.h"
#include "engine/classic/ability.h"
#include "engine/classic/adapter.h"
#include <detours/detours.h>
#include <intrin.h>
#include <utility>

namespace classic {
  namespace {
    using Ptr = size_t;
    using Insert = Ptr(__thiscall*)(Ptr, Ptr, Ptr, Ptr);
    Insert insert;
    thread_local VariantRecord* building;
    constexpr auto kind = objects::Kind::Ability;
    constexpr auto word = sizeof(Ptr);

    Ptr table() { return g_engineBase + g_build->definitions->tables[kind]; }

    // Only the initial allocation of this builder belongs to us. Nested
    // lookups after allocation must keep using the public table.
#ifdef _M_X64
    Ptr allocate(Ptr db, Ptr hash, Ptr a, Ptr b) {
#else
    Ptr __fastcall allocate(Ptr db, Ptr, Ptr hash, Ptr a, Ptr b) {
#endif
      if (!building || db != table()) return insert(db, hash, a, b);
      auto& record = *building;
      building = nullptr;
      auto create = reinterpret_cast<Insert>(MemRead(MemRead(db) + word));
      return record.row = create(db, Ptr(record.bucket), a, b);
    }

    using FactoryFast = Ptr(__fastcall*)(Ptr, unsigned, Ptr, Ptr, Ptr);
    using FactoryStack = Ptr(__cdecl*)(Ptr, unsigned, Ptr, Ptr, Ptr);
    using LookupFast = Ptr(__fastcall*)(unsigned, int);
    using LookupStack = Ptr(__cdecl*)(unsigned, int);
    void* factory;
    void* lookup;
    struct Query {
      unsigned id;
      Ptr row;
      bool used = false;
    };
    thread_local Query* current;
    struct QueryScope {
      Query* previous;
      explicit QueryScope(Query* next) : previous(std::exchange(current, next)) {}
      ~QueryScope() { current = previous; }
    };

    Ptr lookupRow(unsigned id, int flag, Ptr caller) {
      if (current && !current->used && current->id == id &&
          caller == g_engineBase + g_build->variant.definitionReturn) {
        current->used = true;
        return current->row;
      }
      return g_build->stackGlobals ? LookupStack(lookup)(id, flag) : LookupFast(lookup)(id, flag);
    }
    Ptr __fastcall lookupFast(unsigned id, int flag) { return lookupRow(id, flag, Ptr(_ReturnAddress())); }
    Ptr __cdecl lookupStack(unsigned id, int flag) { return lookupRow(id, flag, Ptr(_ReturnAddress())); }

    // Nested factories begin at the public roots even when the outer
    // ability is still reading its private File.
    Ptr create(Ptr unit, unsigned id, Ptr item, Ptr flags, Ptr arg) {
      if (current) {
        QueryScope suspended(nullptr);
        return withPublicSource([&] { return create(unit, id, item, flags, arg); });
      }
      auto original = [&] {
        return g_build->stackGlobals ? FactoryStack(factory)(unit, id, item, flags, arg)
                                     : FactoryFast(factory)(unit, id, item, flags, arg);
      };
      if (!item) return original();
      bool invoked = false;
      auto ability = constructGrant(item, id, [&](Ptr row) {
        Query q{id, row};
        QueryScope active(&q);
        invoked = true;
        auto result = original();
        if (result && !q.used) SessionTrace("grant factory missed definition lookup");
        return result;
      });
      // A failed native creation must never be retried.
      return invoked ? ability : original();
    }
    Ptr __fastcall factoryFast(Ptr u, unsigned id, Ptr i, Ptr f, Ptr arg) { return create(u, id, i, f, arg); }
    Ptr __cdecl factoryStack(Ptr u, unsigned id, Ptr i, Ptr f, Ptr arg) { return create(u, id, i, f, arg); }

    Ptr sentinel(Ptr head) { return g_build->variant.taggedEnd ? head | 1 : ~head; }
  }

  bool attachVariants(size_t base, const GameBuild& build) {
    if (!build.definitions || !build.variant.insert) return true;
    insert = reinterpret_cast<Insert>(base + build.variant.insert);
    factory = reinterpret_cast<void*>(base + build.variant.factory);
    lookup = reinterpret_cast<void*>(base + build.definitions->ability);
    return DetourAttach(reinterpret_cast<PVOID*>(&insert), reinterpret_cast<PVOID>(allocate)) == NO_ERROR &&
           DetourAttach(&factory, build.stackGlobals ? PVOID(factoryStack) : PVOID(factoryFast)) == NO_ERROR &&
           DetourAttach(&lookup, build.stackGlobals ? PVOID(lookupStack) : PVOID(lookupFast)) == NO_ERROR;
  }

  bool ensurePublicAbility(uint32_t id) {
    // A ground item can be the very first consumer of this ability.
    // Establish its public row before installing any private source roots.
    return lookupRow(id, 0, 0) != 0;
  }

  constexpr auto cache = GameBuild::VariantLayout::cached;
  bool nativeOverride(Ptr a) {
    return g_build->variant.nativeCopy && MemRead(a + cache + word);
  }
  Ptr cachedDefinition(Ptr a) { return MemRead(a + cache); }
  void bindDefinition(Ptr a, Ptr row) { MemWrite<Ptr>(a + cache, row); }

  bool VariantRecord::release() {
    if (!row) return true;
    auto db = table();
    using Release = void(__thiscall*)(Ptr, Ptr);
    reinterpret_cast<Release>(MemRead(MemRead(db)))(db, row);
    row = 0;
    auto head = Ptr(bucket + 1);
    return bucket[1] == head && bucket[2] == sentinel(head) && publication::find(kind, id) == shared;
  }

  bool VariantRecord::rebuild(int key) {
    auto previous = row;
    if (building || !release()) return false;
    id = key;
    shared = publication::find(kind, id);
    if (!shared) return false;
    bucket[1] = Ptr(bucket + 1);
    bucket[2] = sentinel(bucket[1]);
    const auto& abi = g_build->variant;
    auto entry = g_engineBase + abi.build;
    building = this;
    auto result = abi.stackId ? reinterpret_cast<Ptr(__cdecl*)(int)>(entry)(id)
                              : reinterpret_cast<Ptr(__fastcall*)(int)>(entry)(id);
    building = nullptr;
    auto profile = g_build->publication->abilityProfileWord * word;
    auto keyOffset = (PublicationLayout::definitionLinkWord + 4) * word;
    return result && result == row && row == bucket[2] && row != shared &&
           (!previous || previous == row) && publication::find(kind, id) == shared &&
           MemRead<int>(row + keyOffset) == id && MemRead(row + profile) == MemRead(shared + profile);
  }
}
