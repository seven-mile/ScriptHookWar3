#pragma once
#include "lua/api.h"

namespace lua_eval {
  inline int evaluate(lua_State* l) {
    size_t size;
    auto src = luaL_checklstring(l, 1, &size);
    luaL_checktype(l, 2, LUA_TTABLE);
    lua_settop(l, 2);
    luaL_argcheck(l, size <= 4096, 1, "command too long");
    auto status = luaL_loadbufferx(l, src, size, "=evaluate", "t");
    if (status == LUA_OK) {
      lua_pushvalue(l, 2);
      lua_setupvalue(l, 3, 1);
      auto outer = lua_gethook(l);
      auto mask = lua_gethookmask(l), count = lua_gethookcount(l);
      lua_sethook(l, [](lua_State* state, lua_Debug*) {
        luaL_error(state, "evaluation instruction limit");
      }, LUA_MASKCOUNT, 100000);
      status = lua_pcall(l, 0, LUA_MULTRET, 0);
      lua_sethook(l, outer, mask, count);
    }
    if (lua_gettop(l) > 2 + 16) lua_settop(l, 2 + 16);
    lua_pushstring(l, status == LUA_OK ? "ok" : status == LUA_ERRSYNTAX ? "syntax" : "error");
    lua_insert(l, 3);
    return lua_gettop(l) - 2;
  }
}
