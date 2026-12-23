#include "pch.h"
#include "engine/classic/adapter.h"
#include "engine/classic/objects/assets.h"
#include "engine/classic/objects/objects.h"
#include "lua/lua_mods.h"

// The fixture writes field 1 from a session timer. Consume it on the next
// frame, outside Lua, using the original package plan for every undo.
std::vector<ModSpec> DiscoverPublicationFixtures() {
  auto mods = DiscoverLuaMods();
  const auto& plan = classic::sessionPlan();
  if (mods.size() != 1 || plan.size() != 1 || mods.front().id != "golden")
    return mods;
  auto& frame = mods.front().onFrame;
  frame = [run = std::move(frame)](ModState& state) {
    if (const int request = state.Get(1)) {
      state.Set(1, 0);
      auto next = classic::sessionPlan();
      next.front().scripts[0].insert(0, "local register = true\n");
      if (request == 1)
        next.front().scripts[1].insert(0, "local boost = true\n");
      SessionTrace(classic::publish(next) == classic::Publication::Applied
                     ? "published" : "publication failed");
    }
    run(state);
  };
  return mods;
}
