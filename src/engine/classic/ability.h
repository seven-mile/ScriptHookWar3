#pragma once
#include "engine/classic/build.h"
#include "engine/classic/jass/agent.h"
#include "engine/classic/memory.h"
#include "engine/classic/jass/call.h"
#include "engine/classic/objects/objects.h"
#include "objects/rawcode.h"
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

  inline bool Ordinary(uint32_t id) {
    return abilityKind(id) == AbilityKind::Ordinary;
  }

  inline size_t InventorySlot(size_t unit) {
    return unit ? MemRead(unit + g_build->inventory.component) : 0;
  }

  // ID-based natives are only unambiguous for a single exact match.
  inline bool UniqueAbility(size_t unit, uint32_t id, size_t& match) {
    match = 0;
    bool duplicate = false;
    return VisitAbilities(unit, [&](size_t a) {
      if (AbilityId(a) != id) return true;
      if (match) duplicate = true;
      match = a;
      return !duplicate;
    }) && !duplicate;
  }

  inline size_t AddAbility(size_t handle, uint32_t id) {
    auto unit = BorrowAgent(handle);
    size_t match;
    if (!unit) return 0;
    const auto kind = abilityKind(id);
    if (kind == AbilityKind::Inventory) {
      if (InventorySlot(unit)) return 0; // Includes technology-locked racial backpacks.
    } else if (kind != AbilityKind::Ordinary) return 0;
    if (!UniqueAbility(unit, id, match) || match) return 0;
    const auto identity = AgentIdentity(unit);
    if (!CallFn<bool>("UnitAddAbility", handle, id)) return 0;
    unit = BorrowAgent(handle);
    if (!unit || AgentIdentity(unit) != identity || !UniqueAbility(unit, id, match) || !match) return 0;
    if (kind == AbilityKind::Inventory && InventorySlot(unit) != match) return 0;
    return match;
  }

  inline size_t UniqueOwnerHandle(size_t a) {
    const auto unit = AttachedUnit(a);
    const auto id = AbilityId(a);
    size_t match;
    if (!unit || !UniqueAbility(unit, id, match) || match != a) return 0;
    // AInv can resolve a different rawcode (e.g. Aihn). Only edit the
    // attached inventory by its own ID, never by a caller-supplied alias.
    if (AgentClassId(a) == 'AInv') {
      if (InventorySlot(unit) != a) return 0;
    } else if (!Ordinary(id)) return 0;
    const auto handle = AgentToHandle(unit);
    return handle && BorrowAgent(handle) == unit ? handle : 0;
  }

  inline bool RemoveAbility(size_t a) {
    const auto handle = UniqueOwnerHandle(a);
    return handle && CallFn<bool>("UnitRemoveAbility", handle, AbilityId(a));
  }

  inline int AbilityLevel(size_t a) {
    return MemRead<int>(a + AbilityLayout::level) + 1;
  }

  inline int SetAbilityLevel(size_t a, int level) {
    const auto handle = UniqueOwnerHandle(a);
    if (!handle) return 0;
    const auto id = AbilityId(a);
    const auto identity = AgentIdentity(a);
    // The engine clamps to its level count and runs each upgrade/downgrade.
    if (!CallFn<int>("SetUnitAbilityLevel", handle, id, level)) return 0;
    const auto unit = BorrowAgent(handle);
    size_t match;
    if (!unit || !UniqueAbility(unit, id, match) || !match || AgentIdentity(match) != identity)
      return 0;
    return AbilityLevel(match);
  }

  // Dispatch through the instance so modal spells keep their overrides.
  // Never treat a generic ability (including Attack or Move) as a spell.
  struct Spell {
    size_t object;
    const SpellLayout& layout = g_build->spell;

    template<class R, class... Args> R call(size_t slot, Args... args) const {
      using Fn = R(__thiscall*)(size_t, Args...);
      return reinterpret_cast<Fn>(MemRead(MemRead(object) + slot * sizeof(size_t)))(object, args...);
    }

    explicit operator bool() const {
      return object && MemRead(MemRead(object) + layout.remainingSlot * sizeof(size_t)) ==
                           g_engineBase + layout.remaining;
    }
    int mana() const { return call<int>(layout.manaSlot()); }
    float duration() const {
      float seconds = 0;
      call<float*>(layout.durationSlot(), &seconds, AbilityLevel(object) - 1);
      return seconds;
    }
    float remaining() const {
      float seconds = 0;
      call<float*>(layout.remainingSlot, &seconds, 0);
      return seconds;
    }
    void start(float seconds) const {
      if (seconds == 0) end();
      else call<void>(layout.startSlot, &seconds);
    }
    void end() const { call<void>(layout.endSlot()); }
  };

  inline int Permanence(size_t a) {
    return MemRead<int>(a + AbilityLayout::permanenceCount);
  }

  inline bool ChangePermanence(size_t a, bool add) {
    if (!AttachedUnit(a) || !Ordinary(AbilityId(a))) return false;
    const auto count = Permanence(a);
    if (add ? count < 0 || count == INT_MAX : count <= 0) return false;
    // UnitMakeAbilityPermanent performs only this signed increment/decrement
    // after its ID lookup. Address the exact instance, just like hide/show.
    MemWrite<int>(a + AbilityLayout::permanenceCount, count + (add ? 1 : -1));
    return true;
  }

  struct AbilityCounts { int disabled, hidden; };

  inline AbilityCounts ReadCounts(size_t a) {
    return {MemRead<int>(a + AbilityLayout::disableCount), MemRead<int>(a + AbilityLayout::hideCount)};
  }

  enum class AbilityChange { Disable, DisableAndHide, Hide };

  // Use the engine's zero-crossing callbacks. The counters are shared with
  // other callers, so this can guard bounds but cannot establish ownership.
  inline bool ChangeAbility(size_t handle, AbilityChange change, bool increase) {
    const auto ability = BorrowAgent(handle);
    if (!ability) return false;
    const auto identity = AgentIdentity(ability);
    if (!AttachedUnit(ability)) return false;
    const auto before = ReadCounts(ability);
    const bool disable = change != AbilityChange::Hide;
    const bool hide = change != AbilityChange::Disable;
    const auto allowed = [increase](int n) { return increase ? n >= 0 && n < INT_MAX : n > 0; };
    if ((disable && !allowed(before.disabled)) || (hide && !allowed(before.hidden))) return false;
    const int delta = increase ? 1 : -1;
    const auto& layout = g_build->ability;
    if (!disable) {
      // The standalone operation is inlined on some clients. Apply it to
      // this instance, without looking up the first ability with the same ID.
      MemWrite<int>(ability + AbilityLayout::hideCount, before.hidden + delta);
      using Notify = void (__thiscall*)(size_t);
      reinterpret_cast<Notify>(g_engineBase + layout.notifyOwner)(ability);
    } else {
      const auto fn = g_engineBase + (increase ? layout.disable : layout.enable);
      if (layout.activation == ActivationAbi::ExtraFlag) {
        using Change = void (__thiscall*)(size_t, int, int, int);
        reinterpret_cast<Change>(fn)(ability, hide, 1, 0);
      } else {
        using Change = void (__thiscall*)(size_t, int, int);
        reinterpret_cast<Change>(fn)(ability, hide, 1);
      }
    }
    const auto current = BorrowAgent(handle);
    if (!current || AgentIdentity(current) != identity) return false;
    const auto after = ReadCounts(current);
    return after.disabled == before.disabled + (disable ? delta : 0) &&
           after.hidden == before.hidden + (hide ? delta : 0);
  }
}
