#include "pch.h"
#include "engine/classic/builds.inc"
#include "engine/classic/adapter.h"
#include "ui/host.h"
#include <detours/detours.h>

namespace {
  using Path = GameBuild::Graphics::Path;

  void render(size_t gx) {
    if (!g_build) return;
    auto& binding = g_build->graphics;
    auto* device = *reinterpret_cast<void**>(gx + binding.device);
#ifndef _M_X64
    if (binding.path == Path::Scene8) return ui::submit(ui::direct3D8, device);
#endif
    ui::submit(ui::direct3D9, device);
  }

  // Draw inside the game's scene, before EndScene. Later Gx1 clients
  // combine this with Present and forward an additional flag.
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
}

bool AttachUI(size_t base, const GameBuild& build) {
  const classic::catalog::Probe probe{base, build};
  if (build.graphics.prefix.empty() || !probe.matches(build.graphics.entry, build.graphics.prefix)) {
    SessionTrace("UI disabled: graphics entry mismatch");
    OutputDebugStringA("ScriptHookWar3: UI disabled, graphics entry mismatch\n");
    return true;
  }
  auto entry = base + build.graphics.entry;
#ifndef _M_X64
  if (build.graphics.path != Path::Submit9) {
    scene = reinterpret_cast<EndScene>(entry);
    return DetourAttach(reinterpret_cast<PVOID*>(&scene), reinterpret_cast<PVOID>(onScene)) == NO_ERROR;
  }
#endif
  submit = reinterpret_cast<Submit>(entry);
  return DetourAttach(reinterpret_cast<PVOID*>(&submit), reinterpret_cast<PVOID>(onSubmit)) == NO_ERROR;
}
