#pragma once

#include "runtime/build.h"

#include <array>

namespace runtime::catalog {

inline constexpr RuntimeBuild reforged301{
    {nullptr, 0x6ad67f77u, 0x0e1ee000u},
    {L"war3_loader.dll", 0x6a7e7497u, 0x02620000u},
    {{0x1814bf0u, 0x52b470u, 0x19e7fe0u}, 31u, 24u,
     0x98u, 0xa0u, 0xa8u},
};

inline constexpr std::array builds{reforged301};

}  // namespace runtime::catalog
