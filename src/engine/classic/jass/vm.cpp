#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/jass/vm.h"

inline size_t GetInstance(int index) {
  static const auto func = g_engineBase + g_build->getInstance;
  if (g_build->stackGlobals)
    return reinterpret_cast<size_t(__cdecl*)(int)>(func)(index);
  return reinterpret_cast<size_t(__fastcall*)(int)>(func)(index);
}

bool HasScriptVM() {
  const auto manager = GetInstance(5);
  if (!manager) return false;
  const auto count = MemRead<uint32_t>(manager + g_build->vmCount);
  const auto slots = MemRead(manager + g_build->vmCount + sizeof(size_t));
  if (!slots) return false;
  for (size_t i = 0; i < count; ++i) {
    const auto vm = MemRead(slots + sizeof(size_t) * i);
    if (vm && MemRead(vm + g_build->vmCode) && MemRead(vm + g_build->vmSymbols) &&
        MemRead(vm + g_build->jass.pool))
      return true;
  }
  return false;
}

namespace {

size_t FindReverse(size_t table, const ReverseSymbols& symbols, const char* name) {
  const auto count = MemRead<uint32_t>(table + symbols.count);
  const auto nodes = MemRead(table + symbols.nodes);
  if (!nodes) return 0;

  for (size_t i = 0; i < count; ++i) {
    const auto entry = MemRead(nodes + sizeof(size_t) * i);
    const auto key = entry ? MemRead<const char*>(entry + symbols.key) : nullptr;
    if (key && !strcmp(key, name))
      return MemRead<uint32_t>(entry + symbols.value);
  }
  return 0;
}

size_t FindIndexed(size_t table, const IndexedSymbols& symbols, const char* name) {
  const auto count = MemRead<uint32_t>(table + symbols.count);
  const auto nodes = MemRead(table + symbols.nodes);
  if (!nodes) return 0;

  for (size_t i = 1; i < count; ++i) {
    const auto entry = MemRead(nodes + sizeof(size_t) * i);
    const auto key = entry ? MemRead<const char*>(entry + symbols.key) : nullptr;
    if (key && !strcmp(key, name))
      return i;
  }
  return 0;
}

}

size_t FindSymbol(size_t vm, const char* name) {
  if (!vm || !name || !g_build) return 0;
  const auto owner = MemRead(vm + g_build->vmSymbols);
  if (!owner) return 0;
  const auto& symbols = g_build->jass.symbols;
  if (const auto* reverse = std::get_if<ReverseSymbols>(&symbols)) {
    const auto table = MemRead(owner + reverse->table);
    return table ? FindReverse(table, *reverse, name) : 0;
  }
  if (const auto* indexed = std::get_if<IndexedSymbols>(&symbols)) {
    const auto table = MemRead(owner + indexed->table);
    return table ? FindIndexed(table, *indexed, name) : 0;
  }
  return 0;
}

// Hidden U comes from the executing VM, which can be a child of the
// registration VM. The wait operation uses the same manager stack.
size_t RunningScriptInstance() {
  const auto& j = g_build->jass;
  if (!j.scriptInstance) return 0;
  const auto manager = GetInstance(5);
  if (!manager) return 0;
  const auto depth = MemRead<uint32_t>(manager + 5 * sizeof(size_t));
  const auto stack = MemRead(manager + 2 * sizeof(size_t));
  if (!depth || !stack) return 0;
  const auto vm = MemRead(stack + (depth - 1) * sizeof(size_t));
  const auto instance = vm ? MemRead(vm + j.scriptInstance) : 0;
  return instance && MemRead(instance) == g_engineBase + j.scriptVtable ? instance : 0;
}
