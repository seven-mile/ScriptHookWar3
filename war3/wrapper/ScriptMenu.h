#pragma once
#include "JassDialog.h"

struct ScriptMenu
{
  using str_t = std::string const&;
  using cbt_t = std::function<void()> const&;
  using pred_t = std::function<bool()> const&;
  ScriptMenu& Clear();
  ScriptMenu& AddActionButton(str_t text, cbt_t clickEvent, pred_t shouldPresent = [](){ return true; });
  ScriptMenu& AddSwitchButton(str_t onText, str_t offText,
    cbt_t onEvent, cbt_t offEvent, pred_t shouldPresent = [](){ return true; }, bool init = false);
  ScriptMenu& AddSwitchButtonWithState(str_t onText, str_t offText,
    cbt_t onEvent, cbt_t offEvent, pred_t getState, pred_t shouldPresent = [](){ return true; });
  ScriptMenu& AddSubMenuButton(str_t text, ScriptMenu& subMenu, pred_t shouldPresent = [](){ return true; });
  ScriptMenu& Rebuild();
  ScriptMenu const& Display(JassPlayer ply = JassPlayer::LocalPlayer()) const;
  ScriptMenu& SetText(str_t text);

private:
  JassDialog dialog = JassDialog::Create();
  struct ButtonCtx {
    std::string text;
    std::function<void()> clickEvent;
    std::function<bool()> shouldPresent;
  };
  struct SwitchCtx : ButtonCtx {
    bool state;
  };
  struct SubMenuCtx : ButtonCtx {
    JassDialog dialog;
  };
  std::vector<ButtonCtx*> list;
};

/// <summary>
/// React-style virtual menu abstraction, rebuild every time when displayed
/// Record last dialog instance to free memory when rebuild
/// </summary>

// just a common base class
struct ButtonUserDataBase {
  virtual ~ButtonUserDataBase() = 0;
};

struct ButtonDescriptor {
  std::function<std::string()> text;
  std::function<void()> clickEvent;
  std::function<bool()> shouldPresent = [](){ return true; };
  std::unique_ptr<ButtonUserDataBase> userData;

  static ButtonDescriptor Action(
    std::string const &text, std::function<void()> clickEvent,
    std::function<bool()> shouldPresent = [](){ return true; }
  ) {
    return {
      .text = [text]() { return text; },
      .clickEvent = clickEvent,
      .shouldPresent = shouldPresent,
    };
  }

  static ButtonDescriptor Switch(
    std::string const &onText, std::string const &offText,
    std::function<void()> const &onEvent,
    std::function<void()> const &offEvent,
    std::function<bool()> const &shouldPresent = [](){ return true; }
  ) {
    struct SwitchState : ButtonUserDataBase {
      bool state;
    };
    auto userData = std::make_unique<SwitchState>();
    
    return {
      .text = [&state = userData->state, onText, offText]() {
        return state ? onText : offText;
      },
      .clickEvent = [&state = userData->state, onEvent, offEvent]() {
        (state ? onEvent : offEvent)();
        state = !state;
      },
      .shouldPresent = shouldPresent,
      .userData = std::move(userData),
    };
  }
};


struct VirtualMenu {

  // dialog primitives
  VirtualMenu& Display(JassPlayer ply = JassPlayer::LocalPlayer());
  
  std::string title;
  std::vector<ButtonDescriptor> list;

  // compatible interfaces


private:
  // not to be used, only for destroying recording
  JassDialog last_dlg;
};
