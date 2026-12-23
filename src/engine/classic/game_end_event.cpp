#include "pch.h"
#include "engine/classic/game_end_event.h"
#include <memory>

namespace {
  size_t nextId{};
  std::map<size_t, std::shared_ptr<std::function<void()>>> recurring;
  std::vector<std::function<void()>> once;
}

void CallGameEndHandlers() {
  // Snapshot the subscriptions before calling user code. Removal takes effect
  // immediately, while new subscriptions belong to the next teardown.
  decltype(once) pending;
  pending.swap(once);
  std::vector<size_t> ids;
  for (const auto& [id, _] : recurring) ids.push_back(id);
  for (auto id : ids) {
    if (auto it = recurring.find(id); it != recurring.end()) {
      auto handler = it->second;
      (*handler)();
    }
  }
  for (auto& handler : pending) handler();
}

size_t RegisterGameEndEvent(const std::function<void()>& event) {
  recurring.emplace(++nextId, std::make_shared<std::function<void()>>(event));
  return nextId;
}

void UnregisterGameEndEvent(size_t id) {
  recurring.erase(id);
}

void RegisterOnlyNextGameEndEvent(const std::function<void()>& event) {
  once.push_back(event);
}
