#include "pch.h"
#include "engine/classic/adapter.h"
#include "host/image.h"
#include "engine/classic/builds.inc"

// Optional test log. Never assume that a debugger is attached.
void SessionTrace(const char* message) {
  wchar_t path[MAX_PATH];
  const auto n = GetEnvironmentVariableW(L"SHW3_SESSION_LOG", path, MAX_PATH);
  if (!n || n >= MAX_PATH) return;
  const auto file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return;
  DWORD written;
  WriteFile(file, message, static_cast<DWORD>(strlen(message)), &written, nullptr);
  WriteFile(file, "\n", 1, &written, nullptr);
  CloseHandle(file);
}

namespace {
  using namespace std::string_view_literals;
  using classic::catalog::Probe;

  bool ValidateInstances(size_t base, const GameBuild& b) {
    const Probe probe{base, b};
    const auto& c = b.combat;
    if (!probe.calls(c.addSpeed + c.factorCall, c.speedFactor) ||
        !probe.calls(b.ability.notifyOwner + AbilityLayout::notifyOwnerCall, b.ability.resolveOwner))
      return false;
    for (auto entry : {c.addDice, c.addBase, c.addBonus, c.addSpeed, c.addArmor,
                       b.vitals.addLife, b.vitals.addMana, b.vitals.addModifier, b.vitals.resolveProperty,
                       b.animation.position.callback, b.animation.position.bind,
                       b.animation.rotation.callback, b.animation.rotation.bind,
                       b.attachment.resolve, b.attachment.create, b.attachment.rebind,
                       b.animation.count, b.animation.describe, b.animation.play,
                       b.appearance.itemRefresh, b.appearance.position, b.appearance.environment,
                       b.spell.remaining, b.changeType, b.playerTechCount, b.movement.flatBonus, b.movement.addSpeed,
                       b.queue.remaining, b.queue.cancel,
                       b.ability.resolveLink, b.ability.resolveOwner, b.ability.disable, b.ability.enable}) {
      if (!entry || !probe.readableCode(entry, 1)) return false;
    }
    return true;
  }

  const char* Mismatch(size_t base, const GameBuild& b) {
    const Probe probe{base, b};
    if (b.hasInstances() && !ValidateInstances(base, b)) return "instance mismatch";
    if (b.agents.check == AgentLayout::Check::PlayerRoundTrip &&
        (!probe.readableCode(b.agents.resolve, 1) || !probe.readableCode(b.handles.toHandle, 1))) {
      return "agent entry unavailable";
    }
    const auto site = base + b.stringSite;
    if (!probe.readableCode(b.stringSite, 5) || !probe.readableCode(b.internString, 5) ||
        MemRead<BYTE>(site) != (sizeof(void*) == 8 ? 0xe9 : 0xe8) ||
        MemReadOffsetPtr<size_t>(site + 1) != base + b.internString) {
      return "string interner mismatch";
    }
    auto handler = b.update + b.framePrefix.size();
    const auto* clock = std::get_if<GameBuild::ClockCall>(&b.frameAnchor);
    const bool frameAnchor = clock ? probe.calls(clock->site, clock->setter)
        : probe.pointsTo(std::get<GameBuild::FrameSlot>(b.frameAnchor).rva, b.update);
    if (!frameAnchor || !probe.matches(b.update, b.framePrefix) ||
        (b.frameHandler && (!probe.readableCode(handler, 4) || MemRead(base + handler) != base + b.frameHandler))) {
      return "frame mismatch";
    }
#ifdef _M_X64
    constexpr auto resetPrefix = "\x48\x83\xec\x28\xb9\x05\x00\x00\x00"sv;
#else
    const auto resetPrefix = b.stackGlobals ? "\x6a\x05"sv : "\xb9\x05\x00\x00\x00"sv;
#endif
    if (!probe.matches(b.reset, resetPrefix) || !probe.calls(b.reset + resetPrefix.size(), b.getInstance) ||
        !probe.matches(b.lookupNative, b.lookupPrefix) || !probe.calls(b.lookupCall, b.getInstance)) {
      return "manager mismatch";
    }
    if (b.verifyExtra && !b.verifyExtra(base, b)) return "extra probe mismatch";
    if (!probe.matches(b.internCode, b.internPrefix) || !probe.calls(b.internCall, b.internCode) ||
        !probe.matches(b.codeName, b.namePrefix) || !probe.calls(b.writeCodeCall, b.codeName) ||
        !probe.matches(b.resolveCode, b.resolvePrefix) || !probe.calls(b.readCodeCall, b.resolveCode)) {
      return "code table mismatch";
    }
    return nullptr;
  }

  bool Install(size_t base, const GameBuild& build, UINT_PTR retryTimer = 0) {
    if (g_build) {
      if (retryTimer) KillTimer(nullptr, retryTimer);
      return false;
    }
    if (auto error = Mismatch(base, build)) {
      // A deferred image can expose the frame before its JASS callees.
      // Retry read-only checks, never a partially applied installation.
      static const char* lastError{};
      if (!retryTimer || error != lastError) SessionTrace(error);
      lastError = error;
      return false;
    }
    if (retryTimer) KillTimer(nullptr, retryTimer);
    const bool installed = InstallSessionHooks(base, build);
    SessionTrace(installed ? "installed" : "install failed");
    return installed;
  }

  const GameBuild* Match(size_t base, EngineImage image) {
    const auto identity = client::identify(reinterpret_cast<HMODULE>(base));
    for (const auto& build : classic::catalog::builds) {
      if (build.image != image || identity != build.identity) continue;
      return &build;
    }
    return nullptr;
  }

  struct Engine {
    size_t base;
    const GameBuild* build;
  };

  Engine FindEngine() {
    // The process name is user-controlled. Only the mapped engine identifies a build.
    const auto main = reinterpret_cast<size_t>(GetModuleHandleW(nullptr));
    if (const auto* build = Match(main, EngineImage::Main)) return {main, build};
    const auto dll = reinterpret_cast<size_t>(GetModuleHandleW(L"Game.dll"));
    return {dll, Match(dll, EngineImage::GameDll)};
  }

  void CALLBACK OnStartup(HWND, UINT, UINT_PTR timer, DWORD) {
    const auto [base, build] = FindEngine();
    // Some hosts make the world frame available only after entering a map.
    // Stay on the message thread and wait for its actual implementation.
    if (build && build->startup == Startup::WorldFrame) {
      const Probe probe{base, *build};
      if (!probe.matches(build->update, build->framePrefix)) return;
      Install(base, *build, timer);
      return;
    }
    KillTimer(nullptr, timer);
    SessionTrace("message loop");
    if (build && build->startup == Startup::MessageLoop) {
      if (build->image == EngineImage::Main) {
        if (!ExecutableImageReady() || !FinishExecutableImage()) {
          AbandonExecutableImage();
          SessionTrace("image preparation incomplete");
          return;
        }
      }
      Install(base, *build);
    }
  }
}

SessionFeatures SessionSupport() {
  return {.instances = g_build->hasInstances(), .selection = g_build->selection != 0,
          .ui = g_build->graphics.entry != 0, .objects = g_build->objects.load != 0,
          .scripts = g_build->scriptReader.entry != 0};
}

bool StartAdapter() {
  SessionTrace("module");
  if (g_build) return false;
  const auto [base, build] = FindEngine();
  if (!build) {
    OutputDebugStringA("ScriptHookWar3: unsupported engine image\n");
    return false;
  }
  if (build->startup == Startup::Attach) return Install(base, *build);
  if (build->startup == Startup::WorldFrame) {
    // Poll on the message thread. This interval limits idle work in the
    // menu, not the time the client is assumed to need for initialization.
    constexpr UINT probeIntervalMs = 100;
    return SetTimer(nullptr, 0, probeIntervalMs, OnStartup) != 0;
  }
  if (build->image == EngineImage::Main && !PrepareExecutableImage()) {
    AbandonExecutableImage();
    SessionTrace("image preparation failed");
    return false;
  }
  SessionTrace("attached");
  if (!SetTimer(nullptr, 0, 1, OnStartup)) {
    AbandonExecutableImage();
    return false;
  }
  return true;
}
