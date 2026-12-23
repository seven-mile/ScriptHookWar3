#pragma once
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/jass/vm.h"

template<typename T>
concept simple_string = std::is_convertible_v<T, const char*> ||
                        std::is_same_v<std::remove_cvref_t<T>, std::string>;

// A native borrows the input text for this call. Keep one stable view per
// argument, even when the same text is passed twice or Lua re-enters.
struct JassStringArg {
  size_t words[8]{};

  size_t Bind(const char* text) {
    words[2] = reinterpret_cast<size_t>(words);
    words[7] = reinterpret_cast<size_t>(text);
    return words[2];
  }
};

// Native S results index the VM pool. The slot points at the string data
// via the same two offsets as a borrowed input. Copy before returning to Lua.
inline const char* ReadJassString(size_t vm, size_t index) {
  if (!vm) return nullptr;
  const auto pool = MemRead(vm + g_build->jass.pool);
  const auto count = pool + g_build->jass.poolCount;
  if (!pool || index >= MemRead<uint32_t>(count)) return nullptr;
  const auto slots = MemRead(count + sizeof(size_t));
  if (!slots) return nullptr;
  const auto entry = MemRead(slots + (4 * index + 2) * sizeof(size_t));
  return entry ? MemRead<const char*>(entry + 7 * sizeof(size_t)) : nullptr;
}
