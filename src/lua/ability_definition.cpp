#include "pch.h"
#include "engine/classic/ability.h"
#include "lua/jass.h"
#include "lua/inventory.h"
#include "lua/object_data.h"
#include <stdexcept>

namespace objects {
  // The closure owns a checked handle, never a native pointer. Batch edits
  // share this root and its level views only for the duration of the callback.
  struct View {
    uint32_t id;
    std::optional<unsigned> grant;
    Fields* batch{};
    bool draft{};
  };

  static classic::DefinitionTarget instance(lua_State* L, const View& view) {
    const auto& h = jass::HandleAt(L, lua_upvalueindex(1));
    if (!jass::Valid(h)) return {};
    auto agent = classic::BorrowAgent(h.value);
    if (!view.grant) return {agent, view.id};
    // A retained level or batch view follows a moved declaration, too.
    auto g = static_cast<equipment::Grant*>(lua_touserdata(L, lua_upvalueindex(3)));
    auto index = classic::grantIndex(*h.identity, g->token);
    if (!index || !g->id) return {};
    return {agent, view.id, index};
  }

  static int instanceCommand(lua_State* L) {
    jass::RequireWorld(L);
    auto& view = *static_cast<View*>(lua_touserdata(L, lua_upvalueindex(2)));
    auto a = view.draft ? classic::DefinitionTarget{} : instance(L, view);
    auto& batch = view.batch;
    try {
      std::string_view op = luaL_checkstring(L, 1);
      Fields fields;
      int count = 0;
      bool write = op == "set" || op == "unset" || op == "edit" || op == "reset";
      if (view.draft && !batch) throw std::runtime_error("expired grant initializer");
      bool ok = view.draft ? classic::readGrantBase(view.id, [&](const Source& source, Database& db) {
        if (!write) count = readProperty(L, source, db, *batch);
        else if (op != "reset") fields = *batch;
      }) : classic::readDefinition(a, [&](const Source& source, Database& db, const Fields& live) {
        const auto& current = batch ? *batch : live;
        if (!write) {
          count = readProperty(L, source, db, current);
        } else if (op != "reset") fields = current;
      });
      if (!ok) throw std::runtime_error("ability definition unavailable");
      if (!write) return count;
      if (op == "edit") {
        if (batch || !lua_isfunction(L, 2)) throw std::runtime_error("expected a non-nested definition edit");
        const auto before = fields;
        lua_settop(L, 3);
        batch = &fields;
        int result = lua_pcall(L, 1, 0, 0);
        batch = nullptr;
        if (result != LUA_OK) throw std::runtime_error(lua_tostring(L, -1) ? lua_tostring(L, -1) : "definition edit failed");
        a = instance(L, view);
        bool changed = false;
        if (!classic::readDefinition(a, [&](const Source&, Database&, const Fields& live) {
              changed = before != live;
            }) || changed) throw std::runtime_error("ability changed during definition edit");
      } else if (op != "reset") {
        editProperty(L, fields, op == "unset");
      }
      if (batch) *batch = std::move(fields);
      else if (!classic::writeDefinition(a, std::move(fields)))
        throw std::runtime_error("cannot publish ability definition (check field, level and snapshot capacity)");
      return 0;
    } catch (const std::exception& e) {
      lua_pushstring(L, e.what());
    }
    return lua_error(L);
  }

  static int pushDefinition(lua_State* L, int owner, classic::DefinitionTarget target) {
    if (!classic::definitionAvailable(target)) return 0;
    lua_pushvalue(L, owner);
    new (lua_newuserdatauv(L, sizeof(View), 0)) View{target.id, target.grant};
    if (target.grant) lua_pushvalue(L, 1);
    lua_pushcclosure(L, instanceCommand, target.grant ? 3 : 2);
    return definitionView(L, target.id);
  }

  int addGrant(lua_State* L) {
    auto item = jass::CheckAgent(L, "item");
    luaL_checktype(L, 2, LUA_TSTRING);
    if (lua_rawlen(L, 2) != rawcode::width) return luaL_argerror(L, 2, "expected four-byte rawcode");
    uint32_t id = rawcode::toEngine({lua_tostring(L, 2), rawcode::width});
    if (classic::abilityKind(id) != classic::AbilityKind::Item)
      return luaL_argerror(L, 2, "expected published item ability");
    std::optional<unsigned> index;
    if (lua_isnoneornil(L, 3)) index = classic::addGrant(item, id, {});
    else {
      luaL_checktype(L, 3, LUA_TFUNCTION);
      // Keep the root alive on our stack even if the callback collects the proxy.
      auto view = new (lua_newuserdatauv(L, sizeof(View), 0)) View{id, {}, nullptr, true};
      lua_pushvalue(L, 3);
      lua_pushnil(L);
      lua_pushvalue(L, -3);
      lua_pushcclosure(L, instanceCommand, 2);
      int result;
      {
        Fields fields;
        view->batch = &fields;
        definitionView(L, id);
        result = lua_pcall(L, 1, 0, 0);
        view->batch = nullptr;
        const auto& h = jass::HandleAt(L, 1);
        if (result == LUA_OK && jass::Valid(h))
          index = classic::addGrant(classic::BorrowAgent(h.value), id, std::move(fields));
      }
      if (result != LUA_OK) return lua_error(L);
    }
    if (!index) lua_pushnil(L);
    else equipment::PushGrant(L, 1, *index, id);
    return 1;
  }

  int abilityDefinition(lua_State* L) {
    jass::RequireWorld(L);
    auto a = classic::BorrowAgent(jass::CheckHandle(L, 1).value);
    if (!a) return 0;
    return pushDefinition(L, 1, {a, classic::AbilityId(a)});
  }

  int grantDefinition(lua_State* L, unsigned index, uint32_t id) {
    auto item = classic::BorrowAgent(jass::CheckHandle(L, -1).value);
    return pushDefinition(L, -1, {item, id, index});
  }
} // namespace objects
