#pragma once
#include "lua/jass.h"
#include "engine/classic/weapon.h"

namespace units {
  inline HUnit Check(lua_State* L) {
    auto* h = static_cast<jass::Handle*>(luaL_checkudata(L, 1, jass::handleMeta));
    if (h->type != "unit") luaL_argerror(L, 1, "unit expected");
    return reinterpret_cast<HUnit>(h->value);
  }

  inline int Type(HUnit u) { return CallFn<int>("GetUnitTypeId", u); }

  inline float Number(lua_State* L, int i, double lo, double hi) {
    const auto n = luaL_checknumber(L, i);
    if (lua_type(L, i) != LUA_TNUMBER || !(n >= lo && n <= hi))
      luaL_argerror(L, i, "number outside supported range");
    return static_cast<float>(n);
  }

  inline int Damage(lua_State* L, int i) {
    const auto n = luaL_checkinteger(L, i);
    if (lua_type(L, i) != LUA_TNUMBER || n < 0 || n > 1000000)
      luaL_argerror(L, i, "expected base damage in [0, 1000000]");
    return static_cast<int>(n);
  }

  // Retain only the JASS handle. A component address is never kept across calls.
  struct Attack { HUnit unit; unsigned slot; };
  constexpr char attackMeta[] = "shw3.attack";

  inline int Read(lua_State* L) {
    const auto u = Check(L);
    const std::string_view field = luaL_checkstring(L, 2);
    const int id = Type(u);
    if (field == "resolved") lua_pushboolean(L, id != 0);
    else if (!id) return luaL_error(L, "unit unavailable");
    else if (field == "type_id") lua_pushinteger(L, id);
    else if (field == "life") lua_pushnumber(L, CallFn<float>("GetWidgetLife", u));
    else if (field == "max_life") lua_pushnumber(L, CallFn<float>("GetUnitState", u, 1));
    else if (field == "move_speed") lua_pushnumber(L, CallFn<float>("GetUnitMoveSpeed", u));
    else if (field == "default_move_speed") lua_pushnumber(L, CallFn<float>("GetUnitDefaultMoveSpeed", u));
    else if (field == "attacks") {
      lua_createtable(L, 2, 0);
      for (unsigned i = 0; i < 2; ++i) {
        new (lua_newuserdatauv(L, sizeof(Attack), 0)) Attack{u, i};
        luaL_setmetatable(L, attackMeta);
        lua_rawseti(L, -2, i + 1);
      }
    } else return luaL_error(L, "unknown unit field '%s'", field.data());
    return 1;
  }

  inline int Write(lua_State* L) {
    const auto u = Check(L);
    if (!Type(u)) return luaL_error(L, "unit unavailable");
    const std::string_view field = luaL_checkstring(L, 2);
    if (field == "life") CallFn<void>("SetWidgetLife", u, Number(L, 3, 0, FLT_MAX));
    else if (field == "move_speed") CallFn<void>("SetUnitMoveSpeed", u, Number(L, 3, 0, 522));
    else return luaL_error(L, "unknown or read-only unit field '%s'", field.data());
    return 0;
  }

  template<class T>
  inline int Push(lua_State* L, const Attack& a, const weapon::Field<T>& field) {
    const auto value = field.Read(a.unit, a.slot);
    if (!value) return luaL_error(L, "attack unavailable");
    if constexpr (std::is_integral_v<T>) lua_pushinteger(L, *value);
    else lua_pushnumber(L, *value);
    return 1;
  }

  inline int ReadAttack(lua_State* L) {
    const auto& a = *static_cast<Attack*>(luaL_checkudata(L, 1, attackMeta));
    const std::string_view field = luaL_checkstring(L, 2);
    if (field == "base_damage") return Push(L, a, weapon::damage);
    if (field == "dice") return Push(L, a, weapon::dice);
    if (field == "sides") return Push(L, a, weapon::sides);
    if (field == "cooldown") return Push(L, a, weapon::cooldown);
    return luaL_error(L, "unknown attack field '%s'", field.data());
  }

  inline int WriteAttack(lua_State* L) {
    const auto& a = *static_cast<Attack*>(luaL_checkudata(L, 1, attackMeta));
    const std::string_view field = luaL_checkstring(L, 2);
    bool ok;
    if (field == "base_damage") ok = weapon::damage.Write(a.unit, a.slot, Damage(L, 3));
    else if (field == "cooldown") ok = weapon::cooldown.Write(a.unit, a.slot, Number(L, 3, 0.1, 3600));
    else return luaL_error(L, "unknown or read-only attack field '%s'", field.data());
    if (!ok) return luaL_error(L, "attack unavailable");
    return 0;
  }

  // Return the only selected unit. Enumeration order does not imply UI focus.
  inline int Selected(lua_State* L) {
    const auto group = CallFn<HGroup>("CreateGroup");
    if (!group) return luaL_error(L, "cannot create selection group");
    CallFn<void>("GroupEnumUnitsSelected", group, CallFn<HPlayer>("GetLocalPlayer"), nullptr);
    auto u = CallFn<HUnit>("FirstOfGroup", group);
    if (u) {
      CallFn<void>("GroupRemoveUnit", group, u);
      if (CallFn<HUnit>("FirstOfGroup", group)) u = nullptr;
    }
    CallFn<void>("DestroyGroup", group);
    if (u) jass::PushHandle(L, reinterpret_cast<size_t>(u), "unit");
    else lua_pushnil(L);
    return 1;
  }
}
