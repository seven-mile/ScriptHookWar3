#pragma once
#include "engine/classic/build.h"
#include "engine/classic/jass/agent.h"

namespace classic {
  inline int PendingResearch(size_t player, int id) {
    // Same player ledger as GetPlayerTechCount. Count exact reservations,
    // including queued orders, without expanding equivalent tech IDs.
    constexpr unsigned reserved = 0x02, exact = 0x20;
    using Count = int(__thiscall*)(size_t, int, unsigned);
    const auto count = reinterpret_cast<Count>(g_engineBase + g_build->playerTechCount);
    const auto agent = BorrowAgent(player);
    return agent ? count(agent, id, reserved | exact) : 0;
  }
}
