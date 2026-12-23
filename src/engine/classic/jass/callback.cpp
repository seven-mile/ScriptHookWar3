#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/jass/handles.h"
#include "engine/classic/jass/callback.h"
#include "engine/classic/jass/vm.h"
#include "engine/classic/jass/callback_session.h"
#include "runtime/mod_session.h"

#include <detours/detours.h>
#include <intrin.h>
#include <deque>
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
  size_t selectedVM{};
  size_t CallbackVM() {
    return selectedVM;
  }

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

  void Remember(size_t vm, Code code, std::string name) {
    if (!g_build->reverseInsert) {
      names.emplace(code, std::move(name));
      return;
    }
    // Mirror only the reverse half of native function registration. No
    // forward aliases: two persistent actions may have the same name.
    using Insert = size_t(__thiscall*)(size_t, Code, int, int);
    using Assign = void(__thiscall*)(size_t, const char*);
    auto table = MemRead(vm + g_build->vmCode + 12);
    auto node = reinterpret_cast<Insert>(g_engineBase + g_build->reverseInsert)(table, code, 0, 0);
    MemWrite<Code>(node, code);
    if (auto key = g_build->jass.reverseKey) MemWrite<Code>(node + key, code);
    reinterpret_cast<Assign>(g_engineBase + g_build->assignName)(node + 0x18, name.c_str());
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
    const auto vm = CallbackVM();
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
    if (reinterpret_cast<size_t>(_ReturnAddress()) != loadReturn || !name ||
        !std::string_view(name).starts_with("@shw3/")) return resolve(vm, name);

    mods::ObserveSlot(name);
    const auto it = Registry().find(name);
    Action* action = nullptr;
    if (it != Registry().end() && it->second) action = Make(vm, it->second);
    else if (auto handler = mods::RestoredAction(name)) action = Make(vm, std::move(handler));
    if (!action) {
      if (std::string_view(name) != prefix && !std::string_view(name).starts_with("@shw3/table/"))
        OutputDebugStringA("ScriptHookWar3: persistent action unavailable, retaining an inert slot\n");
      // Preserve the slot and name on another save, even with a missing mod.
      actions.push_back({{}, {0x27000000, 0, 0x04000000, 0}});
      action = &actions.back();
    }
    Remember(vm, action->code, name);
    return action->code;
  }
}

bool mods::AddMarker(std::string name) {
  actions.push_back({{}, {0x27000000, 0, 0x04000000, 0}});
  auto code = actions.back().code;
  const auto vm = CallbackVM();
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

void SelectCallbackVM(size_t vm) { selectedVM = vm; }

void ResetCallbacks() {
  selectedVM = 0;
  names.clear();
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
