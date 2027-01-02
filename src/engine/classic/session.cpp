#include "pch.h"
#include "engine/classic/appearance.h"
#include "engine/classic/objects/variant_native.h"
#include "engine/classic/objects/objects.h"
#include "engine/classic/adapter.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/jass/vm.h"
#include "engine/classic/jass/call.h"
#include "engine/classic/jass/callback_session.h"
#include "engine/classic/detour.h"
#include "runtime/mod_session.h"
#include "ui/host.h"

#include <detours/detours.h>


namespace {
  // Forward both floats through XMM registers on Win64. Win32 forwards their stack bits.
#ifdef _M_X64
  using Update = size_t(*)(void*, float, float, void*);
#else
  using Update = DWORD(__thiscall*)(void*, DWORD, DWORD, void*);
#endif
  using Reset = DWORD(__cdecl*)();
  Update update;
  Reset reset;
  bool active = false;
  bool failedProbe = false;

  // All clients converge here after choosing the destination VM. Only
  // record the owner while a native S result is awaiting conversion.
  using InternString = uint32_t(__thiscall*)(size_t, const char*);
  InternString internString;
#ifdef _M_X64
  uint32_t OnInternString(size_t vm, const char* text) {
#else
  uint32_t __fastcall OnInternString(size_t vm, void*, const char* text) {
#endif
    const auto result = internString(vm, text);
    StringResult::Record(result, vm);
    return result;
  }

  bool SessionReady() {
    // Ask the active script instance to produce a known value. Its VM is
    // selected by the engine and may differ from the first occupied slot.
    if (failedProbe || !HasScriptVM()) return false;
    const auto convert = GetNativeFuncNode("I2S");
    if (!convert || convert.argCount != 1 || strcmp(convert.protoStr, "(I)S")) return false;
    const size_t args[] = {static_cast<size_t>(-987654), reinterpret_cast<size_t>(convert.fnName)};
    StringResult probe;
    SessionTrace("VM probe");
    const auto text = probe.Call(convert.address(), args, std::size(args));
    if (probe.vm && text && !strcmp(text, "-987654") && MemRead(probe.vm + g_build->vmCode) &&
        MemRead(probe.vm + g_build->vmSymbols)) {
      SelectCallbackVM(probe.vm);
      return true;
    }
    // Do not intern a fresh value every frame if the string contract differs.
    failedProbe = true;
    OutputDebugStringA("ScriptHookWar3: string VM probe failed, waiting for reset\n");
    return false;
  }

#ifdef _M_X64
  size_t OnUpdate(void* self, float x, float y, void* context) {
#else
  DWORD __fastcall OnUpdate(void* self, void*, DWORD x, DWORD y, void* context) {
#endif
    const auto result = update(self, x, y, context);
    static bool first = true;
    if (first) { first = false; SessionTrace("frame"); }
    if (active) classic::flushObjects();
    if (!active) {
      // Load-game also runs update, but may skip map script initialization.
      if (!SessionReady()) return result;
      active = true;
      SessionTrace("start");
      mods::Start();
      StartSessionUI();
      OutputDebugStringW(L"ScriptHookWar3: session started\n");
    }
    mods::Frame();
    ui::update(mods::UI);
    return result;
  }

  DWORD __cdecl OnReset() {
    // Game destroys every remaining VM, clears instance 5 and releases
    // JASS globals. No native calls are valid in the cleanup handlers.
    ui::stop();
    SessionTrace("reset");
    classic::releaseVariants();
    classic::restoreSource();
    const auto result = reset();
    // A load can build slots before the first frame, then reset again.
    failedProbe = false;
    classic::resetCompiledScripts();
    ResetCallbacks();
    mods::End();
    // Early actions can discover packages before the first frame. Without
    // map layers, reset is the only boundary for that plan (including failures).
    // A layered client may already be assembling the next map here.
    const bool discardWorld = active || !g_build->objects.load;
    if (active) {
      SessionTrace("end");
      active = false;
      OutputDebugStringW(L"ScriptHookWar3: session ended\n");
    }
    if (discardWorld) classic::objectSessionEnd();
    return result;
  }
}

bool AttachObjectLoader(size_t base, const GameBuild& build);

bool InstallSessionHooks(size_t base, const GameBuild& build) {
  update = reinterpret_cast<Update>(base + build.update);
  reset = reinterpret_cast<Reset>(base + build.reset);
  internString = reinterpret_cast<InternString>(base + build.internString);
  if (DetourTransactionBegin() != NO_ERROR) {
    OutputDebugStringA("ScriptHookWar3: transaction unavailable\n");
    return false;
  }
  if (DetourUpdateThread(GetCurrentThread()) != NO_ERROR ||
      !AttachCallbackHooks(base, build) ||
      (build.hasInstances() && !classic::attachAppearance(base, build)) ||
      (build.definitions && (!classic::attachVariants(base, build) ||
                             !classic::attachAbilityFactory(base, build))) ||
      (build.hasInstances() && !classic::attachGrants(base, build)) ||
      !AttachObjectLoader(base, build) ||
      classic::AttachDetour(reinterpret_cast<PVOID*>(&internString),
                            reinterpret_cast<PVOID>(OnInternString)) != NO_ERROR ||
      classic::AttachDetour(reinterpret_cast<PVOID*>(&update), reinterpret_cast<PVOID>(OnUpdate)) != NO_ERROR ||
      classic::AttachDetour(reinterpret_cast<PVOID*>(&reset), reinterpret_cast<PVOID>(OnReset)) != NO_ERROR) {
    DetourTransactionAbort();
    OutputDebugStringA("ScriptHookWar3: hook staging aborted\n");
    return false;
  }
  // The startup ASI owns process-lifetime callbacks. Miles may release its
  // module reference before Game.dll calls Reset for the last time.
  HMODULE owner{};
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                          reinterpret_cast<LPCWSTR>(&OnReset), &owner)) {
    DetourTransactionAbort();
    return false;
  }
  if (DetourTransactionCommit() != NO_ERROR) {
    OutputDebugStringA("ScriptHookWar3: hook commit failed\n");
    return false;
  }
  g_engineBase = base;
  g_build = &build;
  OutputDebugStringA("ScriptHookWar3: adapter installed\n");
  return true;
}
