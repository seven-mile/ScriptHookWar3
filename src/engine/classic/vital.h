#pragma once
#include "engine/classic/jass/agent.h"
#include "engine/classic/jass/call.h"

namespace classic {
  // A timed modifier can raise a dead hero's numeric life without reviving it.
  inline bool UnitDead(size_t handle) {
    constexpr int dead = 1; // UNIT_TYPE_DEAD
    return CallFn<bool>("IsUnitType", handle, dead);
  }

  // The first four unitstate values are life, max life, mana, max mana.
  struct Vital {
    size_t handle;
    bool mana;
    enum class Policy { Current = 0, Ratio = 1, Delta = 2 };

    int state() const { return mana ? 2 : 0; }
    float current() const { return CallFn<float>("GetUnitState", handle, state()); }
    float maximum() const { return CallFn<float>("GetUnitState", handle, state() + 1); }
    void current(float value) const { CallFn<void>("SetUnitState", handle, state(), value); }

    void addMax(float delta, Policy policy) const {
      const auto& v = g_build->vitals;
      using Add = void(__thiscall*)(size_t, const float*, Policy);
      reinterpret_cast<Add>(g_engineBase + (mana ? v.addMana : v.addLife))(BorrowAgent(handle), &delta, policy);
    }

    size_t field() const {
      const auto& v = g_build->vitals;
      return BorrowAgent(handle) + (mana ? v.mana : v.life);
    }

    std::optional<float> regeneration() const {
      const auto& v = g_build->vitals;
      const auto tag = field() + VitalLayout::identity;
      const auto index = MemRead<unsigned>(tag), generation = MemRead<unsigned>(tag + sizeof(unsigned));
      // Property identities resolve to a presence record, not an Agent.
      const auto fn = g_engineBase + v.resolveProperty;
      const auto p = v.fast ? reinterpret_cast<size_t(__fastcall*)(unsigned, unsigned)>(fn)(index, generation)
                            : reinterpret_cast<size_t(__cdecl*)(unsigned, unsigned)>(fn)(index, generation);
      if (!p) return std::nullopt;
      return MemRead<float>(p + VitalLayout::rate);
    }

    bool addRegeneration(float rate, float seconds) const {
      size_t ref = 0;
      using Add = void(__thiscall*)(size_t, size_t*, const float*, const float*);
      reinterpret_cast<Add>(g_engineBase + g_build->vitals.addModifier)(field(), &ref, &rate, &seconds);
      if (!ref) return false;
      // Drop the returned wrapper reference (slot 0). Slot 2 would cancel
      // the timed relation, which belongs to the game even across a load.
      auto& count = *reinterpret_cast<unsigned*>(ref + VitalLayout::references);
      if (!--count) reinterpret_cast<void(__thiscall*)(size_t)>(MemRead(MemRead(ref)))(ref);
      return true;
    }
  };
}
