#pragma once
#include "engine/classic/objects/objects.h"
#include "engine/classic/upgrade.h"
#include "lua/jass.h"
#include "objects/rawcode.h"

namespace upgrades {
  constexpr char meta[] = "shw3.player-upgrade";

  // A player and a rawcode identify a history, even before its first level.
  // The game can replace its internal research object. Never retain it.
  struct Research {
    size_t player;
    int id;
    int level() const { return CallFn<int>("GetPlayerTechCount", player, id, true); }
  };

  inline Research Check(lua_State* L) {
    jass::RequireWorld(L);
    auto id = *static_cast<int*>(luaL_checkudata(L, 1, meta));
    lua_getiuservalue(L, 1, 1);
    return {jass::CheckHandle(L, -1).value, id};
  }

  template<bool add>
  int Level(lua_State* L) {
    auto request = luaL_checkinteger(L, 2);
    if (request < 0 || request > INT_MAX) return luaL_argerror(L, 2, "expected nonnegative integer");
    auto t = Check(L);
    const int current = t.level();
    if (add && request > INT_MAX - current) return luaL_error(L, "level overflow");
    const int target = int(request) + (add ? current : 0);
    if (target != current) {
      CallFn<void>(add ? "AddPlayerTechResearched" : "SetPlayerTechResearched", t.player, t.id, int(request));
    }
    lua_pushboolean(L, t.level() == target);
    return 1;
  }

  inline int Read(lua_State* L) {
    const std::string_view key = luaL_checkstring(L, 2);
    auto t = Check(L);
    if (key == "player") return 1;
    if (key == "kind") lua_pushliteral(L, "upgrade");
    else if (key == "type_id") lua_pushlstring(L, objects::rawcode::fromEngine(t.id).data(), objects::rawcode::width);
    else if (key == "level") lua_pushinteger(L, t.level());
    else if (key == "pending_count") lua_pushinteger(L, classic::PendingResearch(t.player, t.id));
    else if (key == "max_allowed") lua_pushinteger(L, CallFn<int>("GetPlayerTechMaxAllowed", t.player, t.id));
    else if (key == "set_level") lua_pushcfunction(L, Level<false>);
    else if (key == "add_level") lua_pushcfunction(L, Level<true>);
    else return luaL_error(L, "unknown player upgrade member");
    return 1;
  }

  inline int Write(lua_State* L) {
    if (std::string_view(luaL_checkstring(L, 2)) != "max_allowed")
      return luaL_error(L, "only max_allowed is writable");
    auto value = luaL_checkinteger(L, 3);
    if (value < -1 || value > INT_MAX) return luaL_argerror(L, 3, "expected -1 or nonnegative maximum");
    auto t = Check(L);
    CallFn<void>("SetPlayerTechMaxAllowed", t.player, t.id, int(value));
    return 0;
  }

  inline int Lookup(lua_State* L) {
    jass::RequireWorld(L);
    size_t size;
    auto text = luaL_checklstring(L, 2, &size);
    if (size != objects::rawcode::width) return luaL_argerror(L, 2, "expected four-byte rawcode");
    lua_getiuservalue(L, 1, 1);
    jass::CheckHandle(L, -1);
    lua_getiuservalue(L, 1, 2);
    lua_pushvalue(L, 2);
    if (lua_rawget(L, -2) != LUA_TNIL) return 1;
    if (!classic::publishedUpgrade({text, size})) return 1;
    lua_pop(L, 1);
    auto id = static_cast<int*>(lua_newuserdatauv(L, sizeof(int), 1));
    *id = objects::rawcode::toEngine({text, size});
    lua_pushvalue(L, 3);
    lua_setiuservalue(L, -2, 1);
    if (luaL_newmetatable(L, meta)) {
      lua_pushcfunction(L, Read); lua_setfield(L, -2, "__index");
      lua_pushcfunction(L, Write); lua_setfield(L, -2, "__newindex");
    }
    lua_setmetatable(L, -2);
    lua_pushvalue(L, 2);
    lua_pushvalue(L, -2);
    lua_rawset(L, -4);
    return 1;
  }

  inline int Collection(lua_State* L) {
    jass::RequireWorld(L);
    jass::CheckHandle(L, 1);
    if (lua_getiuservalue(L, 1, 1) != LUA_TNIL) return 1;
    lua_newuserdatauv(L, 0, 2);
    lua_pushvalue(L, 1);
    lua_setiuservalue(L, -2, 1);
    lua_newtable(L);
    lua_setiuservalue(L, -2, 2);
    if (luaL_newmetatable(L, "shw3.player-upgrades")) {
      lua_pushcfunction(L, Lookup); lua_setfield(L, -2, "__index");
    }
    lua_setmetatable(L, -2);
    lua_pushvalue(L, -1);
    lua_setiuservalue(L, 1, 1);
    return 1;
  }
}
