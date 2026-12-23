#pragma once
#include "engine/classic/jass/handles.h"
#include <array>

namespace classic {
  enum class SelectionQuery { Count, Primary, Units, Subgroups };
  struct Selection {
    HUnit primary{};
    std::array<HUnit, 12> units{};
    unsigned count{};
    // Subgroups partition units in native order. Each end is exclusive.
    std::array<unsigned, 12> ends{};
    unsigned groups{};
    unsigned active{}; // one-based, zero for no active group
  };
  bool ReadSelection(Selection& out, SelectionQuery query);
}
