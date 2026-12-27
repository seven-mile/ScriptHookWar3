#pragma once
#include "engine/classic/jass/handles.h"
#include <string_view>

namespace mods {
  bool HasSavedModule(std::string_view id);
  void ObserveSlot(std::string_view name);
  std::function<void()> ResolveAction(std::string_view name);
  std::function<void()> RestoredAction(std::string_view name);
  void Start();
  void Frame();
  bool HasUI(); // Derived once after Start from running on_ui callbacks.
  void UI();
  void End();

  // Code-table adapter. Marker slots have a return-only body.
  bool ObjectsReady();
  bool ReserveObjects(size_t bytes);
  void SaveObjects(std::string_view bytes);
  bool AddMarker(std::string name);
  HCode AddAction(std::string name, std::function<void()> handler);
}
