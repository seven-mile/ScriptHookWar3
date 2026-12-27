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
    auto a = instance(L, view);
    auto& batch = view.batch;
    try {
      std::string_view op = luaL_checkstring(L, 1);
      Fields fields;
      int count = 0;
      bool write = op == "set" || op == "unset" || op == "edit" || op == "reset";
      bool ok = classic::readDefinition(a, [&](const Source& source, Database& db, const Fields& live) {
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
