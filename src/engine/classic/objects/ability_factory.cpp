#include "pch.h"
#include "engine/classic/objects/variant_native.h"
#include "engine/classic/inventory.h"
#include "engine/classic/adapter.h"
#include "engine/classic/detour.h"
#include <detours/detours.h>
#include <intrin.h>
#include <utility>

namespace classic {
  namespace {
    using Ptr = size_t;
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
          caller == g_engineBase + g_build->abilityFactory.definitionReturn) {
        current->used = true;
        return current->row;
      }
      return g_build->stackGlobals ? LookupStack(lookup)(id, flag) : LookupFast(lookup)(id, flag);
    }
    Ptr __fastcall lookupFast(unsigned id, int flag) { return lookupRow(id, flag, Ptr(_ReturnAddress())); }
    Ptr __cdecl lookupStack(unsigned id, int flag) { return lookupRow(id, flag, Ptr(_ReturnAddress())); }

    // Nested factories begin at the public roots even when the outer
    // ability is still reading its private File.
    Ptr create(Ptr unit, unsigned id, Ptr item, Ptr flags, Ptr arg, std::optional<unsigned> index = {}) {
      if (current) {
        QueryScope suspended(nullptr);
        return withPublicSource([&] { return create(unit, id, item, flags, arg, index); });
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
      }, index);
      // A failed native creation must never be retried.
      return invoked ? ability : original();
    }
    Ptr __fastcall factoryFast(Ptr u, unsigned id, Ptr i, Ptr f, Ptr arg) { return create(u, id, i, f, arg); }
    Ptr __cdecl factoryStack(Ptr u, unsigned id, Ptr i, Ptr f, Ptr arg) { return create(u, id, i, f, arg); }

  }

  size_t createGrant(size_t unit, uint32_t id, size_t item, unsigned slot, unsigned index) {
    // Same notification bracket and zero-based inventory slot as the wear loop.
    auto notify = [&](size_t rva) {
      if (g_build->stackGlobals) reinterpret_cast<void(__cdecl*)(size_t)>(g_engineBase + rva)(unit);
      else reinterpret_cast<void(__thiscall*)(size_t)>(g_engineBase + rva)(unit);
    };
    notify(g_build->grantOps.begin);
    auto a = create(unit, id, item, 0, slot, index);
    if (a) {
      auto tag = AgentIdentity(a);
      auto link = Grants::slots(item) + index * g_build->inventory.stride;
      std::memcpy(reinterpret_cast<void*>(link), &tag, sizeof tag);
    }
    notify(g_build->grantOps.end);
    return a;
  }

  bool attachAbilityFactory(size_t base, const GameBuild& build) {
    if (!build.definitions || !build.abilityFactory.create) return true;
    factory = reinterpret_cast<void*>(base + build.abilityFactory.create);
    lookup = reinterpret_cast<void*>(base + build.definitions->ability);
    return classic::AttachDetour(&factory, build.stackGlobals ? PVOID(factoryStack) : PVOID(factoryFast)) == NO_ERROR &&
           classic::AttachDetour(&lookup, build.stackGlobals ? PVOID(lookupStack) : PVOID(lookupFast)) == NO_ERROR;
  }

  bool ensurePublicAbility(uint32_t id) {
    // A ground item can be the very first consumer of this ability.
    // Establish its public row before installing any private source roots.
    return lookupRow(id, 0, 0) != 0;
  }
}
