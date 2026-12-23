#pragma once
#include "engine/classic/jass/handles.h"
#include <array>

namespace classic {
  enum class SelectionQuery { Count, Primary, Units };
  struct Selection {
    HUnit primary{};
    std::array<HUnit, 12> units{};
    unsigned count{};
  };
  bool ReadSelection(Selection& out, SelectionQuery query);
}
