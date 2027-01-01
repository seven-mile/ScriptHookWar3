#pragma once
#include <Windows.h>
#include <cstdint>
#include <optional>

namespace client {
  struct ImageId {
    std::uint32_t timestamp, imageSize;
    constexpr bool operator==(const ImageId&) const = default;
  };

  inline constexpr ImageId reforged301{0x6ad67f77u, 0x0e1ee000u};

  // Already mapped by Windows. The host and engine can be different images.
  inline std::optional<ImageId> identify(HMODULE module) noexcept {
    if (!module) return {};
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew >= 0x1000)
      return {};
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    constexpr auto machine = sizeof(void*) == 8 ? IMAGE_FILE_MACHINE_AMD64 : IMAGE_FILE_MACHINE_I386;
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != machine ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR_MAGIC) return {};
    return ImageId{nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage};
  }
}
