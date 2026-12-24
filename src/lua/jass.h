#pragma once
#include "engine/classic/jass/call.h"
#include "engine/classic/jass/vm.h"
#include "engine/classic/selection.h"
#include <lua.hpp>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <string_view>

namespace jass {
  constexpr char handleMeta[] = "shw3.handle";
  constexpr char codeMeta[] = "shw3.code";
  constexpr int maxArgs = 64;

  struct Handle {
    size_t value;
    uint64_t tag;
    std::string_view type;
  };

  inline constexpr char handles[] = "shw3.handles";

  // One weak value table per declared JASS type in this Lua VM. A strong
  // Lua table key keeps its userdata alive, without retaining a game object.
  inline void PushHandle(lua_State* L, size_t value, std::string_view type) {
    const bool widget = type == "unit" || type == "item" || type == "destructable" || type == "widget";
    const auto tag = widget ? classic::WidgetTag(value) : 0;
    if (widget && !tag) {
      lua_pushnil(L);
      return;
    }
    lua_getfield(L, LUA_REGISTRYINDEX, handles);
    lua_pushlstring(L, type.data(), type.size());
    if (lua_rawget(L, -2) == LUA_TNIL) {
      lua_pop(L, 1);
      lua_newtable(L);
      lua_newtable(L);
      lua_pushliteral(L, "v");
      lua_setfield(L, -2, "__mode");
      lua_setmetatable(L, -2);
      lua_pushlstring(L, type.data(), type.size());
      lua_pushvalue(L, -2);
      lua_rawset(L, -4);
    }
    lua_remove(L, -2);
    lua_rawgeti(L, -1, value);
    auto* old = static_cast<Handle*>(lua_touserdata(L, -1));
    if (!old || old->tag != tag) {
      lua_pop(L, 1);
      auto* h = static_cast<Handle*>(lua_newuserdatauv(L, sizeof(Handle) + type.size(), 0));
      char* name = reinterpret_cast<char*>(h + 1);
      std::memcpy(name, type.data(), type.size());
      new (h) Handle{value, tag, {name, type.size()}};
      luaL_setmetatable(L, handleMeta);
      lua_pushvalue(L, -1);
      lua_rawseti(L, -3, value);
    }
    lua_remove(L, -2);
  }

  inline Handle& CheckHandle(lua_State* L, int i) {
    auto* h = static_cast<Handle*>(luaL_checkudata(L, i, handleMeta));
    if (h->tag && classic::WidgetTag(h->value) != h->tag)
      luaL_argerror(L, i, "stale widget handle");
    return *h;
  }

  inline int Index(lua_State* L) {
    auto* h = static_cast<Handle*>(luaL_checkudata(L, 1, handleMeta));
    if (lua_type(L, 2) == LUA_TSTRING && std::string_view(lua_tostring(L, 2)) == "kind") {
      lua_pushlstring(L, h->type.data(), h->type.size());
    } else if (h->type == "player") {
      luaL_getmetatable(L, "shw3.player");
      lua_pushvalue(L, 2);
      lua_rawget(L, -2);
    } else {
      lua_pushnil(L);
    }
    return 1;
  }

  inline bool Accepts(std::string_view want, std::string_view got) {
    if (want == got || want == "handle") return true;
    if (want == "gamestate") return got == "igamestate" || got == "fgamestate";
    if (want == "widget") return got == "unit" || got == "item" || got == "destructable";
    if (want == "boolexpr") return got == "filterfunc" || got == "conditionfunc";
    return false;
  }

  // Some handle subtypes encode an enumeration directly (red is zero).
  // Preserve the type even for enum values returned by ordinary getters.
  inline bool IsEnum(std::string_view tag) {
    constexpr std::string_view types[] = {
      "race", "alliancetype", "racepreference", "igamestate", "fgamestate", "playerstate",
      "playerscore", "startlocprio", "playergameresult", "unitstate", "aidifficulty", "gameevent",
      "playerevent", "playerunitevent", "unitevent", "widgetevent", "dialogevent", "limitop",
      "unittype", "gamespeed", "placement", "gamedifficulty", "gametype", "mapflag", "mapvisibility",
      "mapsetting", "mapdensity", "mapcontrol", "playercolor", "playerslotstate", "volumegroup",
      "camerafield", "blendmode", "raritycontrol", "texmapflags", "fogstate", "effecttype",
      "version", "itemtype", "attacktype", "damagetype", "weapontype", "soundtype", "pathingtype"
    };
    for (auto type : types)
      if (type == tag) return true;
    return false;
  }

  inline NativeView Lookup(lua_State* L) {
    if (lua_type(L, 1) != LUA_TSTRING) luaL_argerror(L, 1, "native name expected");
    size_t len;
    const auto* name = lua_tolstring(L, 1, &len);
    if (!len || len > 255 || std::memchr(name, 0, len)) luaL_argerror(L, 1, "invalid native name");
    const auto f = GetNativeFuncNode(name);
    return f && !strcmp(name, f.fnName) ? f : NativeView{};
  }

  inline int Signature(lua_State* L) {
    if (auto f = Lookup(L)) lua_pushstring(L, f.protoStr);
    else lua_pushnil(L);
    return 1;
  }

  struct Type {
    char kind;
    std::string_view tag;
  };

  inline Type Parse(lua_State* L, const char*& p) {
    char kind = *p;
    if (!kind || !std::strchr("IBRSHCV", kind)) luaL_error(L, "unsupported native signature");
    ++p;
    if (kind != 'H') return {kind, {}};
    const char* start = p;
    const auto* end = std::strchr(p, ';');
    if (!end || end == start) luaL_error(L, "bad handle signature");
    p = end + 1;
    return {kind, {start, static_cast<size_t>(end - start)}};
  }

  // Keep the call frame trivially destructible. luaL_error can longjmp.
  inline size_t Pack(lua_State* L, int i, Type t, NativeArg& arg) {
    const auto kind = lua_type(L, i);
    switch (t.kind) {
    case 'I': {
      int ok;
      const auto n = lua_tointegerx(L, i, &ok);
      if (kind == LUA_TNUMBER && ok && n >= INT32_MIN && n <= INT32_MAX) return static_cast<size_t>(n);
      return luaL_argerror(L, i, "int32 expected");
    }
    case 'B':
      if (kind != LUA_TBOOLEAN) return luaL_argerror(L, i, "boolean expected");
      return lua_toboolean(L, i);
    case 'R': {
      const auto n = lua_tonumber(L, i);
      if (kind != LUA_TNUMBER || !(std::abs(n) <= FLT_MAX)) return luaL_argerror(L, i, "finite float expected");
      return arg.Real(static_cast<float>(n));
    }
    case 'S': {
      if (kind != LUA_TSTRING) return luaL_argerror(L, i, "string expected");
      size_t len;
      const char* s = lua_tolstring(L, i, &len);
      if (std::memchr(s, 0, len)) return luaL_argerror(L, i, "embedded NUL");
      return arg.string.Bind(s);
    }
    case 'H': {
      if (kind == LUA_TNIL) return 0;
      const auto& h = CheckHandle(L, i);
      if (!Accepts(t.tag, h.type)) return luaL_argerror(L, i, "incompatible handle type");
      return h.value;
    }
    case 'C':
      if (kind == LUA_TNIL) return 0;
      return *static_cast<size_t*>(luaL_checkudata(L, i, codeMeta));
    default:
      return luaL_error(L, "invalid native argument type");
    }
  }

  inline int Call(lua_State* L) {
    const auto f = Lookup(L);
    if (!f) return luaL_error(L, "unknown JASS native '%s'", lua_tostring(L, 1));
    if (std::string_view(f.protoStr).starts_with("(U")) {
      if (strcmp(f.fnName, "SaveGame") || strcmp(f.protoStr, "(US)V") || f.argCount != 2)
        return luaL_error(L, "%s requires a resumable JASS thread", f.fnName);
      if (lua_gettop(L) != 2) return luaL_error(L, "SaveGame expects one path");
      const auto instance = RunningScriptInstance();
      if (!instance) return luaL_error(L, "SaveGame requires an executing JASS action");
      NativeArg path;
      const size_t args[] = {instance, Pack(L, 2, {'S', {}}, path), reinterpret_cast<size_t>(f.fnName)};
      InvokeNative(f.address(), args, std::size(args));
      return 0;
    }
    if (f.argCount > maxArgs || lua_gettop(L) != 1 + static_cast<int>(f.argCount))
      return luaL_error(L, "%s expects %d arguments", f.fnName, static_cast<int>(f.argCount));
    if (!strcmp(f.fnName, "Condition") || !strcmp(f.fnName, "Filter"))
      return luaL_error(L, "%s needs a boolean callback", f.fnName);
    const char* p = f.protoStr;
    if (*p++ != '(') return luaL_error(L, "invalid native signature");
    NativeArg args[maxArgs];
    size_t words[maxArgs + 1];
    for (unsigned i = 0; i < f.argCount; ++i)
      words[i] = Pack(L, i + 2, Parse(L, p), args[i]);
    if (*p++ != ')') return luaL_error(L, "invalid native arity");
    const auto result = Parse(L, p);
    // LoadInteger and other scalar getters can include a trailing ';'.
    if (result.kind != 'H' && *p == ';') ++p;
    if (*p || result.kind == 'C') return luaL_error(L, "unsupported return signature");
    words[f.argCount] = reinterpret_cast<size_t>(f.fnName);
    if (result.kind == 'S') {
      lua_pushstring(L, StringResult{}.Call(f.address(), words, f.argCount + 1));
      return 1;
    }
    const auto value = InvokeNative(f.address(), words, f.argCount + 1);
    switch (result.kind) {
    case 'V': return 0;
    case 'I': lua_pushinteger(L, std::bit_cast<int32_t>(value)); break;
    case 'B': lua_pushboolean(L, NativeBool(value)); break;
    case 'R': lua_pushnumber(L, std::bit_cast<float>(value)); break;
    case 'H': {
      if (!value && !IsEnum(result.tag)) {
        lua_pushnil(L);
        break;
      }
      PushHandle(L, value, result.tag);
      break;
    }
    }
    return 1;
  }
}
