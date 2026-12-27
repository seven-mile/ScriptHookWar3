#include "lua/compile.h"
#include "lua/package_api.h"
#include <algorithm>
#include <memory>
#include <stdexcept>
#include <windows.h>

namespace packages {
  namespace {
    using Text = std::string_view;
    using Symbols = std::map<std::string, std::string, std::less<>>;
    using Error = std::runtime_error;

    // Declaration preflight, not a parser or a substitute for the game's
    // type checker. Ignore function references, locals, comments and literals.
    template<class Declare>
    void declarations(Text text, Declare declare) {
      if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
      bool globals = false;
      while (!text.empty()) {
        Text words[7]{};
        int count = 0;
        while (!text.empty()) {
          char c = text.front();
          text.remove_prefix(1);
          if (c == '\n' || c == '\r') break;
          if (c == '/' && text.starts_with('/')) {
            auto end = text.find_first_of("\r\n");
            text = end == Text::npos ? Text{} : text.substr(end);
            break;
          }
          if (c == '"' || c == '\'') {
            while (!text.empty()) {
              auto ch = text.front();
              text.remove_prefix(1);
              if (ch == c) break;
              if (ch == '\\' && !text.empty()) text.remove_prefix(1);
            }
          } else if (c != ' ' && c != '\t') {
            auto word = text.data() - 1;
            while (!text.empty() && Text(" \t\r\n/=()\"'").find(text.front()) == Text::npos)
              text.remove_prefix(1);
            if (count < 7) words[count++] = Text(word, text.data() - word);
          }
        }
        auto w = words + (words[0] == "constant" ? 1 : 0);
        if (w[0] == "globals") globals = true;
        else if (w[0] == "endglobals") globals = false;
        else if (globals) {
          auto name = w[w[1] == "array" ? 2 : 1];
          if (!name.empty()) declare(name, false);
        } else if ((w[0] == "function" || w[0] == "native" || w[0] == "type") && !w[1].empty()) {
          declare(w[1], w[0] == "function" && w[2] == "takes" && w[3] == "nothing" &&
                        w[4] == "returns" && w[5] == "nothing");
        }
      }
    }

    struct Context {
      const Plan& plan;
      const Package& self;
      Symbols& symbols;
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
      if (!n || n > 256 * 1024 || memchr(ptr, 0, n) ||
          !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, ptr, int(n), nullptr, 0))
        throw Error("expected nonempty UTF-8 text up to 256 KiB");
      return {ptr, n};
    }

    void addPackage(Context& ctx, Compilation& out, size_t& budget) {
      auto& p = ctx.self;
      auto& symbols = ctx.symbols;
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
        lua_pushboolean(l, c.symbols.contains(luaL_checkstring(l, 1)));
        return 1;
      }, 1);
      lua_setfield(L, -2, "has");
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
      auto init = lua_isnil(L, -1) ? std::string{} : stringAt(L, -1);
      lua_pop(L, 1);
      lua_pushliteral(L, "sources");
      lua_rawget(L, 1);
      if (!lua_istable(L, -1)) throw Error("expected ordered sources");
      auto n = lua_rawlen(L, 2);
      if (!n || n > 128) throw Error("expected 1-128 sources");
      lua_pushnil(L);
      while (lua_next(L, 2)) {
        if (!lua_isinteger(L, -2) || lua_tointeger(L, -2) < 1 || lua_tointeger(L, -2) > lua_Integer(n))
          throw Error("invalid source index");
        lua_pop(L, 1);
      }
      bool found = init.empty();
      Symbols own;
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
        declarations(bytes, [&](Text name, bool entry) {
          if (name == "main" || name == "config") throw Error("reserved map entry " + std::string(name));
          if (auto hit = symbols.find(name); hit != symbols.end())
            throw Error("duplicate " + std::string(name) + " from " + hit->second);
          if (!own.emplace(name, path).second) throw Error("duplicate " + std::string(name));
          if (entry && name == init) found = true;
        });
        files.push_back({std::move(path), std::move(bytes)});
      }
      if (!found) throw Error("initializer must be declared here and take/return nothing");
      out.included.emplace(p.id, std::move(init));
      for (auto& file : files) out.files.push_back(std::move(file));
      symbols.merge(own);
      budget = remaining;
    }
  }

  Compilation composeJass(const Plan& plan, std::array<Text, 3> inputs) {
    Compilation out;
    Symbols symbols;
    for (auto input : inputs)
      declarations(input, [&](Text name, bool) { symbols.emplace(name, "map or game library"); });
    size_t budget = 64 * 1024 * 1024;
    std::set<std::string> skipped;
    for (auto& p : plan) {
      try {
        for (auto& dep : p.imports)
          if (skipped.contains(dep)) throw Error("unavailable dependency " + dep);
        if (p.compile.empty()) continue;
        Context ctx{plan, p, symbols};
        addPackage(ctx, out, budget);
      } catch (const Error& e) {
        skipped.insert(p.id);
        out.diagnostics.push_back("JASS skipped " + p.id + ": " + e.what());
      }
    }
    return out;
  }
}
