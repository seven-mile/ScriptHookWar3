#define NOMINMAX
#include <windows.h>
#include "lua/ui_binding.h"
#include "ui/keyboard.h"
#include "lua/evaluate.h"
#include <cassert>
#include "unwind.h"
#include <cstdio>

namespace {
  ui::Frame frame;

  lua_State* vm() {
    auto* L = luaL_newstate();
    luaL_openlibs(L);
    const luaL_Reg methods[] = {
      {"shortcut", ui::lua::shortcut}, {"modal", ui::lua::modal}, {"child", ui::lua::child},
      {"input_text", ui::lua::input_text}, {"window", ui::lua::window}, {"text", ui::lua::text}, {"button", ui::lua::button},
      {"same_line", ui::lua::same_line}, {"separator", ui::lua::separator},
      {"drag_int", ui::lua::drag_int}, {"drag_float", ui::lua::drag_float},
      {"id", ui::lua::id}, {"checkbox", ui::lua::checkbox}, {nullptr, nullptr}
    };
    luaL_newlib(L, methods);
    lua_setglobal(L, "ui");
    return L;
  }

  void run(lua_State* L, const char* script, const char* error = nullptr) {
    int result = luaL_dostring(L, script);
    if (error) {
      assert(result != LUA_OK);
      assert(std::string_view(lua_tostring(L, -1)).find(error) != std::string_view::npos);
      lua_pop(L, 1);
    } else if (result != LUA_OK) {
      std::fprintf(stderr, "%s\n", lua_tostring(L, -1));
      std::abort();
    }
    assert(lua_gettop(L) == 0 && !frame.inWindow);
  }

  void coordinates() {
    // A virtualized 96-DPI game and a per-monitor-aware 192-DPI game
    // expose the same logical surface on a 200% desktop.
    const auto legacy = ui::Metrics::from({1280,720}, {1280,720}, 96, 1);
    const auto native = ui::Metrics::from({2560,1440}, {2560,1440}, 192, 1);
    assert(legacy.display.x == native.display.x && legacy.display.y == native.display.y);
    assert(legacy.density.x == 1 && native.density.y == 2);
    const ui::Rect panel{{20,30}, {100,50}};
    for (auto m : {legacy, native}) {
      auto pos = m.logical(20 * m.scale, 30 * m.scale);
      assert(panel.contains(pos.x, pos.y));
      pos = m.logical(120 * m.scale, 30 * m.scale);
      assert(!panel.contains(pos.x, pos.y));
    }
    // Window, logical layout and target can all have different sizes.
    auto zoom = ui::Metrics::from({1200,900}, {1600,900}, 144, 1.25f);
    auto p = zoom.logical(600,450);
    assert(p.x == 320 && p.y == 240);
    assert(p.x * zoom.density.x == 800 && p.y * zoom.density.y == 450);
    assert(ui::Metrics::from({800,600}, {800,600}, 0, 1).scale == 1);
  }

  void input() {
    ui::Pointer m;
    assert(!m.route(0, true, false) && !m.route(2, true, true));
    assert(!m.route(0, false, true) && !m.route(2, false, true));
    assert(m.route(0, true, true) && m.route(1, true, false));
    assert(m.route(0, false, false) && m.dragging());
    m.cancel();
    assert(!m.dragging() && m.route(1, false, false) && m.cancelled);
    assert(!m.route(0, false, true) && !m.route(0, true, false));
    assert(!m.cancelled);
  }
}

int main(int argc, char** argv) {
  assert(argc == 2);
  auto* repl = vm();
  lua_register(repl, "failBinding", unwind::fail);
  lua_register(repl, "evaluate", lua_eval::evaluate);
  lua_pushstring(repl, argv[1]);
  lua_setglobal(repl, "root");
  run(repl, "dofile(root .. '/tests/unit/console.lua')");
  unwind::verify(1);
  lua_close(repl);
  coordinates();
  input();
  ImGui::CreateContext();
  auto& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = {1360, 720};
  unsigned char* pixels;
  int width, height;
  io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
  ui::Keyboard keys;
  frame.bindings.push_back({ui::Keyboard::chord("Shift+Grave"), "test"});
  assert(!keys.key(frame, WM_KEYDOWN, VK_SHIFT, 0));
  assert(keys.key(frame, WM_KEYDOWN, VK_OEM_3, 0));
  assert(frame.bindings.front().pressed);
  frame.bindings.front().pressed = false;
  assert(keys.key(frame, WM_KEYDOWN, VK_OEM_3, 1 << 30));
  assert(!frame.bindings.front().pressed);
  assert(keys.key(frame, WM_KEYUP, VK_OEM_3, 0));
  assert(!keys.key(frame, WM_KILLFOCUS, 0, 0));
  assert(!keys.key(frame, WM_KEYDOWN, VK_OEM_3, 0));
  frame.editing = true;
  assert(!keys.key(frame, WM_SYSKEYDOWN, VK_F4, 1 << 29));
  assert(keys.key(frame, WM_SYSKEYDOWN, VK_F10, 0));
  assert(keys.key(frame, WM_SYSKEYUP, VK_F10, 0));
  assert(!keys.key(frame, WM_KILLFOCUS, 0, 0) && !frame.editing);
  auto* a = vm();
  auto* b = vm();
  const char* panel = R"(ui.window("Same", function()
    for i = 1, 2 do
      ui.id(i, function()
        if ui.button("Upgrade") then clicked = i end
      end)
    end
    local changed, value = ui.checkbox("Enabled", enabled or false)
    if changed then enabled = value end
  end, {x=left, y=80, width=360, height=190}))";
  run(a, "left=32");
  run(b, "left=404");
  ui::currentFrame = &frame;
  run(a, panel, "requires on_ui");
  auto draw = [&](bool focused = true) {
    frame.start();
    ui::lua::active = {a, "alpha"};
    run(a, panel);
    ui::lua::active = {b, "beta"};
    run(b, panel);
    ui::lua::active = {};
    frame.finish(focused);
    assert(frame.visible.size() == 2 && ImGui::GetDrawData()->TotalIdxCount > 0);
  };
  draw();
  run(a, "left=500"); // First use only. Do not reposition a live panel.
  io.AddMousePosEvent(70, 130);
  draw(false);
  assert(!io.MouseDrawCursor);
  int withoutCursor = ImGui::GetDrawData()->TotalVtxCount;
  draw();
  assert(io.MouseDrawCursor && ImGui::GetDrawData()->TotalVtxCount > withoutCursor);
  io.AddMousePosEvent(900, 400);
  draw();
  assert(!io.MouseDrawCursor);
  assert(frame.pointer.route(0, true, true));
  draw();
  assert(io.MouseDrawCursor);
  assert(frame.pointer.route(0, false, false));
  draw();
  assert(!io.MouseDrawCursor);

  auto click = [&](int window, int row) {
    const auto rect = frame.visible.at(window);
    float y = rect.pos.y + ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y +
      row * ImGui::GetFrameHeightWithSpacing() + 5;
    float x = rect.pos.x + 14;
    assert(frame.hit(x, y));
    io.AddMousePosEvent(x, y);
    draw();
    io.AddMouseButtonEvent(0, true);
    draw();
    io.AddMouseButtonEvent(0, false);
    draw();
  };
  click(0, 1);
  click(1, 0);
  click(1, 2);
  run(a, "assert(clicked == 2 and not enabled)");
  run(b, "assert(clicked == 1 and enabled)");
  auto values = [&] {
    frame.start();
    ui::lua::active = {a, "alpha"};
    run(a, R"(ui.window("Numbers", function()
        local changed, value = ui.drag_int("Count", count or 7, 1, 0, 10)
        assert(math.type(value) == "integer")
        count = value
        local set, x = ui.drag_float("Range", range or 1.12345678, 0.1, 0, 3)
        range = x
        ui.separator()
        ui.text("A")
        ui.same_line()
        ui.text("B")
      end, {x=40, y=40, width=360, height=190}))");
    ui::lua::active = {};
    frame.finish(true);
  };
  auto drag = [&](int row) {
    io.AddMousePosEvent(80, 40 + ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y +
                                 row * ImGui::GetFrameHeightWithSpacing() + 5);
    values();
    io.AddMouseButtonEvent(0, true);
    values();
    io.AddMousePosEvent(180, io.MousePos.y);
    values();
    io.AddMouseButtonEvent(0, false);
    values();
  };
  values();
  drag(0);
  run(a, "assert(count == 10 and range == 1.12345678)");
  drag(1);
  run(a, "assert(range == 3)");
  frame.start();
  ui::lua::active = {a, "alpha"};
  run(a, "ui.drag_int('bad', 0)", "expected ui.window");
  run(a, "ui.window('bad', function() ui.drag_int('x', 2^32) end)", "signed 32-bit");
  run(a, "ui.window('bad', function() ui.drag_float('x', 0/0) end)", "finite");
  run(a, "ui.window('bad', function() ui.drag_int('x', 1, 0) end)", "positive");
  run(a, "ui.window('bad', function() ui.drag_float('x', 1, 1, 4, 3) end)", "above");
  run(b, panel, "requires on_ui");
  run(a, "ui.window('bad', function() end, {x=1,y=1,width=0,height=4})", "positive size");
  run(a, "ui.window('###', function()end)", "expected 1..256");
  run(a, "ui.window('bad', function() ui.button('###') end)", "expected 1..256");
  run(a, "ui.window('bad', function() ui.id(1, function() error('scope') end) end)", "scope");
  run(a, "ui.window('bad', function() ui.window('again', function()end) end)", "nested ui.window");
  run(a, "ui.text('x')", "expected ui.window");
  lua_sethook(a, [](lua_State* L, lua_Debug*) { luaL_error(L, "limit"); }, LUA_MASKCOUNT, 1000);
  run(a, "ui.window('bad', function() while true do end end)", "limit");
  lua_sethook(a, nullptr, 0, 0);
  ui::lua::active = {b, "beta"};
  run(b, panel);
  ui::lua::active = {};
  frame.finish(true);
  assert(frame.visible.size() == 1);
  draw();
  // One complete frame of requests determines the next frame's owner.
  auto compete = [&](const char* first, const char* second, const char* error = nullptr) {
    frame.start();
    ui::lua::active = {a, "alpha"};
    run(a, first, error);
    ui::lua::active = {b, "beta"};
    run(b, second);
    ui::lua::active = {};
    frame.finish(true);
  };
  const char* bind = "won=ui.shortcut('F2')";
  const char* request = "ui.modal('shared', function() hits=(hits or 0)+1 end)";
  compete(bind, bind);
  assert(frame.press(VK_F2));
  compete(bind, bind);
  run(a, "assert(won)");
  run(b, "assert(not won)");
  compete(request, request);
  assert(frame.owner == "alpha" && frame.visible.empty());
  compete(request, request);
  run(a, "assert(hits==1)");
  run(b, "assert(hits==nil)");
  compete("ui.modal('shared', function() ui.child('out', function() error('oops') end) end)",
          request, "oops");
  assert(!frame.modal());
  compete(bind, request);
  compete(bind, request);
  assert(frame.owner == "beta" && !frame.press(VK_F2));
  run(b, "assert(hits==1)");
  compete("", "");
  assert(!frame.modal());
  compete("ui.window('bad',function() ui.input_text('bad','x\\0') end)", "", "without NUL");
  lua_close(a);
  lua_close(b);
  ImGui::DestroyContext();
  std::puts("UI ownership, IDs, controls and protected scopes passed");
}
