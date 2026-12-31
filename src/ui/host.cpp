#include "ui/host.h"
#include "ui/frame.h"
#include "ui/console_input.h"
#include <chrono>
#include <filesystem>
#include <cfloat>
#include <cstdio>
#include <commctrl.h>
#include <windowsx.h>
#pragma comment(lib, "comctl32.lib")

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace ui {
  namespace {
    using Clock = std::chrono::steady_clock;
    LRESULT CALLBACK input(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

    struct Preferences {
      float zoom = 1;
      float fontSize = 16;
    };

    Preferences preferences() {
      wchar_t path[MAX_PATH];
      auto n = GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), path, MAX_PATH);
      if (!n || n >= MAX_PATH) return {};
      std::filesystem::path ini(path);
      ini.replace_extension(L".ini");
      const auto pct = GetPrivateProfileIntW(L"UI", L"Scale", 100, ini.c_str());
      const auto size = GetPrivateProfileIntW(L"UI", L"FontSize", 16, ini.c_str());
      return {pct >= 75 && pct <= 300 ? pct / 100.f : 1.f, size >= 12 && size <= 24 ? float(size) : 16.f};
    }

    unsigned windowDpi(HWND window) {
      // Use the DPI visible to the game, never change its awareness or
      // multiply by the monitor scale again for a virtualized window.
      using GetDpi = UINT (WINAPI*)(HWND);
      static auto get = reinterpret_cast<GetDpi>(GetProcAddress(GetModuleHandleW(L"user32"), "GetDpiForWindow"));
      return get ? get(window) : 96;
    }

    void loadFont(ImFontAtlas& fonts, float size) {
      wchar_t path[MAX_PATH];
      const auto n = GetWindowsDirectoryW(path, MAX_PATH);
      if (!n || n >= MAX_PATH) return;
      for (auto file : {L"msyh.ttc", L"msjh.ttc", L"simsun.ttc", L"segoeui.ttf"}) {
        auto name = std::filesystem::path(path) / L"Fonts" / file;
        FILE* f{};
        if (_wfopen_s(&f, name.c_str(), L"rb")) continue;
        fseek(f, 0, SEEK_END);
        const auto length = ftell(f);
        rewind(f);
        // Dynamic glyph loading needs the font bytes for the atlas lifetime.
        void* bytes = length > 0 ? ImGui::MemAlloc(length) : nullptr;
        bool ok = bytes && fread(bytes, 1, length, f) == size_t(length);
        fclose(f);
        if (!ok) {
          if (bytes) ImGui::MemFree(bytes);
          continue;
        }
        fonts.AddFontFromMemoryTTF(bytes, length, size);
        return;
      }
    }

    // The editor and recall history live for one UI host (one World).
    struct Console : ConsoleInput {
      bool drawn{};
      char line[2048]{};
      std::vector<std::string> history;
      int index{};
      std::string suggestion, draft;

      static int recall(ImGuiInputTextCallbackData* data) {
        auto& c = *static_cast<Console*>(data->UserData);
        if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
          if (data->CursorPos == data->BufTextLen && c.suggestion.starts_with(data->Buf))
            data->InsertChars(data->CursorPos,c.suggestion.c_str() + data->BufTextLen);
          return 0;
        }
        if (c.index == int(c.history.size())) c.draft.assign(data->Buf, data->BufTextLen);
        c.index = std::clamp(c.index + (data->EventKey == ImGuiKey_UpArrow ? -1 : 1), 0, int(c.history.size()));
        data->DeleteChars(0,data->BufTextLen);
        const auto& text = c.index == int(c.history.size()) ? c.draft : c.history[c.index];
        data->InsertChars(0, text.c_str());
        return 0;
      }
    };

    struct Host {
      Frame frame;
      Console console;
      HWND window{};
      void* device{}; // Compare only. The caller supplies a live pointer at each submission.
      Preferences prefs = preferences();
      SIZE pixels{};
      Metrics metrics{1};
      Clock::time_point previous{};
      bool ownsCapture{}, submitted{}, busy{}, stopping{}, lostWindow{};

      void cancel() {
        auto& mouse = frame.pointer;
        for (unsigned i = 0; i < mouse.held.size(); ++i)
          if (mouse.held[i] == Pointer::Panel) ImGui::GetIO().AddMouseButtonEvent(i, false);
        mouse.cancel();
        releaseCapture();
      }

      void releaseCapture() {
        if (ownsCapture && GetCapture() == window) {
          ownsCapture = false;
          ReleaseCapture();
        }
        ownsCapture = false;
      }

      void detach() {
        if (window) {
          cancel();
          RemoveWindowSubclass(window, input, 1);
        }
        window = nullptr;
        device = nullptr;
        submitted = false;
        frame.visible.clear();
        if (ImGui::GetCurrentContext()) {
          for (auto* tex : ImGui::GetPlatformIO().Textures) {
            if (auto id = tex->GetTexID()) {
              reinterpret_cast<IUnknown*>(uintptr_t(id))->Release();
              tex->SetTexID(ImTextureID_Invalid);
              tex->SetStatus(ImTextureStatus_Destroyed);
            }
          }
          auto& io = ImGui::GetIO();
          console.reset();
          io.ClearEventsQueue();
          io.ClearInputMouse();
        }
      }

      bool prepare(const Graphics& graphics, void* d) {
        HWND target = d ? graphics.window(d) : nullptr;
        if (target && target == window && d == device) return true;
        detach();
        if (!target || GetWindowThreadProcessId(target, nullptr) != GetCurrentThreadId()) return false;
        if (!ImGui::GetCurrentContext()) {
          ImGui::CreateContext();
          auto& io = ImGui::GetIO();
          io.IniFilename = io.LogFilename = nullptr;
          io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures;
          loadFont(*io.Fonts, prefs.fontSize);
          if (io.Fonts->Fonts.empty()) {
            ImFontConfig config;
            config.SizePixels = prefs.fontSize;
            io.Fonts->AddFontDefaultVector(&config);
          }
        }
        if (!SetWindowSubclass(target, input, 1, 0)) {
          detach();
          return false;
        }
        window = target;
        device = d;
        return true;
      }
    };

    // A different render thread sees no host, so it cannot race NewFrame or
    // borrow another thread's ImDrawData. No UI is created for non-UI mods.
    thread_local Host* host{};

    // A native callback may reset the session or destroy its window while
    // dispatching Lua. Finish the frame before destroying ImGui or the atlas.
    struct Busy {
      Host& h;
      explicit Busy(Host& h) : h(h) { h.busy = true; }
      ~Busy() {
        if (h.lostWindow) {
          h.detach();
          h.lostWindow = false;
        }
        h.busy = false;
        if (h.stopping) stop();
      }
    };

    LRESULT CALLBACK input(HWND window, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
      auto* h = host;
      if (!h || window != h->window) return DefSubclassProc(window, msg, wp, lp);
      auto& mouse = h->frame.pointer;
      auto& io = ImGui::GetIO();
      const bool wasOpen = h->console.open;
      if (h->console.key(msg, wp, lp)) {
        if (wasOpen != h->console.open) {
          // Never orphan a drag that already belongs to the game.
          auto held = mouse.held;
          h->cancel();
          for (unsigned i = 0; i < held.size(); ++i)
            if (held[i] == Pointer::Game) mouse.held[i] = Pointer::Game;
        }
        return msg >= WM_XBUTTONDOWN && msg <= WM_XBUTTONDBLCLK ? TRUE : 0;
      }
      if (msg == WM_NCDESTROY) {
        if (h->busy) {
          h->lostWindow = true;
          h->cancel();
          RemoveWindowSubclass(window, input, 1);
          h->window = nullptr;
        } else h->detach();
      } else if (msg == WM_SETFOCUS) {
        io.AddFocusEvent(true);
      } else if (msg == WM_KILLFOCUS || msg == WM_CAPTURECHANGED || msg == WM_CANCELMODE) {
        if (msg == WM_KILLFOCUS) io.AddFocusEvent(false);
        if (msg == WM_CAPTURECHANGED) h->ownsCapture = false;
        if (mouse.dragging() || msg == WM_KILLFOCUS) h->cancel();
      } else if ((msg >= WM_MOUSEMOVE && msg <= WM_MOUSEWHEEL) || msg == WM_MOUSEHWHEEL) {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        bool wheel = msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL;
        if (wheel) ScreenToClient(window, &pt);
        const auto pos = h->metrics.logical(float(pt.x), float(pt.y));
        bool hit = h->console.open || h->frame.hit(pos.x, pos.y);
        io.AddMousePosEvent(pos.x, pos.y);
        if (wheel) {
          if (h->console.open || mouse.over(hit)) {
            float step = float(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA;
            io.AddMouseWheelEvent(msg == WM_MOUSEHWHEEL ? -step : 0, msg == WM_MOUSEWHEEL ? step : 0);
            return 0;
          }
        } else if (msg == WM_MOUSEMOVE) {
          if (h->console.open || mouse.dragging()) return 0;
        } else {
          // WM_LBUTTONDOWN through WM_MBUTTONDBLCLK are triples: down, up, double.
          unsigned button = (msg - WM_LBUTTONDOWN) / 3;
          bool down = (msg - WM_LBUTTONDOWN) % 3 != 1;
          if (down && h->console.open && mouse.held[button] == Pointer::Idle)
            mouse.held[button] = Pointer::Panel;
          if (mouse.route(button, down, hit)) {
            io.AddMouseButtonEvent(button, down);
            if (down && !GetCapture()) {
              SetCapture(window);
              h->ownsCapture = GetCapture() == window;
            }
            if (!mouse.dragging()) h->releaseCapture();
            return 0;
          }
        }
      }
      return DefSubclassProc(window, msg, wp, lp);
    }
  }

  int console(lua_State* L) {
    if (!host || active.vm != L || !active.frame) return luaL_error(L, "on_ui required");
    auto& c = host->console;
    if (active.frame->inWindow || c.drawn) return luaL_error(L, "call ui.console once outside windows");
    const char* output = luaL_checkstring(L, 1);
    const char* hint = luaL_optstring(L, 3, "");
    c.suggestion = luaL_optstring(L, 2, "");
    c.enabled = c.drawn = true;
    if (!c.open) return 0;
    auto size = ImGui::GetIO().DisplaySize;
    size.y *= .45f;
    ImGui::SetNextWindowPos({0,0});
    ImGui::SetNextWindowSize(size);

    ImGui::Begin("Lua Console", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove);
    ImGui::BeginChild("log", {0, -ImGui::GetFrameHeightWithSpacing()}, 0, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::TextUnformatted(output);
    if (*hint) ImGui::TextUnformatted(hint);
    if (c.focus) ImGui::SetScrollHereY(1);
    ImGui::EndChild();
    if (c.focus) ImGui::SetKeyboardFocusHere();
    c.focus = false;
    ImGui::SetNextItemWidth(-1);
    bool sent = ImGui::InputText("##prompt", c.line, sizeof(c.line),
        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCompletion | ImGuiInputTextFlags_CallbackHistory, Console::recall, &c);
    ImGui::End();
    active.frame->pending.push_back({{0,0},size});
    if (!sent) {
      lua_pushnil(L);
      lua_pushstring(L, c.line);
      return 2;
    }
    c.focus = true;
    if (!*c.line) { lua_pushnil(L); lua_pushliteral(L, ""); return 2; }
    if (c.history.size() >= 64) c.history.erase(c.history.begin());
    c.history.emplace_back(c.line);
    c.index = int(c.history.size());
    lua_pushstring(L, c.line);
    c.line[0] = 0;
    return 1;
  }

  void start() {
    if (!host) host = new Host;
  }

  void update(void (*dispatch)()) {
    if (!host || !host->window || host->busy) return;
    auto& h = *host;
    RECT rect{};
    if (!GetClientRect(h.window, &rect) || !rect.right || !rect.bottom || IsIconic(h.window)) {
      h.submitted = false;
      return;
    }
    Busy scope(h);
    h.submitted = false;
    auto& io = ImGui::GetIO();
    if (!h.pixels.cx || !h.pixels.cy) return;
    const auto next = Metrics::from({float(rect.right), float(rect.bottom)},
                                    {float(h.pixels.cx), float(h.pixels.cy)}, windowDpi(h.window), h.prefs.zoom);
    if (next.scale != h.metrics.scale) {
      h.cancel();
      io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    }
    h.metrics = next;
    io.DisplaySize = next.display;
    io.DisplayFramebufferScale = next.density;
    auto now = Clock::now();
    io.DeltaTime = std::clamp(std::chrono::duration<float>(now - h.previous).count(), .001f, .1f);
    h.previous = now;
    h.frame.modal = h.console.open;
    h.console.drawn = false;
    h.frame.start();
    active.frame = &h.frame;
    dispatch();
    active = {};
    if (h.console.enabled && !h.console.drawn) {
      // A failed or unloaded UI must not leave the game locked out.
      h.cancel();
      h.console = {};
      h.console.reset();
    }
    h.frame.finish(h.window && GetForegroundWindow() == h.window);
    h.submitted = !h.frame.visible.empty();
  }

  void submit(const Graphics& graphics, void* device) {
    if (!host || host->busy) return;
    auto& h = *host;
    Busy scope(h);
    if (!h.prepare(graphics, device)) return;
    const auto pixels = graphics.target(device);
    if (pixels.cx != h.pixels.cx || pixels.cy != h.pixels.cy) {
      h.pixels = pixels;
      h.submitted = false;
    }
    if (h.submitted && !graphics.draw(device, pixels, ImGui::GetDrawData())) h.detach();
  }

  void stop() {
    if (!host) return;
    if (host->busy) {
      host->stopping = true;
      host->frame.pointer.cancel();
      active = {};
      return;
    }
    auto* old = host;
    host = nullptr;
    old->detach();
    delete old;
    if (ImGui::GetCurrentContext()) ImGui::DestroyContext();
  }
}
