#pragma once
#include "engine/classic/jass/handles.h"
#include <array>

namespace classic {
  enum class SelectionQuery { Focus, Units, Snapshot };
  struct Selection {
    // Classic local UI selection capacity, shared by all supported builds.
    static constexpr unsigned capacity = 12;
    using Units = std::array<HUnit, capacity>;
    HUnit primary{};
    HItem item{};
    Units units{};
    unsigned count{};
    // Subgroups partition the flat list in Tab order. Each end is exclusive.
    Units grouped{};
    std::array<unsigned, capacity> ends{};
    unsigned groups{};
    unsigned active{}; // one-based, zero for no active group
  };
  uint64_t WidgetTag(size_t handle);
  bool ReadSelection(Selection& out, SelectionQuery query);
}
