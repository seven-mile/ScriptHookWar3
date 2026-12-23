#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/jass/handles.h"
#include "engine/classic/state_store.h"
#include "engine/classic/jass/call.h"

// Only use game-owned objects. Never call SaveGameCache, which writes
// campaign data outside the save. Keep the ID distinct on case-folding hosts.
HObject state_store::Create(std::string_view id) {
  if (g_build->hasTables) return CallFn<HObject>("InitHashtable");
  std::string name = "shw3-";
  for (unsigned char c : id) name += std::format("{:02x}", c);
  name += ".w3v";
  auto cache = CallFn<HObject>("InitGameCache", name.c_str());
  if (!cache || CallFn<int>("HaveStoredInteger", cache, "header", "0")) return nullptr;
  return cache;
}

int state_store::Read(HObject store, int parent, int key, int fallback) {
  if (g_build->hasTables) {
    return CallFn<int>("HaveSavedInteger", store, parent, key)
      ? CallFn<int>("LoadInteger", store, parent, key) : fallback;
  }
  const auto mission = parent ? "fields" : "header";
  const auto field = std::to_string(key);
  return CallFn<int>("HaveStoredInteger", store, mission, field.c_str())
    ? CallFn<int>("GetStoredInteger", store, mission, field.c_str()) : fallback;
}

void state_store::Write(HObject store, int parent, int key, int value) {
  if (g_build->hasTables)
    CallFn<void>("SaveInteger", store, parent, key, value);
  else
    CallFn<void>("StoreInteger", store, parent ? "fields" : "header", std::to_string(key).c_str(), value);
}
