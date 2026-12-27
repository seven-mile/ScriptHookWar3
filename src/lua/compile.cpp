#include "lua/compile.h"
#include "lua/package_api.h"
#include <algorithm>
#include <memory>
#include <stdexcept>
#include <windows.h>

namespace packages {
  namespace {
    using Error = std::runtime_error;
    constexpr size_t maxSourceBytes = 256 * 1024;
    constexpr size_t maxSources = 128;

    const char* kind(Declaration decl) {
      switch (decl) {
      case Declaration::Function: return "function";
      case Declaration::Native: return "native";
      case Declaration::Type: return "type";
      case Declaration::Global: return "global";
      case Declaration::Constant: return "constant";
      }
      return nullptr;
    }

    struct Context {
      const Plan& plan;
      const Package& self;
      const Declarations& symbols;
    };

    int readAsset(lua_State* L) {
      auto& ctx = *static_cast<Context*>(lua_touserdata(L, lua_upvalueindex(1)));
      auto key = luaL_checkstring(L, 1);
      auto owner = luaL_optstring(L, 2, ctx.self.id.c_str());
      for (auto& p : ctx.plan) {
        if (p.id != owner || (&p != &ctx.self && !ctx.self.imports.contains(p.id))) continue;
        auto it = p.assets.find(key);
        if (it == p.assets.end()) break;
        lua_pushlstring(L, it->second.bytes.data(), it->second.bytes.size());
        return 1;
      }
      return luaL_error(L, "unknown or undeclared asset %s/%s", owner, key);
    }

    std::string stringAt(lua_State* L, int i) {
      if (lua_type(L, i) != LUA_TSTRING) throw Error("expected string");
      size_t n;
      auto ptr = lua_tolstring(L, i, &n);
      if (!n || n > maxSourceBytes || memchr(ptr, 0, n) ||
          !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, ptr, int(n), nullptr, 0))
        throw Error("expected nonempty UTF-8 text up to 256 KiB");
      return {ptr, n};
    }

    std::vector<Asset> evaluate(Context& ctx, std::string& init, size_t& budget) {
      auto& p = ctx.self;
      std::unique_ptr<lua_State, decltype(&lua_close)> vm(luaL_newstate(), lua_close);
      auto L = vm.get();
      if (!L) throw Error("cannot create compile VM");
      openStage(L);
      install(L, ctx.plan, p, "compile.lua");
      lua_getglobal(L, "assets");
      lua_pushlightuserdata(L, &ctx);
      lua_pushcclosure(L, readAsset, 1);
      lua_setfield(L, -2, "read");
      lua_pop(L, 1);
      lua_newtable(L);
      lua_pushlightuserdata(L, &ctx);
      lua_pushcclosure(L, [](lua_State* l) -> int {
        auto& c = *static_cast<Context*>(lua_touserdata(l, lua_upvalueindex(1)));
        size_t n;
        auto name = luaL_checklstring(l, 1, &n);
        auto found = c.symbols.find(std::string_view(name, n));
        if (found == c.symbols.end()) {
          lua_pushnil(l);
          return 1;
        }
        lua_createtable(l, 0, 2);
        lua_pushvalue(l, 1);
        lua_setfield(l, -2, "name");
        lua_pushstring(l, kind(found->second));
        lua_setfield(l, -2, "kind");
        return 1;
      }, 1);
      lua_setfield(L, -2, "lookup");
      lua_setglobal(L, "compiler");
      if (luaL_loadbufferx(L, p.compile.data(), p.compile.size(), "@compile.lua", "t") ||
          lua_pcall(L, 0, 1, 0)) {
        auto why = lua_tostring(L, -1);
        throw Error(why ? why : "compile.lua failed");
      }
      if (lua_isnil(L, -1)) throw Error("declined by compile.lua");
      if (!lua_istable(L, -1)) throw Error("expected compilation table");
      lua_pushnil(L);
      while (lua_next(L, 1)) {
        auto k = stringAt(L, -2);
        if (k != "sources" && k != "init") throw Error("unknown compilation field " + k);
        lua_pop(L, 1);
      }
      lua_pushliteral(L, "init");
      lua_rawget(L, 1);
      init = lua_isnil(L, -1) ? std::string{} : stringAt(L, -1);
      lua_pop(L, 1);
      if (!init.empty() && (init == "main" || init == "config" || ctx.symbols.contains(init)))
        throw Error("initializer already reserved or declared: " + init);
      lua_pushliteral(L, "sources");
      lua_rawget(L, 1);
      if (!lua_istable(L, -1)) throw Error("expected ordered sources");
      auto n = lua_rawlen(L, 2);
      if (!n || n > maxSources) throw Error("expected 1-128 sources");
      lua_pushnil(L);
      while (lua_next(L, 2)) {
        if (!lua_isinteger(L, -2) || lua_tointeger(L, -2) < 1 || lua_tointeger(L, -2) > lua_Integer(n))
          throw Error("invalid source index");
        lua_pop(L, 1);
      }
      std::vector<Asset> files;
      auto remaining = budget;
      for (size_t i = 1; i <= n; ++i) {
        lua_rawgeti(L, 2, i);
        auto bytes = stringAt(L, -1);
        lua_pop(L, 1);
        if (bytes.starts_with("\xef\xbb\xbf")) bytes.erase(0, 3);
        if (bytes.empty() || bytes.size() > remaining) throw Error("invalid JASS source size");
        remaining -= bytes.size();
        auto path = "SHW3\\" + p.id + "\\" + std::to_string(i) + ".j";
        files.push_back({std::move(path), std::move(bytes)});
      }
      budget = remaining;
      return files;
    }
  }

  void Compilation::skip(const std::string& id, std::string reason) {
    skipped.insert(id);
    diagnostics.push_back("JASS skipped " + id + ": " + reason);
  }

  std::vector<Asset> Compilation::next(const Plan& plan, const Declarations& symbols) {
    // An initializer must first appear as a function in this package's input.
    if (!pending.empty()) {
      auto entry = symbols.find(init);
      if (init.empty() || (entry != symbols.end() && entry->second == Declaration::Function))
        included.emplace(pending, init);
      else
        skip(pending, "missing initializer: " + init);
      pending.clear();
    }
    while (index < plan.size()) {
      const auto& p = plan[index++];
      auto missing = std::ranges::find_if(p.imports, [&](auto& id) { return skipped.contains(id); });
      if (missing != p.imports.end()) {
        skip(p.id, "unavailable dependency " + *missing);
        continue;
      }
      if (p.compile.empty()) continue;
      try {
        Context ctx{plan, p, symbols};
        auto files = evaluate(ctx, init, remaining);
        pending = p.id;
        return files;
      } catch (const Error& e) {
        skip(p.id, e.what());
      }
    }
    return {};
  }
}
