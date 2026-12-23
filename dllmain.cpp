#include "pch.h"

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
  if (reason != DLL_PROCESS_ATTACH) return TRUE;
  wchar_t path[MAX_PATH]{};
  const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
  if (!length || length >= MAX_PATH) return FALSE;
  const auto* slash = wcsrchr(path, L'\\');
  if (slash && !_wcsicmp(slash + 1, L"Warcraft III.exe"))
    return StartAdapter(reinterpret_cast<size_t>(GetModuleHandleW(nullptr)));
  if (!slash || _wcsicmp(slash + 1, L"war3.exe") != 0)
    return FALSE;

  // Startup ASI only. Never start a worker that can race the first frame.
  const auto game = reinterpret_cast<size_t>(GetModuleHandleW(L"Game.dll"));
  if (!game) {
    OutputDebugStringA("ScriptHookWar3: Game.dll not mapped at attach\n");
    return FALSE;
  }
  return StartAdapter(game);
}
