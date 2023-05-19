#pragma once
#include "../pch.h"

#include "game_end_event.h"
#include "jass_vm.h"

#include <ranges>
#include <algorithm>
#include <format>


template<typename T>
concept simple_string = std::is_convertible_v<T, const char*> || std::is_same_v<std::remove_cvref_t<T>, std::string>;

inline std::unordered_map<std::string, HString> g_string_cache;

template<simple_string T>
inline HString CreateJassString(const T& arg) {

  static bool run_once = false;
  if (!run_once) {
    run_once = true;
    RegisterGameEndEvent([]() {
      g_string_cache.clear();
    });
  }

  if (g_string_cache.count(arg)) {
    return g_string_cache[arg];
  }

  MemPtr raw_ptr = nullptr;
  if constexpr (std::is_convertible_v<T, const char*>) raw_ptr = static_cast<const char*>(arg);
  else if constexpr (std::is_same_v<std::remove_cvref_t<T>, std::string>) raw_ptr = arg.c_str();
  else {
    []() {
      static_assert_no_match("Invalid input string to create jass string! Check type T:");
    }();
  }

  assert(raw_ptr.address && "Invalid input string to create jass string!");

  MemPtr ptr1 = nullptr, ptr2 = nullptr;
  ptr1 = new size_t{ raw_ptr };
  ptr2 = new size_t{ ptr1.address - 0x1C };
  ptr2.address -= 0x8;

  return g_string_cache[arg] = ptr2;
}

inline const char* UnpackJassString(int str_id) {
  const int offset = g_gameVersion > GameVersion::V120E ? 4 : 0;
  HString str = MemPtr(MemRead(MemRead(GetCurrentVM() + 0x2870 + offset) + 0x8) + 16 * str_id).handle;
  MemPtr p = str, ptr2 = p.address + 0x8;
  assert(ptr2.address && "Invalid address when accessing JassString handle for the second offset.");
  MemPtr ptr1 = MemRead(ptr2) + 0x1C;
  return MemRead<const char*>(ptr1);
}

inline void DestroyJassString(const HString& str) {

  MemPtr p = str, ptr2 = p.address + 0x8;
  assert(ptr2.address && "Invalid address when accessing JassString handle for the second offset.");
  MemPtr ptr1 = MemRead(ptr2) + 0x1C;

  // erase the cache key
  g_string_cache.erase(MemRead<const char*>(ptr1));

  delete static_cast<size_t*>(ptr1.pointer);
  delete static_cast<size_t*>(ptr2.pointer);
}

inline std::string War3ColorString(const std::string &origin, const std::string &color) {
  return "|c" + color + origin + "|r";
}

inline std::string War3ColorString(const std::string &origin, int r, int g, int b, int a = 255) {
  return War3ColorString(origin, std::format("{:02x}{:02x}{:02x}{:02x}", a, r, g, b));
}

inline std::string War3ColorString(const std::string &origin, RGBAColor const &color) {
  return War3ColorString(origin, color.r, color.g, color.b, color.a);
}

inline std::string War3ColorString(const std::string &origin, PLAYER_COLOR const &color) {
  return War3ColorString(origin, PlayerColor2RGBA(color));
}
