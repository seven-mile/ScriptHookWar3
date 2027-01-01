#include "pch.h"
#include "engine/classic/adapter.h"
#include "host/host_adapter.h"

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
  if (reason != DLL_PROCESS_ATTACH) return TRUE;
  const bool prepared = StartHostAdapter();
  const bool classic = StartAdapter();
  return prepared || classic;
}
