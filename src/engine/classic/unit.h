#pragma once
#include "engine/classic/jass/agent.h"
#include "engine/classic/jass/call.h"
#include "engine/classic/vital.h"
#include "engine/classic/objects/objects.h"
#include "objects/rawcode.h"

namespace classic {
  enum class ResourcePolicy { Absolute, Ratio, Deficit, Keep };
  struct TypeChange {
    ResourcePolicy life = ResourcePolicy::Ratio, mana = ResourcePolicy::Ratio;
    bool updateAbilities = true;
  };

  inline int UnitTypeId(size_t handle) {
    return CallFn<int>("GetUnitTypeId", handle);
  }

  enum class ChangeResult { Applied, InvalidUnit, UnknownType, Unsupported, NotApplied };

  inline ChangeResult ChangeUnitType(size_t handle, uint64_t identity, std::string_view id, TypeChange options) {
    const auto current = UnitTypeId(handle);
    if (!current || UnitDead(handle) || CallFn<float>("GetWidgetLife", handle) <= 0.405f) return ChangeResult::InvalidUnit;
    const auto target = objects::rawcode::toEngine(id);
    if (target == current) return ChangeResult::Applied;
    if (!target || !publishedUnit(std::string(id))) return ChangeResult::UnknownType;
    const auto hero = [](char c) { return c >= 'A' && c <= 'Z'; };
    if (hero(objects::rawcode::fromEngine(current)[0]) != hero(id[0])) return ChangeResult::Unsupported;

    // War3's morph path updates player counts, food and model scale. The
    // optional ability context and trailing flag stay at their native defaults.
    constexpr int morphFlags = 0x522;
    using Change = void(__thiscall*)(size_t, int, int, int, int, int, int, int, int, size_t, int);
    const auto mode = [](ResourcePolicy p) { return p == ResourcePolicy::Keep ? 0 : int(p); };
    const auto unit = BorrowAgent(handle);
    if (!unit || AgentIdentity(unit) != identity) return ChangeResult::InvalidUnit;
    reinterpret_cast<Change>(g_engineBase + g_build->changeType)(
        unit, target, morphFlags, options.life != ResourcePolicy::Keep, options.mana != ResourcePolicy::Keep,
        mode(options.life), mode(options.mana), 1, options.updateAbilities, 0, 0);

    // The native returns void and may run game code. Re-resolve before observing it.
    const auto after = ResolveAgent(handle, "unit");
    return after && after->identity == identity && UnitTypeId(handle) == target
        ? ChangeResult::Applied : ChangeResult::NotApplied;
  }
}
