#include "pch.h"


namespace {
  // Defer 1.31 initialization until the main message loop.
  // The map loader must be installed before the first war3map request.
  void CALLBACK OnStartup(HWND, UINT, UINT_PTR timer, DWORD) {
    KillTimer(nullptr, timer);
    SessionTrace("message loop");
    StartAdapter(reinterpret_cast<size_t>(GetModuleHandleW(nullptr)));
  }
}

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
  if (reason != DLL_PROCESS_ATTACH) return TRUE;
  wchar_t path[MAX_PATH]{};
  const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
  if (!length || length >= MAX_PATH) return FALSE;
  const auto* slash = wcsrchr(path, L'\\');
  if (slash && !_wcsicmp(slash + 1, L"Warcraft III.exe")) {
    const auto base = reinterpret_cast<size_t>(GetModuleHandleW(nullptr));
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
        base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp == sessionTimestamp && nt->OptionalHeader.SizeOfImage == sessionImageSize) {
      SessionTrace("attached");
      return SetTimer(nullptr, 0, 1, OnStartup) != 0;
    }
    return StartAdapter(base);
  }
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
