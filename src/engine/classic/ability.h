#pragma once
#include "engine/classic/build.h"
#include "engine/classic/jass/agent.h"
#include "engine/classic/memory.h"
#include <cstring>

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
}
