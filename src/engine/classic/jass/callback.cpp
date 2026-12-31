#include "pch.h"
#include "engine/classic/adapter.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/jass/handles.h"
#include "engine/classic/jass/callback.h"
#include "engine/classic/jass/vm.h"
#include "engine/classic/jass/callback_session.h"
#include "engine/classic/jass/symbols.h"
#include "runtime/mod_session.h"

#include <detours/detours.h>
#include <intrin.h>
#include <deque>
#include "engine/classic/objects/objects.h"
#include <unordered_map>

namespace {
  using IsUnitType = size_t(__cdecl*)(uint32_t, uint32_t);
  IsUnitType original{};
  constexpr size_t callbackTag = 0x3f3f3f3f;

  // Game.dll owns the slot index. Each VM has its own code and symbol tables.
  using Code = const uint32_t*;
  using Intern = uint32_t(__thiscall*)(size_t, Code);
  using Name = const char*(__thiscall*)(size_t, Code);
  using Resolve = Code(__thiscall*)(size_t, const char*);
  Intern intern;
  Name nameOf;
  Resolve resolve;
  size_t loadReturn;
  bool observedCodeTable{};
  size_t selectedVM{};

  bool registrationClosed = false;
  constexpr auto prefix = "@shw3/1/";
  auto& Registry() {
    static std::map<std::string, PersistentAction, std::less<>> callbacks;
    return callbacks;
  }

  // Pointers handed to the VM must survive all subsequent insertions.
  struct Action {
    std::function<void()> invoke;
    uint32_t code[14];
    size_t ownerVM{};
  };
  std::deque<Action> actions;
  std::unordered_map<Code, std::string> names;

  size_t __cdecl Dispatch(uint32_t id, uint32_t type) {
    if (type != callbackTag) return original(id, type);
    if (id && id <= actions.size() && actions[id - 1].invoke) {
      // An early restored action can allocate more code before SessionReady.
      // Use its reader VM for this dispatch only, including nested dispatch.
      auto& action = actions[id - 1];
      const auto outer = selectedVM;
      selectedVM = action.ownerVM;
      action.invoke();
      selectedVM = outer;
    }
    return 0;
  }

  bool Bind() {
    auto node = GetNativeFuncNode("IsUnitType");
    if (!node) return false;
    if (node.address() != reinterpret_cast<PROC>(Dispatch)) {
      original = reinterpret_cast<IsUnitType>(node.address());
      *node.target = reinterpret_cast<PROC>(Dispatch);
    }
    return true;
  }

  // Names are serialized before the game reconstructs live abilities. The
  // normal state table is still empty here. Reuse the same reverse entries
  // across edits and saves, never renumber a script's code slots.
  constexpr std::string_view objectPrefix = "@shw3/objects/";
  struct Slot { Code code; size_t label; };
  std::vector<Slot> objectSlots;
  std::string incoming;
  bool complete{}, invalid{};

  void AssignName(size_t label, const char* value) {
    using Assign = void(__thiscall*)(size_t, const char*);
    reinterpret_cast<Assign>(g_engineBase + g_build->assignName)(label, value);
  }

  size_t Remember(size_t vm, Code code, std::string name) {
    if (!g_build->reverseInsert) {
      names.emplace(code, std::move(name));
      return 0;
    }
    // Mirror only the reverse half of native function registration. No
    // forward aliases: two persistent actions may have the same name.
    using Insert = size_t(__thiscall*)(size_t, Code, int, int);
    auto table = MemRead(vm + g_build->vmCode + 12);
    auto node = reinterpret_cast<Insert>(g_engineBase + g_build->reverseInsert)(table, code, 0, 0);
    MemWrite<Code>(node, code);
    if (auto key = g_build->jass.reverseKey) MemWrite<Code>(node + key, code);
    AssignName(node + 0x18, name.c_str());
    return node + 0x18;
  }

  // The six Classic readers use a 2048-byte buffer including NUL.
  // '+' continues a snapshot, '.' publishes its last piece, '-' is spare.
  constexpr size_t chunk = 1984, maxSlots = 1024;
  static_assert(objectPrefix.size() + 1 + chunk < 2048);
  bool Receive(std::string_view part) {
    if (objectSlots.size() > maxSlots) return false;
    if (part == "-") return incoming.empty();
    if (complete || part.size() < 2 || part.size() > 1 + chunk) return false;
    const char tag = part.front();
    part.remove_prefix(1);
    incoming += part;
    if (tag == '+') return part.size() == chunk;
    if (tag != '.') return false;
    complete = classic::restoreObjects(incoming);
    incoming.clear();
    return complete;
  }

  Action* Make(size_t vm, std::function<void()> callback) {
    // During deserialization the destination VM may not yet be in slot 1.
    auto index = FindSymbol(vm, "IsUnitType");
    if (!index || !Bind()) return nullptr;

    // Initialize a scratch register before PUSH, preserving VM validation.
    constexpr size_t scratch = 0xd0 << 16;
    constexpr size_t loadInteger = 0x0c000400 | scratch;
    constexpr size_t push = 0x13000000 | scratch;
    const auto id = static_cast<uint32_t>(actions.size() + 1);
    actions.push_back({std::move(callback), {
      loadInteger, id, push, 0,
      loadInteger, callbackTag, push, 0,
      0x15000000, static_cast<uint32_t>(index),
      0x27000000, 0, 0x04000000, 0
    }, vm});
    return &actions.back();
  }

  HCode Create(std::string name, const std::function<void()>& callback) {
    if (!intern) return nullptr;
    const auto vm = SelectedScriptVM();
    if (!vm || !callback) return nullptr;
    auto* action = Make(vm, callback);
    if (!action) return nullptr;
    Remember(vm, action->code, std::move(name));
    return MemPtr(static_cast<size_t>(intern(vm, action->code))).handle;
  }

#ifdef _M_X64
  const char* SaveName(size_t vm, Code code) {
#else
  const char* __fastcall SaveName(size_t vm, void*, Code code) {
#endif
    const auto it = names.find(code);
    return it == names.end() ? nameOf(vm, code) : it->second.c_str();
  }

#ifdef _M_X64
  Code LoadCode(size_t vm, const char* name) {
#else
  Code __fastcall LoadCode(size_t vm, void*, const char* name) {
#endif
    // Only consume names from the VM code-table reader. Normal JASS lookups
    // keep their original semantics, including unresolved map symbols.
    if (reinterpret_cast<size_t>(_ReturnAddress()) != loadReturn || !name) return resolve(vm, name);
    // Even saves made without SHW3 restore map functions through this reader.
    if (!observedCodeTable) {
      observedCodeTable = true;
      SessionTrace("JASS restoring saved code table");
    }
    if (!std::string_view(name).starts_with("@shw3/")) return resolve(vm, name);

    const bool object = std::string_view(name).starts_with(objectPrefix);
    if (!object) mods::ObserveSlot(name);
    const auto it = Registry().find(name);
    Action* action = nullptr;
    if (it != Registry().end() && it->second) action = Make(vm, it->second);
    else if (auto handler = mods::RestoredAction(name)) action = Make(vm, std::move(handler));
    if (!action) {
      if (!object && std::string_view(name) != prefix && !std::string_view(name).starts_with("@shw3/table/"))
        OutputDebugStringA("ScriptHookWar3: persistent action unavailable, retaining an inert slot\n");
      // Preserve the slot and name on another save, even with a missing mod.
      actions.push_back({{}, {0x27000000, 0, 0x04000000, 0}});
      action = &actions.back();
    }
    auto label = Remember(vm, action->code, name);
    if (object) {
      objectSlots.push_back({action->code, label});
      if (!invalid && !Receive(std::string_view(name).substr(objectPrefix.size()))) {
        invalid = true;
        OutputDebugStringA("ScriptHookWar3: object snapshot restore failed\n");
      }
    }
    return action->code;
  }
}

bool mods::ObjectsReady() { return !invalid && incoming.empty() && classic::restoreVariants(); }

bool mods::ReserveObjects(size_t bytes) {
  auto vm = SelectedScriptVM();
  if (!vm || !intern || bytes > chunk * maxSlots) return false;
  while (objectSlots.size() * chunk < bytes) {
    actions.push_back({{}, {0x27000000, 0, 0x04000000, 0}});
    auto code = actions.back().code;
    auto label = Remember(vm, code, std::string(objectPrefix) + "-");
    if (!intern(vm, code)) return false;
    objectSlots.push_back({code, label});
  }
  return true;
}

void mods::SaveObjects(std::string_view bytes) {
  for (auto [code, label] : objectSlots) {
    std::string name(objectPrefix);
    name += bytes.empty() ? '-' : bytes.size() > chunk ? '+' : '.';
    auto part = bytes.substr(0, chunk);
    name += part;
    bytes.remove_prefix(part.size());
    if (label) AssignName(label, name.c_str());
    else names.at(code) = std::move(name);
  }
}

bool mods::AddMarker(std::string name) {
  actions.push_back({{}, {0x27000000, 0, 0x04000000, 0}});
  auto code = actions.back().code;
  const auto vm = SelectedScriptVM();
  if (!vm || !intern) return false;
  Remember(vm, code, std::move(name));
  return intern(vm, code) != 0;
}

HCode mods::AddAction(std::string name, std::function<void()> handler) {
  return Create(std::move(name), handler);
}

bool AttachCallbackHooks(size_t base, const GameBuild& build) {
  // Module initialization has finished. Resolution must see a fixed registry,
  // even if a load event runs before the first ScriptInit.
  registrationClosed = true;
  intern = reinterpret_cast<Intern>(base + build.internCode);
  nameOf = reinterpret_cast<Name>(base + build.codeName);
  resolve = reinterpret_cast<Resolve>(base + build.resolveCode);
  loadReturn = base + build.readCodeCall + 5;
  return (build.reverseInsert || DetourAttach(reinterpret_cast<PVOID*>(&nameOf), reinterpret_cast<PVOID>(SaveName)) == NO_ERROR) &&
         DetourAttach(reinterpret_cast<PVOID*>(&resolve), reinterpret_cast<PVOID>(LoadCode)) == NO_ERROR;
}

size_t SelectedScriptVM() { return selectedVM; }
void SelectCallbackVM(size_t vm) { selectedVM = vm; }

void ResetCallbacks() {
  classic::resetScriptSymbols();
  selectedVM = 0;
  observedCodeTable = false;
  names.clear();
  objectSlots.clear();
  incoming.clear();
  complete = invalid = false;
  actions.clear();
}

bool RegisterPersistentAction(std::string_view key, PersistentAction handler) {
  if (registrationClosed || !handler || key.empty() || key.size() > 120 ||
      key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-/") != key.npos)
    return false;
  const auto [it, added] = Registry().emplace(std::string(prefix).append(key), handler);
  if (!added) it->second = nullptr; // No registration-order winner for duplicate keys.
  return added;
}

HCode CreatePersistentAction(std::string_view key) {
  if (!g_build || !intern) return nullptr;
  const auto it = Registry().find(std::string(prefix).append(key));
  if (it == Registry().end() || !it->second) return nullptr;
  return Create(it->first, it->second);
}

HCode CreateJassCallback(const std::function<void()>& callback) {
  return Create(prefix, callback);
}
