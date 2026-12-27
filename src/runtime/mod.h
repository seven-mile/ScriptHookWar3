#pragma once
#include "pch.h"
#include "engine/classic/jass/handles.h"
#include <string_view>

// Borrowed for this call only, on the game thread. Each mod has a separate
// game-owned table. Use stable integer field IDs and store logical data only.
class ModState {
public:
  ModState(const ModState&) = delete;
  int Get(int field, int fallback = 0) const;
  void Set(int field, int value) const;
  HCode Anonymous(std::function<void(ModState&)> handler) const;
  HCode Action(std::string_view name) const;

private:
  friend struct ModRuntime;
  ModState(HObject table, std::string_view id) : table_(table), id_(id) {}
  HObject table_;
  std::string_view id_;
};

using ModHandler = std::function<void(ModState&)>;
struct ModSpec {
  std::string id;
  int schema;
  ModHandler onCreate{};  // First attachment only. Install triggers here.
  ModHandler onRestore{}; // Before the first restored action or frame.
  ModHandler onFrame{};
  ModHandler onUI{};
  std::function<void()> onEnd{};  // Host cleanup only. The VM is already gone.
  std::map<std::string, ModHandler> actions;
};

// Call once during module initialization. IDs and action names are permanent.
bool RegisterMod(ModSpec spec);
