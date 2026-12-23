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

reverse_table* GetSymbolTable(size_t vm) {
  const auto table = vm ? MemRead(vm + g_build->vmSymbols) : 0;
  return table ? reinterpret_cast<reverse_table*>(MemRead(table + 2 * sizeof(size_t))) : nullptr;
}

size_t FindSymbol(size_t vm, const char* name) {
  auto* symbols = GetSymbolTable(vm);
  size_t index = 0;
  if (symbols && g_build->jass.indexedSymbols) {
    auto table = reinterpret_cast<size_t>(symbols);
    for (size_t i = 1; i < MemRead<uint32_t>(table); ++i) {
      auto entry = MemRead(MemRead(table + sizeof(size_t)) + sizeof(size_t) * i);
      auto key = entry ? MemRead<const char*>(entry + 5 * sizeof(size_t)) : nullptr;
      if (key && !strcmp(key, name)) {
        index = i;
        break;
      }
    }
  } else if (auto* symbol = symbols ? symbols->find(name) : nullptr)
    index = symbol->value;
  return index;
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
