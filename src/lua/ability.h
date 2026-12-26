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

  inline uint32_t Rawcode(lua_State* L) {
    luaL_checktype(L, 2, LUA_TSTRING);
    if (lua_rawlen(L, 2) != objects::rawcode::width) luaL_argerror(L, 2, "expected four-byte rawcode");
    return objects::rawcode::toEngine({lua_tostring(L, 2), objects::rawcode::width});
  }

  inline int Add(lua_State* L) {
    jass::RequireWorld(L);
    const auto& h = jass::HandleAt(L, 1);
    if (!jass::Accepts("unit", h.type)) return luaL_argerror(L, 1, "unit expected");
    if (lua_gettop(L) != 2) return luaL_error(L, "expected one rawcode");
    const auto id = Rawcode(L);
    if (jass::Valid(h)) {
      if (auto a = classic::AddAbility(h.value, id)) return Push(L, a);
    }
    lua_pushnil(L);
    return 1;
  }

  enum class Edit { Remove, AddPermanence, RemovePermanence };

  template<Edit op> int Modify(lua_State* L) {
    const auto& h = Receiver(L);
    if (lua_gettop(L) != 1) return luaL_error(L, "expected no arguments");
    const auto a = jass::Valid(h) ? classic::BorrowAgent(h.value) : 0;
    const bool ok = a && (op == Edit::Remove ? classic::RemoveAbility(a)
                                            : classic::ChangePermanence(a, op == Edit::AddPermanence));
    lua_pushboolean(L, ok);
    return 1;
  }

  inline int Permanence(lua_State* L) {
    lua_pushinteger(L, classic::Permanence(Check(L, "ability")));
    return 1;
  }

  enum class Query { First, All, Class };

  template<Query query> int List(lua_State* L) {
    const auto unit = Check(L, "unit");
    if (lua_gettop(L) > 2) return luaL_error(L, "expected at most one rawcode");
    const bool filter = query != Query::All || !lua_isnoneornil(L, 2);
    const auto id = filter ? Rawcode(L) : 0;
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
