#pragma once
#include "engine/classic/inventory.h"
#include "lua/jass.h"
#include "lua/object_data.h"

namespace equipment {
  constexpr char meta[] = "shw3.grant";

  struct Grant {
    uint64_t token;
    uint32_t id;
  };

  // Key zero on the Item holds weak declaration views. A removed token
  // must not keep its userdata alive for the rest of the item's life.
  inline void PushGrant(lua_State* L, int owner, unsigned index, uint32_t id) {
    owner = lua_absindex(L, owner);
    if (lua_getiuservalue(L, owner, 1) == LUA_TNIL) {
      lua_pop(L, 1);
      lua_newtable(L);
      lua_pushvalue(L, -1);
      lua_setiuservalue(L, owner, 1);
    }
    if (lua_rawgeti(L, -1, 0) == LUA_TNIL) {
      lua_pop(L, 1);
      lua_newtable(L);
      lua_newtable(L);
      lua_pushliteral(L, "v");
      lua_setfield(L, -2, "__mode");
      lua_setmetatable(L, -2);
      lua_pushvalue(L, -1);
      lua_rawseti(L, -3, 0);
    }
    lua_remove(L, -2);
    const auto& h = jass::HandleAt(L, owner);
    const auto token = classic::grantToken(*h.identity, index);
    const auto key = static_cast<lua_Integer>(token);
    lua_rawgeti(L, -1, key);
    auto* old = static_cast<Grant*>(lua_touserdata(L, -1));
    if (!old || old->id != id) {
      if (old) old->id = 0;
      lua_pop(L, 1);
      new (lua_newuserdatauv(L, sizeof(Grant), 1)) Grant{token, id};
      luaL_setmetatable(L, meta);
      lua_pushvalue(L, owner);
      lua_setiuservalue(L, -2, 1);
      lua_pushvalue(L, -1);
      lua_rawseti(L, -3, key);
    }
    lua_remove(L, -2);
  }

  inline int Grants(lua_State* L) {
    jass::RequireWorld(L);
    auto list = classic::Grants::read(jass::CheckHandle(L, 1).value);
    lua_createtable(L, list.count, 0);
    for (unsigned i = 0; i < list.count; ++i) {
      PushGrant(L, 1, i, list.ids[i]);
      lua_rawseti(L, -2, i + 1);
    }
    return 1;
  }

  // Keep the Item on the Lua stack. A stale declaration must never
  // silently become the grant of a different skill at the same position.
  inline std::optional<unsigned> Current(lua_State* L, const Grant& g) {
    lua_getiuservalue(L, 1, 1);
    const auto& h = jass::HandleAt(L, -1);
    if (!g.id || !jass::Valid(h)) return {};
    auto index = classic::grantIndex(*h.identity, g.token);
    const auto list = classic::Grants::read(h.value);
    if (index && *index < list.count && list.ids[*index] == g.id) return index;
    return {};
  }

  inline int Valid(lua_State* L) {
    jass::RequireWorld(L);
    auto& g = *static_cast<Grant*>(luaL_checkudata(L, 1, meta));
    lua_pushboolean(L, Current(L, g).has_value());
    return 1;
  }

  template<bool regrant> int Change(lua_State* L) {
    jass::RequireWorld(L);
    auto& g = *static_cast<Grant*>(luaL_checkudata(L, 1, meta));
    auto index = Current(L, g);
    if (!index) return luaL_error(L, "stale item grant");
    auto item = classic::BorrowAgent(jass::HandleAt(L, -1).value);
    lua_pushboolean(L, classic::changeGrant(item, *index, regrant));
    return 1;
  }

  inline int ReadGrant(lua_State* L) {
    jass::RequireWorld(L);
    auto& g = *static_cast<Grant*>(luaL_checkudata(L, 1, meta));
    const std::string_view key = luaL_checkstring(L, 2);
    if (key == "is_valid") {
      lua_pushcfunction(L, Valid);
      return 1;
    }
    const auto index = Current(L, g);
    if (!index) return luaL_error(L, "stale item grant");
    if (key == "item") return 1;
    if (key == "remove") { lua_pushcfunction(L, Change<false>); return 1; }
    if (key == "regrant") { lua_pushcfunction(L, Change<true>); return 1; }
    if (key == "index") lua_pushinteger(L, *index + 1);
    else if (key == "type_id") lua_pushlstring(L, objects::rawcode::fromEngine(g.id).data(), objects::rawcode::width);
    else if (key == "definition") return objects::grantDefinition(L, *index, g.id);
    else if (key == "ability") {
      auto a = classic::Grants::attached(classic::BorrowAgent(jass::HandleAt(L, -1).value), *index, g.id);
      if (a) return jass::PushAgent(L, a, "ability");
      lua_pushnil(L);
    } else return luaL_error(L, "unknown grant member");
    return 1;
  }

  template<bool grant> int Source(lua_State* L) {
    auto a = jass::CheckAgent(L, "ability");
    auto src = classic::sourceOf(a);
    if (!src.item) {
      lua_pushnil(L);
      return 1;
    }
    auto id = classic::AbilityId(a);
    jass::PushHandle(L, src.item, "item");
    if (grant) PushGrant(L, -1, src.index, id);
    return 1;
  }

  template<bool slot> int Carrier(lua_State* L) {
    auto c = classic::carrier(jass::CheckAgent(L, "item"));
    if (!c.unit) lua_pushnil(L);
    else if (slot) lua_pushinteger(L, c.slot);
    else jass::PushHandle(L, c.unit, "unit");
    return 1;
  }

  inline int Charges(lua_State* L) {
    jass::RequireWorld(L);
    lua_pushinteger(L, CallFn<int>("GetItemCharges", jass::CheckHandle(L, 1).value));
    return 1;
  }
}
