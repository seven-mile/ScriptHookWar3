#pragma once
#include <lua.hpp>
#include <imgui.h>
#include <algorithm>
#include <array>
#include <string_view>
#include <vector>

namespace ui {
  struct Rect {
    ImVec2 pos, size;
    bool contains(float x, float y) const {
      return x >= pos.x && y >= pos.y && x < pos.x + size.x && y < pos.y + size.y;
    }
  };

  // A press owns its whole gesture. A second button joins the same drag.
  // A cancelled UI gesture still consumes its eventual orphan release.
  struct Pointer {
    enum Owner { Idle, Game, Panel, Cancelled };
    std::array<Owner, 3> held{};
    bool cancelled{};
    bool dragging() const { return std::ranges::find(held, Panel) != held.end(); }
    bool over(bool inside) const {
      return dragging() || (inside && std::ranges::find(held, Game) == held.end());
    }
    bool route(unsigned button, bool down, bool inside) {
      auto& owner = held[button];
      if (down && (owner == Idle || owner == Cancelled)) {
        owner = over(inside) ? Panel : Game;
        if (!button) cancelled = false;
      }
      bool consume = owner == Panel || owner == Cancelled;
      if (!down) owner = Idle;
      return consume;
    }
    void cancel() {
      for (auto& owner : held) {
        if (owner == Panel) owner = Cancelled;
        else if (owner == Game) owner = Idle;
      }
      cancelled = true;
    }
  };

  // Hit test only completed windows from the previous frame. No Lua references
  // or game objects cross the handoff to the graphics device.
  struct Frame {
    Pointer pointer;
    std::vector<Rect> visible, pending;
    bool inWindow{};
    bool hit(float x, float y) const {
      return std::ranges::any_of(visible, [=](auto r) { return r.contains(x, y); });
    }
    void start() {
      pending.clear();
      ImGui::NewFrame();
    }
    void finish(bool focused) {
      auto& io = ImGui::GetIO();
      // The game's software cursor is already in the framebuffer below us.
      // Draw on top of the current panels, independent of who owns a press.
      io.MouseDrawCursor = focused && !pending.empty() && ImGui::IsMousePosValid() &&
          (pointer.dragging() || std::ranges::any_of(pending, [&](auto r) {
            return r.contains(io.MousePos.x, io.MousePos.y);
          }));
      ImGui::Render();
      visible.swap(pending);
    }
  };

  // Only the synchronous on_ui dispatch owns the UI. A reentrant action, even
  // in the same VM, temporarily masks its caller's access.
  struct Dispatch {
    lua_State* vm{};
    const char* package{};
    Frame* frame{};
  };
  inline thread_local Dispatch active;

  int window(lua_State*);
  int id(lua_State*);
  int text(lua_State*);
  int same_line(lua_State*);
  int separator(lua_State*);
  int drag_int(lua_State*);
  int drag_float(lua_State*);
  int button(lua_State*);
  int checkbox(lua_State*);
}
