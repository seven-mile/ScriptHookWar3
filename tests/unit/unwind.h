#pragma once
#include "lua/api.h"
#include <cassert>

namespace unwind {
  inline int calls{}, destroyed{};
  struct Guard {
    ~Guard() { ++destroyed; }
  };

  inline int fail(lua_State* L) {
    Guard guard;
    ++calls;
    return luaL_error(L, "binding failed");
  }

  inline void verify(int expected) {
    assert(calls == expected && destroyed == calls);
  }
}
