#include "objects/schema.h"
#include "objects/rawcode.h"
#include "lua/object_data.h"
#include "lua/package_api.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <lua.hpp>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

namespace objects {
  namespace fs = std::filesystem;
  namespace {
    using Error = std::runtime_error;
    std::string text(lua_State* L, int index) {
      if (lua_type(L, index) != LUA_TSTRING)
        throw Error("expected string");
      size_t size;
      auto p = lua_tolstring(L, index, &size);
      if (size > 8191 || memchr(p, 0, size))
        throw Error("invalid string");
      return {p, size};
    }
    std::string code(lua_State* L, int index) {
      auto value = text(L, index);
      if (value.size() != 4 ||
          value.find_first_not_of(
              "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") != value.npos)
        throw Error("expected four ASCII letters/digits");
      return value;
    }
    int indexOf(lua_State* L, int i) {
      if (!lua_isinteger(L, i) || lua_tointeger(L, i) < 0 || lua_tointeger(L, i) > 255)
        throw Error("invalid index");
      return static_cast<int>(lua_tointeger(L, i));
    }
    Kind objectKind(lua_State* L, int i) {
      auto kind = indexOf(L, i);
      if (static_cast<size_t>(kind) >= families.size())
        throw Error("invalid object kind");
      return families[kind].kind;
    }
    Key key(lua_State* L, int i) {
      return {objectKind(L, i), code(L, i + 1)};
    }
    Value value(lua_State* L) {
      auto type = text(L, 7);
      if (type == "string")
        return {Value::String, text(L, 8)};
      if (lua_type(L, 8) != LUA_TNUMBER)
        throw Error("expected number");
      if (type == "int") {
        int ok;
        auto v = lua_tointegerx(L, 8, &ok);
        if (!ok || v < INT32_MIN || v > INT32_MAX)
          throw Error("expected signed 32-bit integer");
        return {Value::Integer, static_cast<int32_t>(v)};
      }
      float v = static_cast<float>(lua_tonumber(L, 8));
      if (!std::isfinite(v) || (type != "real" && type != "unreal"))
        throw Error("expected finite real/unreal");
      return {type == "real" ? Value::Real : Value::Unreal, v};
    }
    struct Evaluation {
      Database& db;
      const Source& source;
      bool session = false, writable = true;
      ByKind<unsigned> cursors;
      unsigned heroCursor = 0;
      // One before-image per touched row. A missing value marks an insertion.
      std::map<Key, std::optional<Definition>> before;

      Definition& edit(const Key& k) {
        if (session && !before.contains(k)) {
          auto it = db.find(k);
          if (it == db.end()) before.emplace(k, std::nullopt);
          else before.emplace(k, it->second);
        }
        return db[k];
      }

      void rollback() {
        for (auto& [k, original] : before) {
          if (original) db.at(k) = std::move(*original);
          else db.erase(k);
        }
      }

      void requireWrite() const {
        if (!writable) throw Error("read-only object view");
      }

      std::string allocate(const Key& parent) {
        // War3 distinguishes heroes by an uppercase first letter. Separate
        // prefixes also avoid aliasing ability names in the unit Profile cache.
        const bool hero = parent.kind == Kind::Unit && parent.id[0] >= 'A' && parent.id[0] <= 'Z';
        auto& cursor = hero ? heroCursor : cursors[parent.kind];
        constexpr char digits[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        std::string id(4, '0');
        id[0] = hero ? 'X' : family(parent.kind).prefix;
        while (cursor < 36 * 36 * 36) {
          auto n = cursor++;
          for (int i = 3; i > 0; --i, n /= 36)
            id[i] = digits[n % 36];
          if (!source.occupied(db, id)) return id;
        }
        throw Error("dynamic rawcode space exhausted");
      }
    };
    int apply(lua_State* L, Evaluation& eval, const Fields* overrides = nullptr) {
      auto& db = eval.db;
      auto op = text(L, 1);
      if (op == "check") return 0; // command() already checked the transaction lifetime.
      if (op == "schema") {
        const Family* spec = lua_isinteger(L, 2) ? &family(objectKind(L, 2)) : nullptr;
        auto t = eval.source.tables.find(spec ? spec->metadata : text(L, 2) + "MetaData");
        if (t == eval.source.tables.end())
          return 0;
        lua_createtable(L, 0, int(t->second.size()));
        for (auto& [id, row] : t->second) {
          if (spec && !Source::applicable(spec->kind, row)) continue;
          lua_createtable(L, 0, int(row.size()));
          for (auto& [col, cell] : row) {
            lua_pushlstring(L, cell.data(), cell.size());
            lua_setfield(L, -2, col.c_str());
          }
          if (id.size() == 4 && row.contains("type")) {
            auto type = describe(row.at("type"));
            if (type.wire) {
              lua_pushstring(L, type.wire);
              lua_setfield(L, -2, "wire");
            }
            if (type.target) {
              lua_pushstring(L, type.target);
              lua_setfield(L, -2, "target");
            }
            lua_pushboolean(L, type.list);
            lua_setfield(L, -2, "references");
          }
          lua_setfield(L, -2, id.c_str());
        }
        return 1;
      }
      if (op == "ids") {
        Kind kind = objectKind(L, 2);
        std::set<std::string> ids;
        if (auto it = eval.source.ids.find(kind); it != eval.source.ids.end())
          ids = it->second;
        for (auto& [k, row] : eval.source.map)
          if (k.kind == kind)
            ids.insert(k.id);
        for (auto& [k, row] : db)
          if (k.kind == kind)
            ids.insert(k.id);
        lua_createtable(L, int(ids.size()), 0);
        int i = 0;
        for (auto& id : ids) {
          lua_pushstring(L, id.c_str());
          lua_rawseti(L, -2, ++i);
        }
        return 1;
      }
      auto k = key(L, 2);
      if (op == "identity") {
        auto base = eval.source.baseId(db, k);
        if (base.empty()) return 0;
        lua_pushstring(L, base.c_str());
        if (k.kind == Kind::Ability) {
          auto& row = eval.source.tables.at("AbilityData").at(base);
          if (auto c = row.find("code"); c != row.end()) {
            lua_pushstring(L, c->second.c_str());
            return 2;
          }
        }
        return 1;
      }
      if (op == "derive" || op == "clone") {
        eval.requireWrite();
        Key target{k.kind, eval.session && lua_isnoneornil(L, 4) ? eval.allocate(k) : code(L, 4)};
        if (eval.session && eval.source.occupied(db, target.id))
          throw Error("occupied rawcode " + target.id);
        if (target == k || db.contains(target) || eval.source.map.contains(target) ||
            (eval.source.ids.contains(k.kind) && eval.source.ids.at(k.kind).contains(target.id)))
          throw Error("duplicate or cyclic definition " + target.id);
        if (op == "clone") {
          auto copy = eval.source.effective(db, k);
          if (copy.base.empty())
            copy.base = k.id;
          eval.edit(target) = std::move(copy);
        } else
          eval.edit(target).base = k.id;
        if (db.size() > 4096) throw Error("too many object rows");
        lua_pushstring(L, target.id.c_str());
        return 1;
      } else {
        Field f{code(L, 4), indexOf(L, 5), indexOf(L, 6)};
        if (family(k.kind).encoding == FieldEncoding::Plain && (f.level || f.column))
          throw Error("this family has no indexed fields");
        if (op == "get") {
          auto found = eval.source.get(db, k, f);
          if (overrides && overrides->contains(f)) found = overrides->at(f);
          if (!found)
            return 0;
          const auto& v = *found;
          if (auto s = std::get_if<std::string>(&v.data))
            lua_pushlstring(L, s->data(), s->size());
          else if (auto n = std::get_if<int32_t>(&v.data))
            lua_pushinteger(L, *n);
          else
            lua_pushnumber(L, std::get<float>(v.data));
          return 1;
        }
        if (op != "set")
          throw Error("unknown data command");
        eval.requireWrite();
        auto v = value(L);
        auto& fields = eval.edit(k).fields;
        if (fields.contains(f) && fields.at(f).type != v.type)
          throw Error("inconsistent type for " + f.id);
        fields[f] = std::move(v);
        if (fields.size() > 512)
          throw Error("too many fields");
      }
      if (db.size() > 4096)
        throw Error("too many object rows");
      return 0;
    }
    int command(lua_State* L) {
      try {
        auto eval = *static_cast<Evaluation**>(lua_touserdata(L, lua_upvalueindex(1)));
        if (!eval) throw Error("object transaction has ended");
        return apply(L, *eval);
      } catch (const std::exception& e) {
        lua_pushstring(L, e.what());
      }
      return lua_error(L);
    }
    void validate(const Database& next, const Source* source) {
      size_t bytes = 0;
      for (auto& [k, row] : next) {
        for (auto& [field, v] : row.fields) {
          bytes += 24;
          if (auto str = std::get_if<std::string>(&v.data))
            bytes += str->size();
        }
        if (bytes > 1024 * 1024)
          throw Error("object data exceeds one MiB");
        auto base = next.find({k.kind, row.base});
        if ((base != next.end() && !base->second.base.empty()) ||
            (source && source->map.contains({k.kind, row.base}) &&
             !source->map.at({k.kind, row.base}).base.empty()))
          throw Error("derive from a stock parent");
      }
    }
    constexpr char api[] = R"LUA(
local call = ...
local catalog, instance = {}, nil
)LUA"
#include "lua/object_model.inc"
R"LUA(
local methods = {}
local function ref(kind,id) return setmetatable({kind=kind,id=id},{__index=methods}) end
objects = {unit=function(id) return ref(0,id) end, ability=function(id) return ref(1,id) end}
objects.unit_ids=function() return call("ids",0) end
objects.ability_ids=function() return call("ids",1) end
objects.item=function(id) return ref(2,id) end
objects.item_ids=function() return call("ids",2) end
objects.upgrade=function(id) return ref(3,id) end
objects.upgrade_ids=function() return call("ids",3) end
function methods:derive(id)
  call("derive",self.kind,self.id,id)
  return ref(self.kind,id)
end
function methods:get(field,level,column)
  return call("get",self.kind,self.id,field,level or 0,column or 0)
end
function methods:set(field,v,kind,level,column)
  set(self.kind,self.id,field,level or 0,column or 0,kind or (type(v)=="string" and "string" or "int"),v)
  return self
end
)LUA";
    void execute(const packages::Plan& plan, const packages::Package& package, size_t pass,
                 Evaluation& db) {
      auto& src = package.scripts[pass];
      const char* file = packages::stages[pass];
      auto chunk = std::string("@") + file;
      std::unique_ptr<lua_State, decltype(&lua_close)> vm(luaL_newstate(), lua_close);
      auto L = vm.get();
      if (!L)
        throw Error("cannot allocate data VM");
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
          L, [](lua_State* vm, lua_Debug*) { luaL_error(vm, "data instruction limit"); },
          LUA_MASKCOUNT, 4000000);
      packages::install(L, plan, package, file);
      if (luaL_loadbufferx(L, api, sizeof(api) - 1, "@objects", "t"))
        throw Error("data API load failed");
      *static_cast<Evaluation**>(lua_newuserdatauv(L, sizeof(Evaluation*), 0)) = &db;
      lua_pushcclosure(L, command, 1);
      if (lua_pcall(L, 1, 0, 0) ||
          luaL_loadbufferx(L, src.data(), src.size(), chunk.c_str(), "t") ||
          lua_pcall(L, 0, 0, 0)) {
        auto why = lua_tostring(L, -1);
        throw Error(why ? why : "data stage error");
      }
    }
  } // namespace
  static bool modelFactory(lua_State* L) {
    // The model stays local to this call. In particular we never expose
    // setmetatable, the legacy raw setter, or a global data table to Session.
    static constexpr char model[] =
        "local catalog={}\nreturn function(call,setmetatable,fn,instance) local data\n"
#include "lua/object_model.inc"
        "if instance then return object(refs.abilities,instance) end return fn(data) end";
    // One immutable Source per Session VM. Only the private schema catalog
    // survives a call. Proxies and the expiring command slot remain local.
    if (lua_rawgetp(L, LUA_REGISTRYINDEX, model) == LUA_TNIL) {
      lua_pop(L, 1);
      if (luaL_loadbufferx(L, model, sizeof(model) - 1, "@objects", "t") || lua_pcall(L, 0, 1, 0))
        return false;
      lua_pushvalue(L, -1);
      lua_rawsetp(L, LUA_REGISTRYINDEX, model);
    }
    return true;
  }

  static int metatable(lua_State* L) {
    lua_settop(L, 2);
    lua_setmetatable(L, 1);
    return 1;
  }

  bool access(lua_State* L, const Source& source, Database& draft, bool writable) {
    if (!modelFactory(L)) return false;
    Evaluation eval{draft, source, true, writable};
    auto slot = static_cast<Evaluation**>(lua_newuserdatauv(L, sizeof(Evaluation*), 0));
    *slot = &eval;
    lua_insert(L, -2); // keep the slot rooted even if the closure is collected
    lua_pushvalue(L, -2);
    lua_pushcclosure(L, command, 1);
    lua_pushcfunction(L, metatable);
    lua_pushvalue(L, 1);
    const int status = lua_pcall(L, 3, 1, 0);
    *slot = nullptr;
    lua_remove(L, -2);
    if (status != LUA_OK) {
      eval.rollback();
      return false;
    }
    if (writable) {
      try {
        validate(draft, &source);
      } catch (const std::exception& e) {
        eval.rollback();
        lua_pop(L, 1);
        lua_pushstring(L, e.what());
        return false;
      }
    }
    return true;
  }

  int readProperty(lua_State* L, const Source& source, Database& db, const Fields& fields) {
    Evaluation eval{db, source, true, false};
    return apply(L, eval, &fields);
  }

  void editProperty(lua_State* L, Fields& fields, bool unset) {
    Field f{code(L, 4), indexOf(L, 5), indexOf(L, 6)};
    if (unset) fields.erase(f);
    else fields[f] = value(L);
  }

  // Consume a private command closure and push one instance-scoped view.
  int definitionView(lua_State* L, uint32_t id) {
    if (!modelFactory(L)) return lua_error(L);
    lua_insert(L, -2);
    lua_pushcfunction(L, metatable);
    lua_pushnil(L);
    lua_pushlstring(L, rawcode::fromEngine(id).data(), rawcode::width);
    lua_call(L, 4, 1);
    return 1;
  }

  bool hasSources(const fs::path& root) { return packages::present(root); }
  bool evaluate(const fs::path& root, Database& result, std::string& error, const Source* source) {
    try {
      return evaluate(packages::discover(root), result, error, source);
    } catch (const std::exception& e) {
      error = e.what();
      return false;
    }
  }
  bool evaluate(const packages::Plan& plan, Database& result, std::string& error,
                const Source* source) {
    Database next;
    const Source empty;
    Evaluation eval{next, source ? *source : empty};
    std::string mod;
    try {
      // Catch syntax errors before the first native map callback. Executing a
      // factory still requires the real world and belongs to Session creation.
      for (auto& pkg : plan)
        if (!pkg.main.empty()) {
          mod = pkg.id;
          std::unique_ptr<lua_State, decltype(&lua_close)> vm(luaL_newstate(), lua_close);
          if (!vm)
            throw Error("cannot allocate syntax checker");
          if (luaL_loadbufferx(vm.get(), pkg.main.data(), pkg.main.size(), "@main.lua", "t") !=
              LUA_OK) {
            auto error = lua_tostring(vm.get(), -1);
            throw Error(error ? error : "invalid main.lua");
          }
        }
      for (size_t pass = 0; pass < packages::stages.size(); ++pass)
        for (auto& package : plan)
          if (!package.scripts[pass].empty()) {
            mod = package.id;
            execute(plan, package, pass, eval);
          }
      validate(next, source);
      result = std::move(next);
      return true;
    } catch (const std::exception& e) {
      error = mod + ": " + e.what();
      return false;
    }
  }
} // namespace objects
