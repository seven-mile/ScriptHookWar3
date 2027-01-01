#pragma once
#include "lua/api.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace ui {
  // Windows messages use client coordinates. ImGui uses logical units.
  // Only the renderer and the font rasterizer need the target pixel density.
  struct Metrics {
    float scale;
    ImVec2 display, density;

    static Metrics from(ImVec2 client, ImVec2 target, unsigned dpi, float zoom) {
      const float scale = (dpi ? dpi : 96) / 96.f * zoom;
      const ImVec2 size{client.x / scale, client.y / scale};
      return {scale, size, {target.x / size.x, target.y / size.y}};
    }
    ImVec2 logical(float x, float y) const { return {x / scale, y / scale}; }
  };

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
    // Route messages against a complete frame. Never call Lua from the window procedure.
    struct Shortcut {
      unsigned chord;
      std::string package;
      bool pressed{};
    };
    std::vector<Shortcut> bindings, requests;
    std::string owner, nextOwner, title, nextTitle;
    bool inWindow{}, editing{}, nextEditing{}, blur{};
    bool modal() const { return !owner.empty(); }
    bool press(unsigned chord) {
      for (auto& b : bindings) {
        if (b.chord != chord || (modal() && b.package != owner)) continue;
        b.pressed = true;
        return true;
      }
      return false;
    }
    bool hit(float x, float y) const {
      return std::ranges::any_of(visible, [=](auto r) { return r.contains(x, y); });
    }
    void start();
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
      bindings.swap(requests);
      owner.swap(nextOwner);
      title.swap(nextTitle);
      editing = nextEditing;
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

  int input_text(lua_State*);
  int shortcut(lua_State*);
  int modal(lua_State*);
  int display_size(lua_State*);
  int child(lua_State*);
  int scroll_to_bottom(lua_State*);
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
