#pragma once

#include "runtime/build.h"

#include <array>

namespace runtime::catalog {

inline constexpr RuntimeBuild reforged301{
    {nullptr, 0x6ad67f77u, 0x0e1ee000u},
    {L"war3_loader.dll", 0x6a7e7497u, 0x02620000u},
    {0xaaba40u, 0xaad4b6u, 0x458ull, 0x8d5u, 0x246u},
};

inline constexpr std::array builds{reforged301};

}  // namespace runtime::catalog
