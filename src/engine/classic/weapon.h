#pragma once
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/jass/handles.h"
#include "engine/classic/jass/call.h"
#include <optional>

namespace weapon {
  constexpr size_t dice = 0x88, sides = 0x94, baseDamage = 0xa0, cooldown = 0x158;

  // Gameplay totals observed on classic attack components. These are
  // outcomes, not per-source ledgers.
  struct Modifiers {
    int bonusDamage;
    float speed;
  };
  inline Modifiers Totals(size_t attack) {
    return {MemRead<int>(attack + 0xac), MemRead<float>(attack + 0x1b0)};
  }

  // Borrow the attack component for one synchronous operation only.
  inline size_t Resolve(HUnit handle) {
    const auto base = g_engineBase;
    const auto& u = g_build->units;
    const auto f = GetNativeFuncNode("GetUnitTypeId");
    const auto entry = base + u.typeNative;
    if (!f || reinterpret_cast<size_t>(f.address()) != entry) return 0;
    auto calls = [](size_t site, size_t target) {
      return MemRead<BYTE>(site) == 0xe8 && MemReadOffsetPtr<size_t>(site + 1) == target;
    };
    if (!calls(entry + u.resolveCall, base + u.resolveUnit)) return 0;
    const auto type = CallFn<size_t>("GetUnitTypeId", handle);
    if (!type) return 0;

    size_t unit;
    if (u.manager) {
      if (!calls(entry + 0x13, base + u.manager) || MemRead(entry + 8) != base + u.game) return 0;
      const auto game = MemRead(base + u.game);
      if (!game) return 0;
      const auto manager = reinterpret_cast<size_t(__thiscall*)(size_t)>(base + u.manager)(game);
      if (!manager) return 0;
      unit = reinterpret_cast<size_t(__thiscall*)(size_t, HUnit)>(base + u.resolveUnit)(manager, handle);
    } else {
      unit = reinterpret_cast<size_t(__fastcall*)(HUnit)>(base + u.resolveUnit)(handle);
    }
    if (!unit || MemRead(unit + 0x30) != type) return 0;
    const auto attack = MemRead(unit + u.attack);
    if (!attack || MemRead(attack) != base + u.attackVtable || MemRead(attack + 0x30) != unit) return 0;
    return attack;
  }

  struct Stats {
    int base, diceCount, dieSides;
    float seconds;
    std::optional<Modifiers> modifiers;
  };

  inline std::optional<Stats> Primary(HUnit unit) {
    if (g_build->weapon == WeaponAccess::Blz) {
      const auto index = g_build->weaponIndex;
      return Stats{CallFn<int>("BlzGetUnitBaseDamage", unit, index),
                   CallFn<int>("BlzGetUnitDiceNumber", unit, index),
                   CallFn<int>("BlzGetUnitDiceSides", unit, index),
                   CallFn<float>("BlzGetUnitAttackCooldown", unit, index), std::nullopt};
    }
    const auto a = Resolve(unit);
    if (!a) return std::nullopt;
    return Stats{MemRead<int>(a + baseDamage), MemRead<int>(a + dice),
                 MemRead<int>(a + sides), MemRead<float>(a + cooldown), Totals(a)};
  }

  inline bool SetDamage(HUnit unit, int value) {
    if (g_build->weapon == WeaponAccess::Blz) {
      CallFn<void>("BlzSetUnitBaseDamage", unit, value, g_build->weaponIndex);
      return true;
    }
    const auto a = Resolve(unit);
    if (!a) return false;
    MemWrite<int>(a + baseDamage, value);
    return true;
  }

  inline bool SetCooldown(HUnit unit, float seconds) {
    if (g_build->weapon == WeaponAccess::Blz) {
      CallFn<void>("BlzSetUnitAttackCooldown", unit, seconds, g_build->weaponIndex);
      return true;
    }
    const auto a = Resolve(unit);
    if (!a) return false;
    MemWrite<float>(a + cooldown, seconds);
    return true;
  }
}
