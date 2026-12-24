#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <zlib.h>

namespace objects::snapshot {
  inline constexpr size_t limit = 1 << 20;
  // The entire stream is encoded once, then split between inert names.
  // Unpadded Base64url avoids NUL, whitespace and path delimiters.
  inline constexpr std::string_view alphabet =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  inline constexpr auto digits = [] {
    std::array<uint8_t, 256> result{};
    result.fill(64);
    for (size_t i = 0; i < alphabet.size(); ++i)
      result[alphabet[i]] = static_cast<uint8_t>(i);
    return result;
  }();

  inline std::string pack(std::string_view bytes) {
    if (bytes.empty() || bytes.size() > limit) return {};
    uint32_t size = static_cast<uint32_t>(bytes.size());
    uLongf compressed = compressBound(size);
    std::string stream(sizeof(size) + compressed, '\0');
    memcpy(stream.data(), &size, sizeof(size));
    if (compress2(reinterpret_cast<Bytef*>(stream.data() + sizeof(size)), &compressed,
                  reinterpret_cast<const Bytef*>(bytes.data()), size, Z_BEST_SPEED) != Z_OK)
      return {};
    stream.resize(sizeof(size) + compressed);
    std::string text;
    text.reserve((stream.size() * 4 + 2) / 3);
    uint32_t bits = 0;
    int available = 0;
    for (unsigned char c : stream) {
      bits = (bits << 8) | c;
      available += 8;
      while (available >= 6) {
        available -= 6;
        text += alphabet[(bits >> available) & 63];
      }
    }
    if (available) text += alphabet[(bits << (6 - available)) & 63];
    return text;
  }

  inline std::optional<std::string> unpack(std::string_view text) {
    if (text.size() % 4 == 1 || text.size() > (compressBound(limit) + 4) * 4 / 3 + 1)
      return {};
    std::string stream;
    stream.reserve(text.size() * 3 / 4);
    uint32_t bits = 0;
    int available = 0;
    for (unsigned char c : text) {
      if (digits[c] == 64) return {};
      bits = (bits << 6) | digits[c];
      available += 6;
      if (available >= 8) {
        available -= 8;
        stream += static_cast<char>(bits >> available);
      }
    }
    uint32_t size;
    if ((bits & ((1u << available) - 1)) || stream.size() <= sizeof(size)) return {};
    memcpy(&size, stream.data(), sizeof(size));
    if (!size || size > limit) return {};
    std::string bytes(size, '\0');
    uLongf actual = size;
    uLong consumed = static_cast<uLong>(stream.size() - sizeof(size));
    if (uncompress2(reinterpret_cast<Bytef*>(bytes.data()), &actual,
                    reinterpret_cast<const Bytef*>(stream.data() + sizeof(size)), &consumed) != Z_OK ||
        actual != size || consumed != stream.size() - sizeof(size)) return {};
    return bytes;
  }
}
