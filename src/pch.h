#ifndef PCH_H
#define PCH_H

// add headers that you want to pre-compile here
#define WIN32_LEAN_AND_MEAN             // Exclude rarely-used stuff from Windows headers
#define NOMINMAX
// Windows Header Files
#include <windows.h>

#include <cassert>
#include <concepts>
#include <vector>
#include <string>
#include <functional>
#include <type_traits>
#include <format>
#include <map>

#include "engine/classic/memory.h"
#include "engine/classic/build.h"
#include "engine/classic/jass/enum.h"

#define static_assert_no_match(err) []<bool __flag=false>(){static_assert(__flag, err); }();

#endif //PCH_H
