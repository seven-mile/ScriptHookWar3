#pragma once
#include "packages/plan.h"
#include <array>
#include <string_view>

namespace packages {
  struct Compilation {
    std::vector<Asset> files;
    std::map<std::string, std::string> included; // Empty initializer still means the package participated.
    std::vector<std::string> diagnostics;
  };
  Compilation composeJass(const Plan&, std::array<std::string_view, 3> inputs);
}
