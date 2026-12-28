#pragma once
#include "engine/classic/ability.h"

namespace classic {
  // Only the growth coefficients require direct member access. The native
  // getters already account for level growth and active ability contributions.
  struct Hero {
    size_t handle, ability;

    static Hero borrow(size_t handle) {
      const auto u = BorrowAgent(handle);
      const auto a = u ? MemRead(u + g_build->hero.component) : 0;
      if (!a || AbilityId(a) != objects::rawcode::toEngine("AHer") || AbilityOwner(a) != u)
        return {};
      return {handle, a};
    }

    struct Attribute {
      size_t handle;
      const char *getter, *setter;
      float growth;

      int value(bool bonuses) const { return CallFn<int>(getter, handle, bonuses); }
      void set(int base, bool delta) const {
        // Both modes change the base. The flag selects how current HP/MP follow.
        CallFn<void>(setter, handle, base, delta);
      }
    };

    Attribute strength() const {
      return {handle, "GetHeroStr", "SetHeroStr", MemRead<float>(ability + g_build->hero.strengthGrowth)};
    }
    Attribute agility() const {
      return {handle, "GetHeroAgi", "SetHeroAgi", MemRead<float>(ability + g_build->hero.agilityGrowth)};
    }
    Attribute intelligence() const {
      return {handle, "GetHeroInt", "SetHeroInt", MemRead<float>(ability + g_build->hero.intelligenceGrowth)};
    }

    int level() const { return CallFn<int>("GetHeroLevel", handle); }
    int experience() const { return CallFn<int>("GetHeroXP", handle); }
    int skillPoints() const { return CallFn<int>("GetHeroSkillPoints", handle); }

    void setLevel(int target, bool effects) const {
      const int old = level();
      if (target < old) CallFn<bool>("UnitStripHeroLevel", handle, old - target);
      else if (target > old) CallFn<void>("SetHeroLevel", handle, target, effects);
    }
    void setExperience(int xp, bool effects) const {
      CallFn<void>("SetHeroXP", handle, xp, effects);
    }
    void addExperience(int xp, bool effects) const {
      CallFn<void>("AddHeroXP", handle, xp, effects);
    }
    bool addSkillPoints(int delta) const {
      return CallFn<bool>("UnitModifySkillPoints", handle, delta);
    }
  };
}
