#pragma once
#include "objects/overlay.h"

namespace objects {
  // Agent tags include the generation. Keep the owner as an independent check.
  struct AbilityBinding {
    uint64_t owner;
    Overlay overlay;
    bool operator==(const AbilityBinding&) const = default;
  };
  using AbilityBindings = std::map<uint64_t, AbilityBinding>;
}
