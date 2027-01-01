#pragma once

// Use vcpkg lua[cpp] throughout. lua.hpp selects C linkage and longjmp,
// which can skip C++ destructors between a binding and lua_pcall.
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
