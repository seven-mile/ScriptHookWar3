#pragma once
#include <cstdint>
#include <iterator>
namespace classic::abi {
  using Addr = uint32_t;
  namespace exe129 {
    // The compiler now inlines both owner reads and profile creation.
    inline constexpr Addr slkOpen = 0x55d890, slkClose = 0x55d410, slkVtable = 0xad5370;
    inline constexpr Addr txtCreate = 0x56a470, txtRelease = 0x68150, txtLoad = 0x56a9f0;
    inline constexpr Addr txtKeys = 0x56a530, txtSections = 0x56a590;
    inline constexpr Addr txtCount = 0x56a5d0, txtValue = 0x56a960;
    inline constexpr Addr profilePaths = 0xa90170, profileCount = 46;
  } // namespace exe129
  namespace exe131 {
    // Native expansion data is already selected by the time war3map is requested.
#ifdef _M_X64
    inline constexpr Addr slkOpen = 0x10da820, slkClose = 0x10d9fb0, slkVtable = 0x1c71870;
    inline constexpr Addr txtCreate = 0x10e8460, txtLoad = 0x10e95f0;
    inline constexpr Addr txtKeys = 0x10e8930, txtSections = 0x10e8cf0;
    inline constexpr Addr txtCount = 0x10e8e60, txtValue = 0x10e94a0;
    inline constexpr Addr moveDb = 0x2d3b00;
    inline constexpr Addr profilePaths = 0x20bc680, profileCount = 46;
    inline constexpr Addr fileExists = 0x331aa0, fileRead = 0x332330, fileAlloc = 0x2d8030;
#else
    inline constexpr Addr slkOpen = 0xefdbb0, slkClose = 0xefd580, slkVtable = 0x18611f8;
    inline constexpr Addr txtCreate = 0xf09d60, txtLoad = 0xf0af30;
    inline constexpr Addr txtKeys = 0xf0a0c0, txtSections = 0xf0a330;
    inline constexpr Addr txtCount = 0xf0a470, txtValue = 0xf0ad20;
    inline constexpr Addr copyDb = 0x288b00, moveDb = 0x288bd0;
    inline constexpr Addr profilePaths = 0x1ab17c0, profileCount = 46;
    inline constexpr Addr fileExists = 0x2d77d0, fileRead = 0x2d7db0, fileAlloc = 0x28c130;
#endif
  } // namespace exe131
} // namespace classic::abi
