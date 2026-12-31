#pragma once
#include "ui/frame.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <charconv>

namespace ui {
  // The low byte is a Windows virtual key. Only explicit shortcuts intercept
  // key presses outside a text field. Leave Alt combinations to Windows.
  struct Keyboard {
    static constexpr unsigned shift = 256, ctrl = 512;
    static unsigned chord(std::string_view name) {
      unsigned mods = 0;
      if (name.starts_with("Ctrl+")) { mods |= ctrl; name.remove_prefix(5); }
      if (name.starts_with("Shift+")) { mods |= shift; name.remove_prefix(6); }
      if (name == "Grave") return mods | VK_OEM_3;
      if (name == "Escape") return mods | VK_ESCAPE;
      if (name.size() == 1 && (mods & ctrl) && name[0] >= 'A' && name[0] <= 'Z')
        return mods | name[0];
      if (name.starts_with("F")) {
        unsigned n{};
        auto end = name.data() + name.size();
        auto result = std::from_chars(name.data() + 1, end, n);
        if (result.ptr == end && n >= 1 && n <= 12) return mods | (VK_F1 + n - 1);
      }
      return 0;
    }

    enum Owner : unsigned char { Idle, Game, Editor, Shortcut };
    std::array<Owner, 256> owners{};
    void reset() {
      owners.fill(Idle);
      ImGui::GetIO().ClearInputKeys();
    }

    bool key(Frame& frame, UINT msg, WPARAM key, LPARAM lp) {
      auto& io = ImGui::GetIO();
      const bool capture = frame.modal() || frame.editing;
      if (msg == WM_KILLFOCUS || msg == WM_CANCELMODE) {
        reset();
        frame.editing = false;
        frame.blur = true;
        return false;
      }
      if (msg >= WM_XBUTTONDOWN && msg <= WM_XBUTTONDBLCLK) {
        auto& slot = owners[GET_XBUTTON_WPARAM(key) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2];
        if (msg != WM_XBUTTONUP) slot = frame.modal() ? Editor : Game;
        const bool consume = slot == Editor;
        if (msg == WM_XBUTTONUP) slot = Idle;
        return consume;
      }
      if (msg == WM_CHAR) {
        const auto vk = MapVirtualKeyW((lp >> 16) & 255, MAPVK_VSC_TO_VK);
        if (vk < owners.size() && owners[vk] == Shortcut) return true;
        if (capture && key >= 32) io.AddInputCharacterUTF16(ImWchar16(key));
        return capture;
      }
      if (key >= owners.size()) return false;
      const bool system = msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP;
      if (system && (key != VK_F10 || (lp & (1u << 29)))) return false;
      if (!system && msg != WM_KEYDOWN && msg != WM_KEYUP) return false;
      const bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
      auto& slot = owners[key];
      if (down && slot == Idle) {
        unsigned mods = (owners[VK_SHIFT] ? shift : 0) | (owners[VK_CONTROL] ? ctrl : 0);
        // While typing, leave editing shortcuts to the focused field.
        bool allow = !frame.editing || frame.modal() || key == VK_OEM_3 || (key >= VK_F1 && key <= VK_F12);
        const bool bound = allow && !(lp & (1u << 30)) && frame.press(unsigned(key) | mods);
        slot = bound ? Shortcut : capture ? Editor : Game;
      }
      const auto owner = slot;
      if (!down) slot = Idle;
      if (owner == Shortcut) return true;
      // A modifier can be released after the field lost focus. ImGui
      // must still receive its release before the next editor opens.
      if (owner == Editor && !capture && down) return true;
      if (owner != Editor) return down && capture;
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
        case 'A': case 'C': case 'V': case 'X': case 'Z': case 'Y': code = ImGuiKey(ImGuiKey_A + key - 'A'); break;
      }
      if (code != ImGuiKey_None && (capture || key == VK_SHIFT || key == VK_CONTROL))
        io.AddKeyEvent(code, down);
      return true;
    }
  };
}
