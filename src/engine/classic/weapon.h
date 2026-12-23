#pragma once
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/jass/handles.h"
#include "engine/classic/jass/call.h"
#include <optional>

namespace weapon {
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

  // Resolved for a single operation. The Blz path needs only the handle.
  struct Target {
    HUnit unit;
    unsigned slot;
    size_t component;
  };

  inline std::optional<Target> Open(HUnit unit, unsigned slot) {
    if (slot >= 2) return std::nullopt;
    if (g_build->weapon == WeaponAccess::Blz) {
      if (!CallFn<int>("GetUnitTypeId", unit)) return std::nullopt;
      return Target{unit, g_build->weaponIndex + slot, 0};
    }
    const auto component = Resolve(unit);
    if (!component) return std::nullopt;
    return Target{unit, slot, component};
  }

  // Classic integer pairs and real pairs have different strides. No client
  // indices or component pointers cross the adapter boundary.
  template<class T>
  struct Field {
    size_t offset;
    const char* getter;
    const char* setter = nullptr;

    size_t Address(Target t) const {
      return t.component + offset + t.slot * (std::is_same_v<T, float> ? 8 : 4);
    }
    T Load(Target t) const {
      if (t.component) return MemRead<T>(Address(t));
      return CallFn<T>(getter, t.unit, t.slot);
    }
    std::optional<T> Read(HUnit unit, unsigned slot) const {
      const auto t = Open(unit, slot);
      if (!t) return std::nullopt;
      return Load(*t);
    }
    bool Write(HUnit unit, unsigned slot, T value) const {
      const auto t = Open(unit, slot);
      if (!t || !setter) return false;
      if (t->component) MemWrite<T>(Address(*t), value);
      else CallFn<void>(setter, unit, value, t->slot);
      return true;
    }
  };

  inline constexpr Field<int> damage{0xa0, "BlzGetUnitBaseDamage", "BlzSetUnitBaseDamage"};
  inline constexpr Field<int> dice{0x88, "BlzGetUnitDiceNumber"};
  inline constexpr Field<int> sides{0x94, "BlzGetUnitDiceSides"};
  inline constexpr Field<float> cooldown{0x158, "BlzGetUnitAttackCooldown", "BlzSetUnitAttackCooldown"};

  inline std::optional<Stats> Primary(HUnit unit) {
    const auto t = Open(unit, 0);
    if (!t) return std::nullopt;
    return Stats{damage.Load(*t), dice.Load(*t), sides.Load(*t), cooldown.Load(*t),
                 t->component ? std::optional{Totals(t->component)} : std::nullopt};
  }
}
