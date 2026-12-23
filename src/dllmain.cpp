#include "pch.h"

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
  return reason != DLL_PROCESS_ATTACH || StartAdapter();
}
