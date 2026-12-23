#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/jass/native_table.h"

NativeView GetNativeFuncNode(const char* name) {
  const auto address = g_engineBase + g_build->lookupNative;
  const auto node = g_build->stackGlobals
    ? reinterpret_cast<size_t(__cdecl*)(const char*)>(address)(name)
    : reinterpret_cast<size_t(__fastcall*)(const char*)>(address)(name);
  return NativeAt(node, g_build->jass);
}
