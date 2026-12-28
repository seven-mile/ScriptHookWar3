#pragma once
#include "engine/classic/ability.h"
#include "engine/classic/jass/agent.h"
#include "engine/classic/memory.h"

namespace classic {
  // The caller checks the unit generation. Never retain a component across calls.
  class Movement {
    size_t unit, ptr;
    Movement(size_t u, size_t p) : unit(u), ptr(p) {}

  public:
    size_t ability() const { return ptr; }

    static std::optional<Movement> borrow(size_t handle) {
      const auto u = BorrowAgent(handle);
      if (!u) return std::nullopt;
      const auto& layout = g_build->movement;
      const auto move = MemRead(u + layout.component);
      if (!move || MemRead(move) != g_engineBase + layout.vtable ||
          AbilityOwner(move) != u) return std::nullopt;
      return Movement(u, move);
    }

    float base() const { return MemRead<float>(ptr + g_build->movement.baseSpeed); }
    float multiplier() const { return MemRead<float>(ptr + g_build->movement.multiplier); }

    // Ask the unit for the winning ability bonus, even when final speed is capped.
    float bonus() const {
      using Query = float* (__thiscall*)(size_t, float*);
      float value{};
      reinterpret_cast<Query>(g_engineBase + g_build->movement.flatBonus)(unit, &value);
      return value;
    }

    void addSpeed(float delta) const {
      using Add = void (__thiscall*)(size_t, const float*);
      reinterpret_cast<Add>(g_engineBase + g_build->movement.addSpeed)(ptr, &delta);
    }
  };
}
