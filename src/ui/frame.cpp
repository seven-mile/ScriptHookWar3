#include "ui/frame.h"
#include "ui/keyboard.h"
#include <imgui_internal.h>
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

  void Frame::start() {
    pending.clear();
    requests.clear();
    nextOwner.clear();
    nextTitle.clear();
    nextEditing = false;
    if (blur) {
      ImGui::ClearActiveID();
      blur = false;
    }
    ImGui::NewFrame();
  }

  int shortcut(lua_State* L) {
    auto& f = require(L, false);
    const unsigned chord = Keyboard::chord(label(L));
    if (!chord) return luaL_argerror(L, 1, "unknown shortcut");
    f.requests.push_back({chord, active.package});
    for (auto& b : f.bindings) {
      if (b.chord == chord && b.package == active.package && b.pressed) {
        b.pressed = false;
        lua_pushboolean(L, true);
        return 1;
      }
    }
    lua_pushboolean(L, false);
    return 1;
  }

  int display_size(lua_State* L) {
    require(L, false);
    auto size = ImGui::GetIO().DisplaySize;
    lua_pushnumber(L, size.x);
    lua_pushnumber(L, size.y);
    return 2;
  }

  static int panel(lua_State* L, bool modal) {
    auto& f = require(L, false);
    if (!modal && f.modal()) return 0;
    const char* title = label(L);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    const bool placed = !lua_isnoneornil(L, 3);
    // Package IDs cannot contain slash. Reserve ### for this suffix.
    const char* name = lua_pushfstring(L, "%s###%s/%s", title, active.package, title);
    luaL_checkstack(L, 2, "window");
    ImVec2 pos{}, size{};
    if (placed) {
      luaL_checktype(L, 3, LUA_TTABLE);
      pos = {coordinate(L, "x"), coordinate(L, "y")};
      size = {coordinate(L, "width"), coordinate(L, "height")};
      if (size.x <= 0 || size.y <= 0) return luaL_argerror(L, 3, "expected positive size");
    }
    // Acquire on a frame boundary. Only the exact owner can renew the lease.
    if (modal) {
      if (!f.nextOwner.empty()) return 0;
      if (!f.modal()) {
        f.nextOwner = active.package;
        f.nextTitle = title;
        return 0;
      }
      if (f.owner != active.package || f.title != title) return 0;
    }
    if (placed) {
      ImGui::SetNextWindowPos(pos, modal ? ImGuiCond_Always : ImGuiCond_Once);
      ImGui::SetNextWindowSize(size, modal ? ImGuiCond_Always : ImGuiCond_Once);
    }
    int status = LUA_OK;
    auto flags = modal ? ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize : 0;
    bool open = ImGui::Begin(name, nullptr, flags);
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
    if (modal) {
      f.nextOwner = active.package;
      f.nextTitle = title;
    }
    f.pending.push_back(rect);
    return 0;
  }

  int window(lua_State* L) { return panel(L, false); }
  int modal(lua_State* L) { return panel(L, true); }

  int child(lua_State* L) {
    require(L);
    const char* name = label(L);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    auto reserve = luaL_optinteger(L, 3, 0);
    if (reserve < 0 || reserve > 64) return luaL_argerror(L, 3, "expected 0..64 rows");
    int status = LUA_OK;
    if (ImGui::BeginChild(name, {0, -float(reserve) * ImGui::GetFrameHeightWithSpacing()},
                          0, ImGuiWindowFlags_HorizontalScrollbar)) {
      lua_pushvalue(L, 2);
      status = lua_pcall(L, 0, 0, 0);
    }
    ImGui::EndChild();
    if (status != LUA_OK) return lua_error(L);
    return 0;
  }

  int scroll_to_bottom(lua_State* L) {
    require(L);
    ImGui::SetScrollHereY(1);
    return 0;
  }

  int input_text(lua_State* L) {
    auto& f = require(L);
    const char* name = label(L);
    size_t n;
    auto value = luaL_checklstring(L, 2, &n);
    char buf[4096];
    if (n >= sizeof(buf) || memchr(value, 0, n)) return luaL_argerror(L, 2, "expected up to 4095 bytes without NUL");
    memcpy(buf, value, n + 1);
    const bool options = !lua_isnoneornil(L, 3);
    if (options) luaL_checktype(L, 3, LUA_TTABLE);
    auto option = [&](const char* key) {
      if (!options) return false;
      lua_getfield(L, 3, key);
      bool on = lua_toboolean(L, -1);
      lua_pop(L, 1);
      return on;
    };
    int flags = ImGuiInputTextFlags_EnterReturnsTrue;
    if (option("history")) flags |= ImGuiInputTextFlags_CallbackHistory;
    if (option("completion")) flags |= ImGuiInputTextFlags_CallbackCompletion;
    bool focus = option("focus") && !f.nextEditing;
    if (option("fill")) ImGui::SetNextItemWidth(-1);
    if (focus) ImGui::SetKeyboardFocusHere();

    // Lua owns the value. Only reload when it replaced the active text
    // between frames (e.g. history), preserving native editing otherwise.
    auto id = ImGui::GetID(name);
    if (auto* state = ImGui::GetInputTextState(id); state && ImGui::GetActiveID() == id &&
        std::string_view(state->TextA.Data, state->TextLen) != std::string_view(value, n))
      state->ReloadUserBufAndMoveToEnd();

    const char* event = nullptr;
    auto callback = [](ImGuiInputTextCallbackData* data) {
      auto& result = *static_cast<const char**>(data->UserData);
      if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
        if (data->CursorPos == data->BufTextLen) result = "complete";
      } else {
        result = data->EventKey == ImGuiKey_UpArrow ? "previous" : "next";
      }
      return 0;
    };
    if (ImGui::InputText(name, buf, sizeof(buf), flags, callback, &event)) event = "submit";
    if (ImGui::IsItemActive() || focus) f.nextEditing = true;
    lua_pushboolean(L, std::string_view(buf) != std::string_view(value, n));
    lua_pushstring(L, buf);
    lua_pushstring(L, event);
    return 3;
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

  // Numeric drags deliberately opt out of the temporary text editor.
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
