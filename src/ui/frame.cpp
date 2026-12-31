#include "ui/frame.h"
#include <cfloat>
#include <cmath>

namespace ui {
  namespace {
    Frame& require(lua_State* L, bool window = true) {
      if (active.vm != L || !active.frame) luaL_error(L, "ui requires on_ui");
      if (active.frame->inWindow != window)
        luaL_error(L, window ? "expected ui.window scope" : "nested ui.window");
      return *active.frame;
    }

    float coordinate(lua_State* L, const char* key) {
      lua_pushstring(L, key);
      lua_rawget(L, 3);
      float value = static_cast<float>(luaL_checknumber(L, -1));
      lua_pop(L, 1);
      if (!std::isfinite(value)) luaL_argerror(L, 3, "expected finite coordinates");
      return value;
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
    if (f.modal) return 0;
    const char* title = label(L);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    const bool placed = !lua_isnoneornil(L, 3);
    // Package IDs cannot contain slash. Reserve ### for this suffix.
    const char* name = lua_pushfstring(L, "%s###%s/%s", title, active.package, title);
    luaL_checkstack(L, 2, "window");
    if (placed) {
      luaL_checktype(L, 3, LUA_TTABLE);
      ImVec2 pos{coordinate(L, "x"), coordinate(L, "y")};
      ImVec2 size{coordinate(L, "width"), coordinate(L, "height")};
      if (size.x <= 0 || size.y <= 0) return luaL_argerror(L, 3, "expected positive size");
      ImGui::SetNextWindowPos(pos, ImGuiCond_Once);
      ImGui::SetNextWindowSize(size, ImGuiCond_Once);
    }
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

  int same_line(lua_State* L) {
    require(L);
    ImGui::SameLine();
    return 0;
  }

  int separator(lua_State* L) {
    require(L);
    ImGui::Separator();
    return 0;
  }

  // The host currently owns pointer gestures only. Ctrl-click must not
  // activate ImGui's temporary text editor and leak typing into the game.
  static constexpr auto dragFlags = ImGuiSliderFlags_NoInput | ImGuiSliderFlags_NoRoundToFormat;

  static float speed(lua_State* L, float fallback) {
    auto step = static_cast<float>(luaL_optnumber(L, 3, fallback));
    if (!std::isfinite(step) || step <= 0) luaL_argerror(L, 3, "expected a positive finite speed");
    return step;
  }

  int drag_int(lua_State* L) {
    auto& f = require(L);
    auto integer = [&](int index) {
      auto n = luaL_checkinteger(L, index);
      if (n < INT32_MIN || n > INT32_MAX) luaL_argerror(L, index, "expected a signed 32-bit integer");
      return static_cast<int>(n);
    };
    int original = integer(2), value = original;
    int lo = lua_isnoneornil(L, 4) ? INT32_MIN : integer(4);
    int hi = lua_isnoneornil(L, 5) ? INT32_MAX : integer(5);
    if (lo >= hi) return luaL_argerror(L, 5, "expected maximum above minimum");
    bool changed = ImGui::DragInt(label(L), &value, speed(L, 1), lo, hi, "%d", dragFlags) && !f.pointer.cancelled;
    lua_pushboolean(L, changed);
    lua_pushinteger(L, changed ? value : original);
    return 2;
  }

  int drag_float(lua_State* L) {
    auto& f = require(L);
    auto finite = [&](int index) {
      auto n = luaL_checknumber(L, index);
      if (!std::isfinite(n)) luaL_argerror(L, index, "expected a finite number");
      return n;
    };
    double original = finite(2), value = original;
    double lo = lua_isnoneornil(L, 4) ? -DBL_MAX : finite(4);
    double hi = lua_isnoneornil(L, 5) ? DBL_MAX : finite(5);
    if (lo >= hi) return luaL_argerror(L, 5, "expected maximum above minimum");
    bool changed = ImGui::DragScalar(label(L), ImGuiDataType_Double, &value, speed(L, .1f),
                                     &lo, &hi, "%.3f", dragFlags) && !f.pointer.cancelled;
    lua_pushboolean(L, changed);
    lua_pushnumber(L, changed ? value : original);
    return 2;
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
