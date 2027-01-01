#pragma once
#include "engine/classic/jass/call.h"
#include "engine/classic/jass/vm.h"
#include "engine/classic/jass/agent.h"
#include "lua/api.h"
#include <cfloat>
#include <cmath>
#include <cstring>
#include <string_view>

namespace jass {
  // Recheck the Session when invoking a captured instance method.
  void RequireWorld(lua_State* L);

  constexpr char handleMeta[] = "shw3.handle";
  constexpr char codeMeta[] = "shw3.code";
  constexpr int maxArgs = 64;

  struct Handle {
    size_t value;
    std::optional<uint64_t> identity;
    std::string_view type;
  };

  inline constexpr char handles[] = "shw3.handles";

  // JASS assignability is separate from the native storage class. Only
  // types known to use the agent table may reach its integer indexer.
  inline std::string_view Parent(std::string_view type) {
    if (type == "unit" || type == "item" || type == "destructable") return "widget";
    if (type == "conditionfunc" || type == "filterfunc") return "boolexpr";
    if (type == "buff") return "ability";
    if (type == "gameevent" || type == "playerevent" || type == "playerunitevent" ||
        type == "unitevent" || type == "limitop" || type == "widgetevent" ||
        type == "dialogevent") return "eventid";
    if (type == "igamestate" || type == "fgamestate") return "gamestate";
    constexpr std::string_view agents[] = {
      "event", "player", "widget", "ability", "force", "group", "trigger",
      "triggercondition", "timer", "location", "region", "rect", "boolexpr",
      "sound", "effect", "fogmodifier", "dialog", "button", "quest", "questitem",
      "defeatcondition", "timerdialog", "leaderboard", "multiboard", "multiboarditem",
      "trackable", "gamecache", "hashtable"
    };
    for (auto kind : agents)
      if (kind == type) return "agent";
    return {};
  }

  inline bool Accepts(std::string_view want, std::string_view got) {
    if (want == "handle") return true;
    for (; !got.empty(); got = Parent(got))
      if (got == want) return true;
    return false;
  }

  // All agents share one weak-value cache per VM. Ordinary values such
  // as playercolor and attacktype keep independent numeric namespaces.
  inline void PushHandle(lua_State* L, size_t value, std::string_view type) {
    auto domain = type;
    lua_Integer key = value;
    std::optional<uint64_t> identity;
    if (Accepts("agent", type)) {
      auto agent = classic::ResolveAgent(value, type);
      if (!agent) {
        lua_pushnil(L);
        return;
      }
      domain = "agent";
      identity = agent->identity;
      key = std::bit_cast<lua_Integer>(*identity);
      type = agent->kind;
    }
    lua_getfield(L, LUA_REGISTRYINDEX, handles);
    lua_pushlstring(L, domain.data(), domain.size());
    if (lua_rawget(L, -2) == LUA_TNIL) {
      lua_pop(L, 1);
      lua_newtable(L);
      lua_newtable(L);
      lua_pushliteral(L, "v");
      lua_setfield(L, -2, "__mode");
      lua_setmetatable(L, -2);
      lua_pushlstring(L, domain.data(), domain.size());
      lua_pushvalue(L, -2);
      lua_rawset(L, -4);
    }
    lua_remove(L, -2);
    lua_rawgeti(L, -1, key);
    auto* old = static_cast<Handle*>(lua_touserdata(L, -1));
    if (!old) {
      lua_pop(L, 1);
      // Reserve a uservalue for the lazy component cache.
      const int views = type == "unit" || type == "item" || type == "player" ? 1 : 0;
      auto* h = static_cast<Handle*>(lua_newuserdatauv(L, sizeof(Handle) + type.size(), views));
      char* name = reinterpret_cast<char*>(h + 1);
      std::memcpy(name, type.data(), type.size());
      new (h) Handle{value, identity, {name, type.size()}};
      luaL_setmetatable(L, handleMeta);
      lua_pushvalue(L, -1);
      lua_rawseti(L, -3, key);
    } else if (identity) {
      old->value = value;
    }
    lua_remove(L, -2);
  }

  inline Handle& HandleAt(lua_State* L, int i) {
    return *static_cast<Handle*>(luaL_checkudata(L, i, handleMeta));
  }

  inline bool Valid(const Handle& h) {
    if (!h.identity) return true;
    const auto current = classic::ResolveAgent(h.value, h.type);
    return current && current->identity == *h.identity;
  }

  inline Handle& CheckHandle(lua_State* L, int i) {
    auto& h = HandleAt(L, i);
    if (!Valid(h)) luaL_argerror(L, i, "stale agent handle");
    return h;
  }

  inline int PushAgent(lua_State* L, size_t object, std::string_view type) {
    const auto value = classic::AgentToHandle(object);
    if (!value || classic::BorrowAgent(value) != object)
      return luaL_error(L, "cannot resolve agent handle");
    jass::PushHandle(L, value, type);
    return 1;
  }

  inline size_t CheckAgent(lua_State* L, std::string_view type) {
    jass::RequireWorld(L);
    const auto& h = jass::CheckHandle(L, 1);
    if (!jass::Accepts(type, h.type)) luaL_argerror(L, 1, "invalid agent receiver");
    return classic::BorrowAgent(h.value);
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
