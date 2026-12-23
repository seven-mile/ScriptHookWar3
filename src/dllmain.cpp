#include "pch.h"
#include "engine/classic/adapter.h"

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
  return reason != DLL_PROCESS_ATTACH || StartAdapter();
}
