#pragma once
#include <windows.h>
#include <array>
#include <imgui.h>

namespace ui {
  // Each key-up follows its original key-down across the modal boundary.
  // Preserve OS shortcuts such as Alt+Tab and Alt+F4.
  struct ConsoleInput {
    enum Owner : unsigned char { Idle, Game, Prompt, Toggle };
    std::array<Owner, 256> owners{};
    bool enabled{}, open{}, focus{};

    void reset() {
      owners.fill(Idle);
      focus = open;
      ImGui::GetIO().ClearInputKeys();
    }

    bool key(UINT msg, WPARAM key, LPARAM lp) {
      if (!enabled) return false;
      auto& io = ImGui::GetIO();
      if (msg == WM_KILLFOCUS || msg == WM_CANCELMODE) {
        reset();
        return false;
      }
      if (msg >= WM_XBUTTONDOWN && msg <= WM_XBUTTONDBLCLK) {
        auto& slot = owners[GET_XBUTTON_WPARAM(key) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2];
        if (msg != WM_XBUTTONUP) slot = open ? Prompt : Game;
        const bool consume = slot == Prompt;
        if (msg == WM_XBUTTONUP) slot = Idle;
        return consume;
      }
      if (msg == WM_CHAR) {
        if (owners[VK_OEM_3] == Toggle && (key == '~' || key == 96)) return true;
        if (open && key >= 32) io.AddInputCharacterUTF16(ImWchar16(key));
        return open;
      }
      if (key >= owners.size()) return false;
      const bool system = msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP;
      if (system && (key != VK_F10 || (lp & (1u << 29)))) return false;
      if (!system && msg != WM_KEYDOWN && msg != WM_KEYUP) return false;
      const bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
      auto& slot = owners[key];
      if (down && slot == Idle) {
        const bool toggle = key == VK_OEM_3 && owners[VK_SHIFT] != Idle && !(lp & (1u << 30));
        slot = toggle ? Toggle : open ? Prompt : Game;
        if (toggle || (open && key == VK_ESCAPE)) {
          open = !open;
          focus = true;
          // Discard unprocessed events before handing focus to another editor.
          io.ClearEventsQueue();
          io.ClearInputKeys();
        }
      }
      const auto owner = slot;
      if (!down) slot = Idle;
      if (owner == Toggle || (owner == Prompt && !open)) return true;
      if (owner != Prompt) return down && open;
      ImGuiKey code = ImGuiKey_None;
      switch (key) {
        case VK_TAB: code = ImGuiKey_Tab; break;
        case VK_RETURN: code = ImGuiKey_Enter; break;
        case VK_BACK: code = ImGuiKey_Backspace; break;
        case VK_DELETE: code = ImGuiKey_Delete; break;
        case VK_LEFT: code = ImGuiKey_LeftArrow; break;
        case VK_RIGHT: code = ImGuiKey_RightArrow; break;
        case VK_UP: code = ImGuiKey_UpArrow; break;
        case VK_DOWN: code = ImGuiKey_DownArrow; break;
        case VK_HOME: code = ImGuiKey_Home; break;
        case VK_END: code = ImGuiKey_End; break;
        case VK_CONTROL: code = ImGuiMod_Ctrl; break;
        case VK_SHIFT: code = ImGuiMod_Shift; break;
        case 'A': case 'C': case 'V': case 'X': code = ImGuiKey(ImGuiKey_A + key - 'A'); break;
      }
      if (code != ImGuiKey_None) io.AddKeyEvent(code, down);
      return true;
    }
  };
}
