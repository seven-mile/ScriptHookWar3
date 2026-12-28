#include "pch.h"
#include "engine/classic/adapter.h"
#include "runtime/startup.h"

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
  if (reason != DLL_PROCESS_ATTACH) return TRUE;
  const bool startup = PrepareStartupEnvironment();
  const bool adapter = StartAdapter();
  return startup || adapter;
}
