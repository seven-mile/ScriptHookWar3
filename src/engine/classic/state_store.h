#pragma once
#include "engine/classic/jass/handles.h"
#include <string_view>

namespace state_store {
  HObject Create(std::string_view id);
  int Read(HObject store, int parent, int key, int fallback = 0);
  void Write(HObject store, int parent, int key, int value);
}
