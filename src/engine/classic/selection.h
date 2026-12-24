#pragma once
#include "engine/classic/jass/handles.h"
#include <array>

namespace classic {
  enum class SelectionQuery { Focus, Units, Snapshot };
  struct Selection {
    HUnit primary{};
    HItem item{};
    std::array<HUnit, 12> units{};
    unsigned count{};
    // Subgroups partition the flat list in Tab order. Each end is exclusive.
    std::array<HUnit, 12> grouped{};
    std::array<unsigned, 12> ends{};
    unsigned groups{};
    unsigned active{}; // one-based, zero for no active group
  };
  uint64_t WidgetTag(size_t handle);
  bool ReadSelection(Selection& out, SelectionQuery query);
}
