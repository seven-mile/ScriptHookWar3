#pragma once
#include "engine/classic/ability.h"
#include "engine/classic/jass/agent.h"
#include "engine/classic/memory.h"
#include <iterator>

namespace classic {
  enum class DamageChannel { Dice, Base, Bonus };

  struct Weapon {
    bool enabled;
    int dice, sides, base, bonus;
    float cooldown, range;

    int64_t minimum() const { return int64_t(base) + dice; }
    int64_t maximum() const { return int64_t(base) + int64_t(dice) * sides; }
  };

  // Borrow after the Lua identity check, for one synchronous operation only.
  class Attack {
    size_t ptr;
    explicit Attack(size_t p) : ptr(p) {}

    size_t real(size_t field, unsigned slot) const {
      return ptr + field + slot * 2 * sizeof(size_t);
    }

  public:
    size_t ability() const { return ptr; }

    static std::optional<Attack> borrow(size_t handle) {
      const auto unit = BorrowAgent(handle);
      if (!unit) return std::nullopt;
      const auto& c = g_build->combat;
      const auto p = MemRead(unit + c.attack);
      if (!p || MemRead(p) != g_engineBase + c.attackVtable ||
          AbilityOwner(p) != unit) return std::nullopt;
      return Attack(p);
    }

    Weapon weapon(unsigned slot) const {
      const auto& c = g_build->combat;
      const auto& w = c.weapon;
      const auto array = ptr + slot * sizeof(int);
      const auto flags = MemRead<unsigned>(ptr + c.flags);
      return {(flags & (0x80000u << slot)) != 0,
              MemRead<int>(array + w.dice), MemRead<int>(array + w.sides),
              MemRead<int>(array + w.base), MemRead<int>(array + w.bonus),
              MemRead<float>(real(w.cooldown, slot)), MemRead<float>(real(w.range, slot))};
    }

    float speed() const { return MemRead<float>(ptr + g_build->combat.weapon.speed); }

    float interval(unsigned slot) const {
      // The native cooldown path requests the weapon-specific, capped factor.
      using Factor = float* (__thiscall*)(size_t, float*, int, unsigned);
      float factor{};
      reinterpret_cast<Factor>(g_engineBase + g_build->combat.speedFactor)(ptr, &factor, 1, slot);
      return weapon(slot).cooldown / factor;
    }

    void setCooldown(unsigned slot, float seconds) const {
      // FloatMini::Set is a single real store on all six builds.
      MemWrite<float>(real(g_build->combat.weapon.cooldown, slot), seconds);
    }
    void setRange(unsigned slot, float distance) const {
      MemWrite<float>(real(g_build->combat.weapon.range, slot), distance);
    }

    bool add(DamageChannel channel, unsigned mask, int delta) const {
      // Check both slots before committing a single native masked add.
      for (unsigned i = 0; i < 2; ++i) {
        if (!(mask & (1u << i))) continue;
        auto w = weapon(i);
        int& field = channel == DamageChannel::Dice ? w.dice :
                     channel == DamageChannel::Base ? w.base : w.bonus;
        const auto next = int64_t(field) + delta;
        if (next < INT32_MIN || next > INT32_MAX) return false;
        field = static_cast<int>(next);
        if (w.dice < 0 || w.sides < 0 || int64_t(w.dice) * w.sides > INT32_MAX ||
            w.minimum() > INT32_MAX || w.maximum() > INT32_MAX ||
            int64_t(w.base) + w.bonus < INT32_MIN || int64_t(w.base) + w.bonus > INT32_MAX ||
            w.minimum() + w.bonus > INT32_MAX || w.maximum() + w.bonus > INT32_MAX) return false;
      }
      const auto& c = g_build->combat;
      const auto entry = channel == DamageChannel::Dice ? c.addDice :
                         channel == DamageChannel::Base ? c.addBase : c.addBonus;
      using Add = void (__thiscall*)(size_t, int, unsigned);
      reinterpret_cast<Add>(g_engineBase + entry)(ptr, delta, mask);
      return true;
    }

    void addSpeed(float delta) const {
      using Add = void (__thiscall*)(size_t, const float*, int);
      // Same additive channel as agility, gloves, Bloodlust and Slow.
      reinterpret_cast<Add>(g_engineBase + g_build->combat.addSpeed)(ptr, &delta, 0);
    }
  };

  struct Defense {
    float armor;
    const char* type;
    bool invulnerable;
  };

  inline Defense ReadDefense(size_t unit) {
    constexpr const char* types[] = {"small", "medium", "large", "fort", "normal", "hero", "divine", "none"};
    const auto& c = g_build->combat;
    const auto id = MemRead<unsigned>(unit + c.armorType);
    return {MemRead<float>(unit + c.armor), id < std::size(types) ? types[id] : nullptr,
            (MemRead<unsigned>(unit + c.flags) & 8u) != 0};
  }

  inline void AddArmor(size_t unit, float delta) {
    using Add = void (__thiscall*)(size_t, const float*);
    reinterpret_cast<Add>(g_engineBase + g_build->combat.addArmor)(unit, &delta);
  }
}
