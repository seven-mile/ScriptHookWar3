#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/jass/handles.h"
#include "runtime/mod.h"
#include "engine/classic/jass/callback.h"
#include "runtime/mod_session.h"
#include "engine/classic/state_store.h"
#include "lua/lua_mods.h"
#include <charconv>
#include <algorithm>

namespace {
  constexpr std::string_view marker = "@shw3/table/1/";
  constexpr std::string_view action = "@shw3/action/1/";
  constexpr int magic = 0x53485733;
  bool Valid(std::string_view part) {
    return !part.empty() && part.size() <= 48 &&
      part.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == part.npos;
  }
  int Read(HObject table, int key) {
    return state_store::Read(table, 0, key);
  }
}

int ModState::Get(int field, int fallback) const {
  return state_store::Read(table_, 1, field, fallback);
}

void ModState::Set(int field, int value) const {
  state_store::Write(table_, 1, field, value);
}

HCode ModState::Action(std::string_view name) const {
  auto key = std::format("{}{}/{}", action, id_, name);
  auto handler = mods::ResolveAction(key);
  return handler ? mods::AddAction(std::move(key), std::move(handler)) : nullptr;
}

struct ModRuntime {
  ModSpec spec;
  bool conflict{}, scripted{};
  enum Phase { Waiting, Starting, Running, Disabled };
  Phase phase = Waiting;
  bool sawAction{};
  HObject table{};

  bool Disable() {
    phase = Disabled;
    OutputDebugStringA(("ScriptHookWar3: unavailable mod state for " + spec.id + "\n").c_str());
    return false;
  }

  // Parent 0 is the table header. Verify exact identity, not just a handle
  // number or a hash. A failed check must never initialize over saved state.
  bool Matches() const {
    if (Read(table, 0) != magic || Read(table, 1) != spec.schema ||
        Read(table, 2) != static_cast<int>(spec.id.size())) return false;
    for (int i = 0; i < static_cast<int>(spec.id.size()); ++i)
      if (Read(table, 3 + i) != spec.id[i]) return false;
    return true;
  }

  void Invoke(const ModHandler& handler) const {
    if (!handler) return;
    ModState state(table, spec.id);
    handler(state);
  }

  bool Start() {
    if (phase != Waiting) return phase == Running;
    if (conflict) return Disable();
    const bool restored = table != nullptr;
    if (!restored) {
      if (sawAction) return Disable();
      table = state_store::Create(spec.id);
      if (!table) return Disable();
      auto put = [&](int key, int value) { state_store::Write(table, 0, key, value); };
      put(0, magic);
      put(1, spec.schema);
      put(2, static_cast<int>(spec.id.size()));
      for (int i = 0; i < static_cast<int>(spec.id.size()); ++i) put(3 + i, spec.id[i]);
    }
    if (!Matches()) return Disable();
    if (!restored && !mods::AddMarker(std::format("{}{}/{}", marker, spec.id,
                                                   reinterpret_cast<size_t>(table)))) return Disable();
    phase = Starting;
    Invoke(restored ? spec.onRestore : spec.onCreate);
    phase = Running;
    return true;
  }
};

namespace {
  auto& Modules() {
    static std::map<std::string, ModRuntime, std::less<>> modules;
    return modules;
  }
}

// Callback storage is reset before Modules() is cleared. Never capture
// the borrowed ModState or a Lua stack slot for a later dispatch.
HCode ModState::Anonymous(ModHandler handler) const {
  auto& owner = Modules().at(std::string(id_));
  return CreateJassCallback([&owner, handler = std::move(handler)] {
    if (owner.phase == ModRuntime::Starting || owner.phase == ModRuntime::Running)
      owner.Invoke(handler);
  });
}

static bool AddSpec(ModSpec spec, bool scripted) {
  if (!Valid(spec.id) || spec.schema <= 0) return false;
  for (const auto& [name, fn] : spec.actions)
    if (!Valid(name) || !fn) return false;
  auto [it, added] = Modules().try_emplace(spec.id);
  if (added) {
    it->second.spec = std::move(spec);
    it->second.scripted = scripted;
  } else if (!scripted) it->second.conflict = true;
  return added;
}

bool RegisterMod(ModSpec spec) {
  return !g_build && AddSpec(std::move(spec), false);
}

// The reader can run before native bindings and the first frame. Collect
// only identities here. Do not open files or run a Lua chunk in this phase.
static bool prepared{};
static std::vector<ModRuntime*> ordered;
static std::vector<std::string> pending;

bool mods::HasSavedModule(std::string_view id) {
  auto prefix = std::format("{}{}/", marker, id);
  return std::ranges::any_of(pending, [&](auto& name) { return name.starts_with(prefix); });
}

void mods::ObserveSlot(std::string_view name) {
  if (name.starts_with(marker) || name.starts_with(action)) pending.emplace_back(name);
}

static void ApplySlot(std::string_view name) {
  const bool root = name.starts_with(marker);
  if (!root && !name.starts_with(action)) return;
  name.remove_prefix(root ? marker.size() : action.size());
  const auto slash = name.find('/');
  const auto it = Modules().find(name.substr(0, slash));
  if (it == Modules().end()) return;
  auto& mod = it->second;
  if (!root) {
    mod.sawAction = true;
    return;
  }
  if (slash == name.npos || mod.table) {
    mod.Disable();
    return;
  }
  name.remove_prefix(slash + 1);
  size_t handle{};
  const auto end = name.data() + name.size();
  const auto result = std::from_chars(name.data(), end, handle);
  if (result.ec != std::errc{} || result.ptr != end || !handle) {
    mod.Disable();
    return;
  }
  mod.table = reinterpret_cast<HObject>(handle);
}

std::function<void()> mods::ResolveAction(std::string_view name) {
  if (!name.starts_with(action)) return {};
  name.remove_prefix(action.size());
  const auto slash = name.find('/');
  if (slash == name.npos) return {};
  const auto it = Modules().find(name.substr(0, slash));
  if (it == Modules().end() || it->second.conflict) return {};
  auto& mod = it->second;
  const auto fn = mod.spec.actions.find(std::string(name.substr(slash + 1)));
  if (fn == mod.spec.actions.end()) return {};
  return [&mod, handler = fn->second] {
    if (mod.phase == ModRuntime::Starting || mod.Start()) mod.Invoke(handler);
  };
}

static void Prepare() {
  if (prepared)
    return;
  prepared = true;
  if (!mods::ObjectsReady()) {
    OutputDebugStringA("ScriptHookWar3: incompatible object snapshot, session disabled\n");
    return;
  }
  for (auto& [_, mod] : Modules())
    ordered.push_back(&mod);
  for (auto& spec : DiscoverSessionMods()) {
    auto id = spec.id;
    if (!AddSpec(std::move(spec), true))
      OutputDebugStringA("ScriptHookWar3: rejected invalid or conflicting Lua descriptor\n");
    else
      ordered.push_back(&Modules().at(id));
  }
  for (const auto& name : pending)
    ApplySlot(name);
  pending.clear();
}

std::function<void()> mods::RestoredAction(std::string_view name) {
  if (!name.starts_with(action))
    return {};
  return [key = std::string(name)] {
    Prepare();
    if (auto fn = ResolveAction(key))
      fn();
  };
}

void mods::Start() {
  Prepare();
  for (auto* mod : ordered)
    mod->Start();
}

void mods::Frame() {
  for (auto* mod : ordered)
    if (mod->phase == ModRuntime::Running)
      mod->Invoke(mod->spec.onFrame);
}

bool mods::HasUI() {
  for (auto* mod : ordered)
    if (mod->phase == ModRuntime::Running && mod->spec.onUI) return true;
  return false;
}

void mods::UI() {
  for (auto* mod : ordered)
    if (mod->phase == ModRuntime::Running && mod->spec.onUI)
      mod->Invoke(mod->spec.onUI);
}

void mods::End() {
  for (auto it = ordered.rbegin(); it != ordered.rend(); ++it) {
    auto& mod = **it;
    if (mod.phase == ModRuntime::Running && mod.spec.onEnd)
      mod.spec.onEnd();
    mod.phase = ModRuntime::Waiting;
    mod.table = nullptr;
    mod.sawAction = false;
  }
  ordered.clear();
  std::erase_if(Modules(), [](const auto& entry) { return entry.second.scripted; });
  pending.clear();
  prepared = false;
}
