#pragma once
#include "ui/graphics.h"

namespace ui {
  // All three entry points require the same thread. The graphics boundary
  // may run at a different frequency, and never enters Lua.
  void start();
  void update(void (*dispatch)());
  void submit(const Graphics&, void* device);
  void stop();
}
