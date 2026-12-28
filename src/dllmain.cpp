#include "pch.h"
#include "engine/classic/adapter.h"
#include "runtime/runtime_adapter.h"

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
  if (reason != DLL_PROCESS_ATTACH) return TRUE;
  const bool runtime = StartRuntimeAdapter();
  const bool classic = StartAdapter();
  return runtime || classic;
}
