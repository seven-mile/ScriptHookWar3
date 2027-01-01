#pragma once
#include <cstdint>
#include <optional>
#include <string_view>

namespace classic {
  // Zero is a valid identity (in particular for player 0).
  struct Agent {
    uint64_t identity;
    std::string_view kind;
  };

  // Verify call sites once per Session VM, after native registration.
  bool AgentBindingsMatch();
  uint32_t AgentClassId(size_t object);
  size_t AgentToHandle(size_t object);
  uint64_t AgentIdentity(size_t object);
  size_t resolveIdentity(uint64_t tag);
  size_t AgentManager();
  // Borrow only for the current synchronous adapter operation.
  size_t BorrowAgent(size_t handle);
  int PendingResearch(size_t player, int id);

  // Only accept engine-issued handles of known agent types.
  std::optional<Agent> ResolveAgent(size_t handle, std::string_view declared);
}
