#pragma once

#include "host/build.h"

#include <array>

namespace host::catalog {

inline constexpr HostBuild reforged301{
    client::reforged301,
    {L"war3_loader.dll", {0x6a7e7497u, 0x02620000u}},
    {{0x1814bf0u, 0x52b470u, 0x19e7fe0u}, 31u, 24u,
     0x98u, 0xa0u, 0xa8u},
};

inline constexpr std::array builds{reforged301};

}  // namespace host::catalog
