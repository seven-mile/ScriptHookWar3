#pragma once
#include "packages/plan.h"
#include "lua/api.h"
namespace packages {
  inline void openStage(lua_State* L) {
    luaL_requiref(L, "_G", luaopen_base, 1);
    lua_pop(L, 1);
    for (auto name :
         {"dofile", "loadfile", "load", "pcall", "xpcall", "print", "collectgarbage"}) {
      lua_pushnil(L);
      lua_setglobal(L, name);
    }
    luaL_requiref(L, "table", luaopen_table, 1);
    lua_pop(L, 1);
    luaL_requiref(L, "string", luaopen_string, 1);
    lua_pop(L, 1);
    luaL_requiref(L, "math", luaopen_math, 1);
    for (auto name : {"random", "randomseed"}) {
      lua_pushnil(L);
      lua_setfield(L, -2, name);
    }
    lua_pop(L, 1);
    lua_sethook(
        L, [](lua_State* vm, lua_Debug*) { luaL_error(vm, "stage instruction limit"); },
        LUA_MASKCOUNT, 4000000);
  }

  // No package.searchers, native loading, paths or cross-VM references.
  inline int requireLocal(lua_State* L) {
    luaL_checktype(L, 1, LUA_TSTRING);
    lua_settop(L, 1);
    lua_pushvalue(L, 1);
    lua_rawget(L, lua_upvalueindex(2));
    if (lua_islightuserdata(L, -1))
      return luaL_error(L, "module cycle at %s", lua_tostring(L, 1));
    if (!lua_isnil(L, -1))
      return 1;
    lua_pop(L, 1);
    lua_pushvalue(L, 1);
    lua_rawget(L, lua_upvalueindex(1));
    if (lua_isnil(L, -1))
      return luaL_error(L, "unknown package module %s", lua_tostring(L, 1));
    size_t size;
    auto code = lua_tolstring(L, -1, &size);
    if (luaL_loadbufferx(L, code, size, lua_tostring(L, 1), "t"))
      return lua_error(L);
    lua_pushvalue(L, 1);
    lua_pushlightuserdata(L, nullptr);
    lua_rawset(L, lua_upvalueindex(2));
    lua_call(L, 0, 1);
    if (lua_isnil(L, -1)) {
      lua_pop(L, 1);
      lua_pushboolean(L, 1);
    }
    lua_pushvalue(L, 1);
    lua_pushvalue(L, -2);
    lua_rawset(L, lua_upvalueindex(2));
    return 1;
  }
  // Copy metadata and paths into each VM. No Lua closure borrows a Plan.
  inline void install(lua_State* L, const Plan& plan, const Package& self, const char* stage) {
    lua_newtable(L);
    for (auto& [key, value] : self.modules) {
      lua_pushlstring(L, value.data(), value.size());
      lua_setfield(L, -2, key.c_str());
    }
    lua_newtable(L);
    lua_pushcclosure(L, requireLocal, 2);
    lua_setglobal(L, "require");
    lua_newtable(L);
    lua_pushstring(L, self.id.c_str());
    lua_setfield(L, -2, "id");
    lua_pushstring(L, self.version.c_str());
    lua_setfield(L, -2, "version");
    lua_pushstring(L, stage);
    lua_setfield(L, -2, "stage");
    lua_setglobal(L, "mod");
    lua_newtable(L);
    lua_newtable(L);
    for (auto& p : plan) {
      lua_pushstring(L, p.version.c_str());
      lua_setfield(L, -3, p.id.c_str());
      if (p.id != self.id && !self.imports.contains(p.id))
        continue;
      lua_newtable(L);
      for (auto& [key, value] : p.assets) {
        lua_pushstring(L, value.path.c_str());
        lua_setfield(L, -2, key.c_str());
      }
      lua_setfield(L, -2, p.id.c_str());
    }
    lua_pushstring(L, self.id.c_str());
    lua_pushcclosure(
        L,
        [](lua_State* vm) -> int {
          const char* key = luaL_checkstring(vm, 1);
          const char* owner = luaL_optstring(vm, 2, lua_tostring(vm, lua_upvalueindex(2)));
          lua_getfield(vm, lua_upvalueindex(1), owner);
          if (!lua_istable(vm, -1))
            return luaL_error(vm, "undeclared asset dependency %s", owner);
          lua_getfield(vm, -1, key);
          if (!lua_isstring(vm, -1))
            return luaL_error(vm, "unknown asset %s/%s", owner, key);
          return 1;
        },
        2);
    lua_newtable(L);
    lua_insert(L, -2);
    lua_setfield(L, -2, "path");
    lua_setglobal(L, "assets");
    lua_setglobal(L, "mods");
  }
} // namespace packages
