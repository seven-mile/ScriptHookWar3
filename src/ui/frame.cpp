#include "ui/frame.h"

namespace ui {
  namespace {
    Frame& require(lua_State* L, bool window = true) {
      if (active.vm != L || !active.frame) luaL_error(L, "ui requires on_ui");
      if (active.frame->inWindow != window)
        luaL_error(L, window ? "expected ui.window scope" : "nested ui.window");
      return *active.frame;
    }

    const char* label(lua_State* L) {
      size_t size;
      const char* value = luaL_checklstring(L, 1, &size);
      std::string_view text(value, size);
      if (!size || size > 256 || text.find('\0') != text.npos || text.find("###") != text.npos)
        luaL_argerror(L, 1, "expected 1..256 bytes without NUL or ###");
      return value;
    }
  }

  int window(lua_State* L) {
    auto& f = require(L, false);
    const char* title = label(L);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    // Package IDs cannot contain slash. Reserve ### for this suffix.
    const char* name = lua_pushfstring(L, "%s###%s/%s", title, active.package, title);
    luaL_checkstack(L, 2, "window");
    // Stagger windows on first use. ImGui retains their positions in memory.
    size_t columns = ImGui::GetIO().DisplaySize.x >= 800 ? 2 : 1;
    float x = 32.f + 372.f * float(f.pending.size() % columns);
    float y = 80.f + 202.f * float(f.pending.size() / columns % 2);
    ImGui::SetNextWindowPos({x, y}, ImGuiCond_Once);
    ImGui::SetNextWindowSize({360, 190}, ImGuiCond_Once);
    int status = LUA_OK;
    bool open = ImGui::Begin(name);
    Rect rect{ImGui::GetWindowPos(), ImGui::GetWindowSize()};
    if (open) {
      f.inWindow = true;
      lua_pushvalue(L, 2);
      status = lua_pcall(L, 0, 0, 0);
      f.inWindow = false;
    }
    // Lua errors can longjmp. Close the ImGui scope before propagating them.
    ImGui::End();
    if (status != LUA_OK) return lua_error(L);
    f.pending.push_back(rect);
    return 0;
  }

  int id(lua_State* L) {
    require(L);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (lua_type(L, 1) != LUA_TSTRING && !lua_isinteger(L, 1))
      return luaL_argerror(L, 1, "expected string or integer");
    luaL_checkstack(L, 2, "id");
    const char* key = label(L);
    ImGui::PushID(key, key + lua_rawlen(L, 1));
    lua_pushvalue(L, 2);
    int status = lua_pcall(L, 0, 0, 0);
    ImGui::PopID();
    if (status != LUA_OK) return lua_error(L);
    return 0;
  }

  int text(lua_State* L) {
    require(L);
    ImGui::TextUnformatted(luaL_checkstring(L, 1));
    return 0;
  }

  int button(lua_State* L) {
    auto& f = require(L);
    lua_pushboolean(L, ImGui::Button(label(L)) && !f.pointer.cancelled);
    return 1;
  }

  int checkbox(lua_State* L) {
    auto& f = require(L);
    luaL_checktype(L, 2, LUA_TBOOLEAN);
    bool value = lua_toboolean(L, 2);
    bool changed = ImGui::Checkbox(label(L), &value) && !f.pointer.cancelled;
    lua_pushboolean(L, changed);
    lua_pushboolean(L, changed ? value : lua_toboolean(L, 2));
    return 2;
  }
}
