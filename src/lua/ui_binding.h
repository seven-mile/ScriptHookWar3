#pragma once
#include "lua/api.h"
#include "ui/frame.h"

namespace ui::lua {
  // Only the synchronous on_ui dispatch owns the UI. A reentrant action, even
  // in the same VM, temporarily masks its caller's access.
  struct Dispatch {
    lua_State* vm{};
    const char* package{};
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
