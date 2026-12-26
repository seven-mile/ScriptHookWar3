#pragma once
#include "engine/classic/ability.h"
#include "lua/jass.h"

namespace abilities {
  inline int Push(lua_State* L, size_t object, std::string_view type = "ability") {
    const auto value = classic::AgentToHandle(object);
    if (!value || classic::BorrowAgent(value) != object)
      return luaL_error(L, "cannot resolve ability or owner handle");
    jass::PushHandle(L, value, type);
    return 1;
  }

  inline const jass::Handle& Receiver(lua_State* L) {
    jass::RequireWorld(L);
    const auto& h = jass::HandleAt(L, 1);
    if (!jass::Accepts("ability", h.type)) luaL_argerror(L, 1, "ability expected");
    return h;
  }

  inline size_t Check(lua_State* L, std::string_view type) {
    jass::RequireWorld(L);
    const auto& h = jass::CheckHandle(L, 1);
    if (!jass::Accepts(type, h.type)) luaL_argerror(L, 1, "invalid ability query receiver");
    return classic::BorrowAgent(h.value);
  }

  enum class Query { First, All, Class };

  template<Query query> int List(lua_State* L) {
    const auto unit = Check(L, "unit");
    if (lua_gettop(L) > 2) return luaL_error(L, "expected at most one rawcode");
    const bool filter = query != Query::All || !lua_isnoneornil(L, 2);
    uint32_t id{};
    if (filter) {
      luaL_checktype(L, 2, LUA_TSTRING);
      if (lua_rawlen(L, 2) != 4) return luaL_argerror(L, 2, "expected four-byte rawcode");
      std::memcpy(&id, lua_tostring(L, 2), sizeof id);
      id = _byteswap_ulong(id);
    }
    int n = 0;
    if constexpr (query != Query::First) lua_newtable(L);
    const bool ok = classic::VisitAbilities(unit, [&](size_t a) {
      if (filter && (query == Query::Class ? classic::AgentClassId(a) : classic::AbilityId(a)) != id)
        return true;
      Push(L, a);
      ++n;
      if constexpr (query == Query::First) return false;
      lua_rawseti(L, -2, n);
      return true;
    });
    if (!ok) return luaL_error(L, "invalid native ability chain");
    if (query == Query::First && !n) lua_pushnil(L);
    return 1;
  }

  inline int Attached(lua_State* L) {
    const auto& h = Receiver(L);
    lua_pushboolean(L, jass::Valid(h) && classic::AttachedUnit(classic::BorrowAgent(h.value)));
    return 1;
  }

  enum class Field { Disabled, Hidden, DisableCount, HideCount };

  template<Field field> int Read(lua_State* L) {
    const auto counts = classic::ReadCounts(Check(L, "ability"));
    if constexpr (field == Field::Disabled) lua_pushboolean(L, counts.disabled > 0);
    else if constexpr (field == Field::Hidden) lua_pushboolean(L, counts.hidden > 0);
    else if constexpr (field == Field::DisableCount) lua_pushinteger(L, counts.disabled);
    else lua_pushinteger(L, counts.hidden);
    return 1;
  }

  template<bool disable> int Change(lua_State* L) {
    const auto& h = Receiver(L);
    if (lua_gettop(L) > 2) return luaL_error(L, "expected at most one hide flag");
    if (!lua_isnoneornil(L, 2)) luaL_checktype(L, 2, LUA_TBOOLEAN);
    using Mode = classic::AbilityChange;
    const auto mode = lua_toboolean(L, 2) ? Mode::DisableAndHide : Mode::Disable;
    lua_pushboolean(L, jass::Valid(h) && classic::ChangeAbility(h.value, mode, disable));
    return 1;
  }

  template<bool hide> int Visibility(lua_State* L) {
    const auto& h = Receiver(L);
    if (lua_gettop(L) != 1) return luaL_error(L, "hide and show take no arguments");
    lua_pushboolean(L, jass::Valid(h) && classic::ChangeAbility(h.value, classic::AbilityChange::Hide, hide));
    return 1;
  }

  inline int Unit(lua_State* L) {
    const auto u = classic::AttachedUnit(Check(L, "ability"));
    if (u) return Push(L, u, "unit");
    lua_pushnil(L);
    return 1;
  }

  template<bool byClass> int Code(lua_State* L) {
    const auto a = Check(L, "ability");
    const auto code = _byteswap_ulong(byClass ? classic::AgentClassId(a) : classic::AbilityId(a));
    lua_pushlstring(L, reinterpret_cast<const char*>(&code), sizeof code);
    return 1;
  }
}
