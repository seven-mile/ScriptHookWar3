#include "pch.h"
#include "engine/classic/probe.h"
#include "engine/classic/adapter.h"
#include "engine/classic/detour.h"
#include "ui/host.h"
#include "runtime/mod_session.h"
#include <detours/detours.h>

namespace {
  using Graphics = GameBuild::Graphics;
  const ui::Graphics* renderer{};

  void render(size_t gx) {
    auto device = *reinterpret_cast<void**>(gx + g_build->graphics.device);
    ui::submit(*renderer, device);
  }

  // Gx entry signatures are independent of the Direct3D interface in use.
#ifndef _M_X64
  using EndScene = size_t(__thiscall*)(size_t);
  EndScene scene;
  size_t __fastcall onScene(size_t gx, void*) {
    render(gx);
    return scene(gx);
  }
#endif
  using Submit = size_t(__thiscall*)(size_t, size_t);
  Submit submit;
#ifdef _M_X64
  size_t onSubmit(size_t gx, size_t flags) {
#else
  size_t __fastcall onSubmit(size_t gx, void*, size_t flags) {
#endif
    render(gx);
    return submit(gx, flags);
  }

  bool attach(const Graphics& binding) {
    const auto entry = g_engineBase + binding.entry;
#ifndef _M_X64
    if (binding.callback == Graphics::Callback::EndScene) {
      scene = reinterpret_cast<EndScene>(entry);
      return classic::AttachDetour(reinterpret_cast<PVOID*>(&scene), reinterpret_cast<PVOID>(onScene)) == NO_ERROR;
    }
#endif
    if (binding.callback != Graphics::Callback::Submit) return false;
    submit = reinterpret_cast<Submit>(entry);
    return classic::AttachDetour(reinterpret_cast<PVOID*>(&submit), reinterpret_cast<PVOID>(onSubmit)) == NO_ERROR;
  }

  bool install() {
    const auto& binding = g_build->graphics;
    const classic::catalog::Probe probe{g_engineBase, *g_build};
    if (binding.prefix.empty() || !probe.matches(binding.entry, binding.prefix)) {
      SessionTrace("UI disabled: graphics entry mismatch");
      return false;
    }
    switch (binding.backend) {
#ifndef _M_X64
      case Graphics::Backend::D3D8: renderer = &ui::direct3D8; break;
#endif
      case Graphics::Backend::D3D9: renderer = &ui::direct3D9; break;
      default: return false;
    }
    if (DetourTransactionBegin() != NO_ERROR) return false;
    if (DetourUpdateThread(GetCurrentThread()) != NO_ERROR || !attach(binding)) {
      DetourTransactionAbort();
      return false;
    }
    return DetourTransactionCommit() == NO_ERROR;
  }
}

// First session with a running on_ui callback. This optional transaction can
// fail independently of the core adapter. Like the core hooks it lives for
// the process, while the UI context and device resources live for a session.
void StartSessionUI() {
  if (!mods::HasUI()) return;
  static const bool installed = install();
  if (!installed) {
    SessionTrace("UI unavailable: could not install graphics hook");
    OutputDebugStringA("ScriptHookWar3: optional graphics hook unavailable\n");
    return;
  }
  ui::start();
}
