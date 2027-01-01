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

  bool Validate(size_t base, const GameBuild& b) {
    const Probe probe{base, b};
    if (b.instances && !ValidateInstances(base, b)) return false;
    if (b.agents.check == AgentLayout::Check::PlayerRoundTrip &&
        (!probe.readableCode(b.agents.resolve, 1) || !probe.readableCode(b.handles.toHandle, 1))) {
      SessionTrace("agent entry unavailable");
      return false;
    }
    const auto site = base + b.stringSite;
    if (!probe.readableCode(b.stringSite, 5) || !probe.readableCode(b.internString, 5) ||
        MemRead<BYTE>(site) != (sizeof(void*) == 8 ? 0xe9 : 0xe8) ||
        MemReadOffsetPtr<size_t>(site + 1) != base + b.internString) {
      SessionTrace("string interner mismatch");
      return false;
    }
    auto handler = b.update + b.framePrefix.size();
    const bool frameAnchor = b.updateSlot ? MemRead(base + b.updateSlot) == base + b.update
                                          : probe.calls(b.clockCall, b.clockSetter);
    if (!frameAnchor || !probe.matches(b.update, b.framePrefix) ||
        (b.frameHandler && (!probe.readableCode(handler, 4) || MemRead(base + handler) != base + b.frameHandler))) {
      SessionTrace("frame mismatch");
      OutputDebugStringA("ScriptHookWar3: frame mismatch\n");
      return false;
    }
#ifdef _M_X64
    constexpr auto resetPrefix = "\x48\x83\xec\x28\xb9\x05\x00\x00\x00"sv;
#else
    const auto resetPrefix = b.stackGlobals ? "\x6a\x05"sv : "\xb9\x05\x00\x00\x00"sv;
#endif
    if (!probe.matches(b.reset, resetPrefix) || !probe.calls(b.reset + resetPrefix.size(), b.getInstance) ||
        !probe.matches(b.lookupNative, b.lookupPrefix) || !probe.calls(b.lookupCall, b.getInstance)) {
      SessionTrace("manager mismatch");
      OutputDebugStringA("ScriptHookWar3: JASS manager mismatch\n");
      return false;
    }
    if (b.verifyExtra && !b.verifyExtra(base, b)) return false;
    if (!probe.matches(b.internCode, b.internPrefix) || !probe.calls(b.internCall, b.internCode) ||
        !probe.matches(b.codeName, b.namePrefix) || !probe.calls(b.writeCodeCall, b.codeName) ||
        !probe.matches(b.resolveCode, b.resolvePrefix) || !probe.calls(b.readCodeCall, b.resolveCode)) {
      SessionTrace("code table mismatch");
      OutputDebugStringA("ScriptHookWar3: code table mismatch\n");
      return false;
    }
    return true;
  }

  bool Install(size_t base, const GameBuild& build) {
    if (g_build || !Validate(base, build)) {
      SessionTrace("ABI mismatch");
      return false;
    }
    const bool installed = InstallSessionHooks(base, build);
    SessionTrace(installed ? "installed" : "install failed");
    return installed;
  }

  const GameBuild* Match(size_t base, EngineImage image) {
    if (!base) return nullptr;
    // The module is already mapped by the Windows loader.
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != (sizeof(void*) == 8 ? IMAGE_FILE_MACHINE_AMD64 : IMAGE_FILE_MACHINE_I386) ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR_MAGIC) return nullptr;
    for (const auto& build : classic::catalog::builds) {
      if (build.image != image || nt->FileHeader.TimeDateStamp != build.timestamp ||
          nt->OptionalHeader.SizeOfImage != build.imageSize) continue;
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
      KillTimer(nullptr, timer);
      Install(base, *build);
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
  return {.instances = g_build->instances, .selection = g_build->selection != 0,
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
  if (build->startup == Startup::WorldFrame)
    return SetTimer(nullptr, 0, 100, OnStartup) != 0;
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
