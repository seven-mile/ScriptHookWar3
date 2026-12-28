#pragma once
#include "engine/classic/unit.h"
#include "lua/jass.h"

namespace units {
  inline const jass::Handle& Receiver(lua_State* L) {
    jass::RequireWorld(L);
    const auto& h = jass::HandleAt(L, 1);
    if (!jass::Accepts("unit", h.type)) luaL_argerror(L, 1, "unit expected");
    return h;
  }

  inline int Dead(lua_State* L) {
    const auto& h = Receiver(L);
    if (!jass::Valid(h)) return luaL_error(L, "stale unit");
    lua_pushboolean(L, classic::UnitDead(h.value));
    return 1;
  }

  inline int TypeId(lua_State* L) {
    const auto& h = Receiver(L);
    if (!jass::Valid(h)) return luaL_error(L, "stale unit");
    const auto id = objects::rawcode::fromEngine(classic::UnitTypeId(h.value));
    lua_pushlstring(L, id.data(), objects::rawcode::width);
    return 1;
  }

  inline classic::TypeChange Options(lua_State* L) {
    classic::TypeChange result;
    if (lua_isnoneornil(L, 3)) return result;
    luaL_checktype(L, 3, LUA_TTABLE);
    lua_pushnil(L);
    while (lua_next(L, 3)) {
      if (lua_type(L, -2) != LUA_TSTRING || lua_type(L, -1) != LUA_TSTRING)
        luaL_argerror(L, 3, "expected string keys and values");
      const std::string_view key(lua_tostring(L, -2), lua_rawlen(L, -2));
      const std::string_view value(lua_tostring(L, -1), lua_rawlen(L, -1));
      if (key == "abilities") {
        if (value != "update" && value != "keep") luaL_argerror(L, 3, "expected update or keep");
        result.updateAbilities = value == "update";
      } else if (key == "life" || key == "mana") {
        using Policy = classic::ResourcePolicy;
        auto& p = key == "life" ? result.life : result.mana;
        if (value == "ratio") p = Policy::Ratio;
        else if (value == "absolute") p = Policy::Absolute;
        else if (value == "deficit") p = Policy::Deficit;
        else if (value == "keep") p = Policy::Keep;
        else luaL_argerror(L, 3, "expected ratio, absolute, deficit or keep");
      } else luaL_argerror(L, 3, "unknown change_type option");
      lua_pop(L, 1);
    }
    return result;
  }

  inline int ChangeType(lua_State* L) {
    const auto& h = Receiver(L);
    if (lua_gettop(L) > 3) return luaL_error(L, "expected rawcode and optional policies");
    luaL_checktype(L, 2, LUA_TSTRING);
    if (lua_rawlen(L, 2) != objects::rawcode::width) return luaL_argerror(L, 2, "expected four-byte rawcode");
    const std::string_view id(lua_tostring(L, 2), objects::rawcode::width);
    const auto options = Options(L);
    auto fail = [L](const char* why) {
      lua_pushboolean(L, false);
      lua_pushstring(L, why);
      return 2;
    };
    if (!h.identity || !jass::Valid(h)) return fail("invalid_unit");
    using Result = classic::ChangeResult;
    switch (classic::ChangeUnitType(h.value, *h.identity, id, options)) {
      case Result::InvalidUnit: return fail("invalid_unit");
      case Result::UnknownType: return fail("unknown_type");
      case Result::Unsupported: return fail("unsupported");
      case Result::NotApplied: return fail("not_applied");
      case Result::Applied: break;
    }
    lua_pushboolean(L, true);
    return 1;
  }
}
