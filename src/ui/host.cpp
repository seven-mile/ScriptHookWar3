#include "ui/host.h"
#include "ui/frame.h"
#include <chrono>
#include <commctrl.h>
#include <windowsx.h>
#pragma comment(lib, "comctl32.lib")

namespace ui {
  namespace {
    using Clock = std::chrono::steady_clock;
    LRESULT CALLBACK input(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

    struct Host {
      Frame frame;
      HWND window{};
      void* device{}; // Compare only. The caller supplies a live pointer at each submission.
      IUnknown* atlas{};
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
        if (atlas) {
          ImGui::GetIO().Fonts->SetTexID(0);
          atlas->Release();
        }
        atlas = nullptr;
        window = nullptr;
        device = nullptr;
        submitted = false;
        frame.visible.clear();
        if (ImGui::GetCurrentContext()) {
          auto& io = ImGui::GetIO();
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
          io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
        }
        atlas = graphics.upload(d);
        if (!atlas) return false;
        if (!SetWindowSubclass(target, input, 1, 0)) {
          detach();
          return false;
        }
        window = target;
        device = d;
        ImGui::GetIO().Fonts->SetTexID(ImTextureID(uintptr_t(atlas)));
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
        bool hit = h->frame.hit(float(pt.x), float(pt.y));
        io.AddMousePosEvent(float(pt.x), float(pt.y));
        if (wheel) {
          if (mouse.over(hit)) {
            float step = float(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA;
            io.AddMouseWheelEvent(msg == WM_MOUSEHWHEEL ? -step : 0, msg == WM_MOUSEWHEEL ? step : 0);
            return 0;
          }
        } else if (msg == WM_MOUSEMOVE) {
          if (mouse.dragging()) return 0;
        } else {
          // WM_LBUTTONDOWN through WM_MBUTTONDBLCLK are triples: down, up, double.
          unsigned button = (msg - WM_LBUTTONDOWN) / 3;
          bool down = (msg - WM_LBUTTONDOWN) % 3 != 1;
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
    io.DisplaySize = {float(rect.right), float(rect.bottom)};
    auto now = Clock::now();
    io.DeltaTime = std::clamp(std::chrono::duration<float>(now - h.previous).count(), .001f, .1f);
    h.previous = now;
    h.frame.start();
    active.frame = &h.frame;
    dispatch();
    active = {};
    h.frame.finish(h.window && GetForegroundWindow() == h.window);
    h.submitted = !h.frame.visible.empty();
  }

  void submit(const Graphics& graphics, void* device) {
    if (!host || host->busy) return;
    auto& h = *host;
    Busy scope(h);
    if (h.prepare(graphics, device) && h.submitted &&
        !graphics.draw(device, h.atlas, ImGui::GetDrawData())) h.detach();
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
