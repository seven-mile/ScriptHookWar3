#pragma once
#include "engine/classic/build.h"
#include "engine/classic/jass/agent.h"
#include "engine/classic/memory.h"
#include <cstring>
#include <climits>

namespace classic {
  inline size_t AbilityOwner(size_t ability) {
    // The fast owner cache can be empty even after EVENT_GAME_LOADED.
    if (auto unit = MemRead(ability + AbilityLayout::owner)) return unit;
    using Resolve = size_t (__thiscall*)(size_t);
    return reinterpret_cast<Resolve>(g_engineBase + g_build->ability.resolveOwner)(ability);
  }

  inline uint32_t AbilityId(size_t ability) {
    return MemRead<uint32_t>(ability + AbilityLayout::id);
  }

  // A visitor may stop early by returning false. Never mutate the native list
  // or run a Lua callback while borrowed pointers are live.
  template<class Visit> bool VisitAbilities(size_t unit, Visit visit) {
    const auto& layout = g_build->ability;
    using Resolve = size_t (__thiscall*)(size_t);
    const auto resolve = reinterpret_cast<Resolve>(g_engineBase + layout.resolveLink);
    auto link = unit + layout.head;
    // Detect cycles with a doubling checkpoint, without bounding the number of abilities.
    size_t checkpoint = 0, span = 1, remaining = 1;
    for (;;) {
      uint64_t tag;
      std::memcpy(&tag, reinterpret_cast<const void*>(link), sizeof tag);
      if (tag == UINT64_MAX) return true;
      const auto a = resolve(link);
      if (!a || a == checkpoint || AgentIdentity(a) != tag || AbilityOwner(a) != unit) return false;
      if (!visit(a)) return true;
      if (!--remaining) {
        checkpoint = a;
        span *= 2;
        remaining = span;
      }
      link = a + AbilityLayout::next;
    }
  }

  inline size_t AttachedUnit(size_t ability) {
    const auto unit = AbilityOwner(ability);
    bool found = false;
    if (unit) VisitAbilities(unit, [&](size_t a) {
      found = a == ability;
      return !found;
    });
    return found ? unit : 0;
  }

  struct AbilityCounts { int disabled, hidden; };

  inline AbilityCounts ReadCounts(size_t a) {
    return {MemRead<int>(a + AbilityLayout::disableCount), MemRead<int>(a + AbilityLayout::hideCount)};
  }

  // Use the engine's zero-crossing callbacks. The counters are shared with
  // other callers, so this can guard bounds but cannot establish ownership.
  inline bool ChangeAbility(size_t handle, bool disable, bool withHide) {
    const auto ability = BorrowAgent(handle);
    if (!ability) return false;
    const auto identity = AgentIdentity(ability);
    if (!AttachedUnit(ability)) return false;
    const auto before = ReadCounts(ability);
    const auto allowed = [disable](int n) { return disable ? n >= 0 && n < INT_MAX : n > 0; };
    if (!allowed(before.disabled) || (withHide && !allowed(before.hidden))) return false;
    const auto& layout = g_build->ability;
    const auto fn = g_engineBase + (disable ? layout.disable : layout.enable);
    if (layout.activation == ActivationAbi::ExtraFlag) {
      using Change = void (__thiscall*)(size_t, int, int, int);
      reinterpret_cast<Change>(fn)(ability, withHide, 1, 0);
    } else {
      using Change = void (__thiscall*)(size_t, int, int);
      reinterpret_cast<Change>(fn)(ability, withHide, 1);
    }
    const auto current = BorrowAgent(handle);
    if (!current || AgentIdentity(current) != identity) return false;
    const auto after = ReadCounts(current);
    const int delta = disable ? 1 : -1;
    return after.disabled == before.disabled + delta &&
           (!withHide || after.hidden == before.hidden + delta);
  }
}
