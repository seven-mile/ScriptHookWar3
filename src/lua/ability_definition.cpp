#include "pch.h"
#include "engine/classic/ability.h"
#include "lua/jass.h"
#include "lua/object_data.h"
#include <stdexcept>

namespace objects {
  // The closure owns a checked handle, never a native pointer. Batch edits
  // share this root and its level views only for the duration of the callback.
  static size_t instance(lua_State* L) {
    jass::RequireWorld(L);
    const auto& h = jass::CheckHandle(L, lua_upvalueindex(1));
    return classic::BorrowAgent(h.value);
  }

  static int instanceCommand(lua_State* L) {
    auto a = instance(L);
    auto& batch = *static_cast<Fields**>(lua_touserdata(L, lua_upvalueindex(2)));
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
        const auto& h = jass::HandleAt(L, lua_upvalueindex(1));
        a = jass::Valid(h) ? classic::BorrowAgent(h.value) : 0;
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

  int abilityDefinition(lua_State* L) {
    jass::RequireWorld(L);
    const auto& h = jass::CheckHandle(L, 1);
    auto a = classic::BorrowAgent(h.value);
    if (!classic::definitionAvailable(a)) return 0;
    lua_pushvalue(L, 1);
    *static_cast<Fields**>(lua_newuserdatauv(L, sizeof(Fields*), 0)) = nullptr;
    lua_pushcclosure(L, instanceCommand, 2);
    return definitionView(L, classic::AbilityId(a));
  }
} // namespace objects
