#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace objects::rawcode {
  inline constexpr auto width = sizeof(uint32_t);

  // Object files store the four bytes in text order, e.g. "hfoo".
  inline uint32_t toWire(std::string_view text) {
    uint32_t word = 0;
    if (text.size() == width) std::memcpy(&word, text.data(), width);
    return word;
  }

  inline std::string fromWire(uint32_t word) {
    return {reinterpret_cast<const char*>(&word), width};
  }

  // Engine keys put the first byte in the high octet (hfoo = 0x68666f6f).
  constexpr int toEngine(std::string_view text) {
    if (text.size() != width) return 0;
    uint32_t key = 0;
    for (unsigned char byte : text) key = (key << 8) | byte;
    return static_cast<int>(key);
  }

  constexpr std::array<char, width + 1> fromEngine(uint32_t key) {
    return {char(key >> 24), char(key >> 16), char(key >> 8), char(key), 0};
  }
}
