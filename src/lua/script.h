#pragma once
#include "engine/classic/jass/symbols.h"
#include "lua/api.h"

namespace script {
  constexpr char meta[] = "shw3.script";
  enum class View { VM, Globals, Global, Array, Functions, Function };

  inline View Get(lua_State* l) {
    return *static_cast<View*>(luaL_checkudata(l, 1, meta));
  }

  inline int Push(lua_State* l, View view, std::string_view name = {}) {
    *static_cast<View*>(lua_newuserdatauv(l, sizeof(View), !name.empty())) = view;
    luaL_setmetatable(l, meta);
    if (!name.empty()) {
      lua_pushlstring(l, name.data(), name.size());
      lua_setiuservalue(l, -2, 1);
    }
    return 1;
  }

  inline const classic::ScriptSymbols& Directory(lua_State* l, View view) {
    const auto* symbols = view == View::Functions || view == View::Function
      ? classic::scriptFunctions() : classic::scriptGlobals();
    if (!symbols) luaL_error(l, "JASS symbols unavailable outside an active Session");
    return *symbols;
  }

  inline std::string_view Key(lua_State* l, int index) {
    luaL_checktype(l, index, LUA_TSTRING);
    size_t n;
    auto text = lua_tolstring(l, index, &n);
    return {text, n};
  }

  inline int Next(lua_State* l) {
    auto view = Get(l);
    if (view != View::Globals && view != View::Functions) return luaL_error(l, "expected JASS directory");
    std::optional<std::string_view> previous;
    if (!lua_isnoneornil(l, 2)) previous = Key(l, 2);
    auto name = Directory(l, view).next(previous);
    if (name.empty()) return 0;
    lua_pushlstring(l, name.data(), name.size());
    Push(l, view == View::Globals ? View::Global : View::Function, name);
    return 2;
  }

  inline int Pairs(lua_State* l) {
    auto view = Get(l);
    if (view != View::Globals && view != View::Functions) return luaL_error(l, "expected JASS directory");
    lua_pushcfunction(l, Next);
    lua_pushvalue(l, 1);
    lua_pushnil(l);
    return 3;
  }

  inline int Value(lua_State* l, const classic::ScriptValue& value) {
    if (auto i = std::get_if<int32_t>(&value)) lua_pushinteger(l, *i);
    else if (auto f = std::get_if<float>(&value)) lua_pushnumber(l, *f);
    else if (auto b = std::get_if<bool>(&value)) lua_pushboolean(l, *b);
    else if (auto s = std::get_if<const char*>(&value)) lua_pushstring(l, *s);
    else lua_pushnil(l);
    return 1;
  }

  inline int Index(lua_State* l) {
    auto view = Get(l);
    if (view == View::VM) {
      auto key = Key(l, 2);
      if (key != "globals" && key != "functions") return 0;
      auto directory = key == "globals" ? View::Globals : View::Functions;
      Directory(l, directory);
      return Push(l, directory);
    }
    auto& symbols = Directory(l, view);
    if (view == View::Globals || view == View::Functions) {
      auto name = Key(l, 2);
      if (!symbols.contains(name)) return 0;
      return Push(l, view == View::Globals ? View::Global : View::Function, name);
    }

    lua_getiuservalue(l, 1, 1);
    auto name = Key(l, -1);
    if (view == View::Array) {
      if (!lua_isinteger(l, 2)) return luaL_error(l, "JASS array index must be an integer");
      auto index = lua_tointeger(l, 2);
      if (index < 0 || index > UINT32_MAX) return 0;
      return Value(l, symbols.read(name, static_cast<uint32_t>(index)));
    }
    auto key = Key(l, 2);
    if (key == "name") return 1;
    if (view == View::Function) {
      auto signature = symbols.signature(name);
      if (!signature) return 0;
      if (key == "returns") lua_pushstring(l, signature->returns);
      else if (key == "parameters") {
        lua_createtable(l, signature->count, 0);
        for (int i = 0; i < signature->count; ++i) {
          lua_pushstring(l, signature->parameter(i));
          lua_rawseti(l, -2, i + 1);
        }
      } else return 0;
      return 1;
    }
    auto type = symbols.type(name);
    if (key == "type") lua_pushstring(l, type.name);
    else if (key == "is_array") lua_pushboolean(l, type.array);
    else if (key == "value") {
      if (type.array) return Push(l, View::Array, name);
      return Value(l, symbols.read(name, std::nullopt));
    } else return 0;
    return 1;
  }

  inline void PushVM(lua_State* l) {
    luaL_newmetatable(l, meta);
    lua_pushcfunction(l, Index); lua_setfield(l, -2, "__index");
    lua_pushcfunction(l, Pairs); lua_setfield(l, -2, "__pairs");
    lua_pop(l, 1);
    Push(l, View::VM);
  }
}
