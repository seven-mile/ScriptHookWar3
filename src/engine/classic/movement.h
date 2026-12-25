#pragma once
#include "engine/classic/build.h"
#include "engine/classic/jass/agent.h"
#include "engine/classic/memory.h"

namespace classic {
  // The caller checks the unit generation. Never retain a component across calls.
  inline std::optional<float> BaseMoveSpeed(size_t handle) {
    const auto unit = BorrowAgent(handle);
    if (!unit) return std::nullopt;
    const auto& layout = g_build->movement;
    const auto move = MemRead(unit + layout.component);
    if (!move || MemRead(move) != g_engineBase + layout.vtable ||
        MemRead(move + layout.owner) != unit) return std::nullopt;
    return MemRead<float>(move + layout.baseSpeed);
  }
}
