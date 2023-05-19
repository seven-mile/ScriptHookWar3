#include "../../pch.h"

#include "ScriptMenu.h"

ScriptMenu &ScriptMenu::Clear() {
  for (auto z : list)
    delete z;
  list.clear();
  return *this;
}

ScriptMenu const &ScriptMenu::Display(JassPlayer ply) const {
  dialog.Display(ply);
  return *this;
}

ScriptMenu& ScriptMenu::AddActionButton(str_t text, cbt_t clickEvent, pred_t shouldPresent)
{
  list.emplace_back(new ButtonCtx {text, clickEvent, shouldPresent });
  if (shouldPresent())
    dialog.AddButton(text, clickEvent);

  return *this;
}

ScriptMenu& ScriptMenu::AddSwitchButton(
  str_t onText, str_t offText,
  cbt_t onEvent, cbt_t offEvent, pred_t shouldPresent, bool init)
{
  auto ctx = new SwitchCtx{ offText, nullptr, shouldPresent, init };
  auto func = [=, this](){
    if (ctx->state) {
      // turn off
      ctx->text = offText;
      ctx->state = false;
    } else {
      // turn on
      ctx->text = onText;
      ctx->state = true;
    }
    // update the dialog
    this->Rebuild();

    // call
    if (ctx->state) offEvent();
    else onEvent();
  };
  ctx->clickEvent = func;
  list.emplace_back(ctx);
  if (ctx->shouldPresent())
    if (init)
      dialog.AddButton(onText, func);
    else
      dialog.AddButton(offText, func);

  return *this;
}

ScriptMenu &ScriptMenu::AddSwitchButtonWithState(
  str_t onText, str_t offText,
  cbt_t onEvent, cbt_t offEvent,
  pred_t getState,
  pred_t shouldPresent
) {
  MessageBoxA(NULL, "Not implemented", "ScriptHookWar3", MB_ICONWARNING);

  return *this;
}

ScriptMenu& ScriptMenu::AddSubMenuButton(str_t text, ScriptMenu& subMenu, pred_t shouldPresent)
{
  auto ctx = new SubMenuCtx{ text, nullptr, shouldPresent, subMenu.dialog };
  auto func = [this, ctx]() { ctx->dialog.Display(); };
  ctx->clickEvent = func;
  list.emplace_back(ctx);
  dialog.AddButton(text, func);

  return *this;
}

ScriptMenu &ScriptMenu::SetText(str_t text) {
  dialog.SetText(text);
  return *this;
}

ScriptMenu &ScriptMenu::Rebuild() {
  // clear all
  dialog.Clear();
  // now ctx is updated, rebuild all buttons
  for (auto ptr : list) {
    if (ptr->shouldPresent())
      dialog.AddButton(ptr->text, ptr->clickEvent);
  }
  return *this;
}

VirtualMenu &VirtualMenu::Display(JassPlayer ply) {
  if (last_dlg.handle)
    last_dlg.Destroy();
  
  auto cur_dlg = JassDialog::Create();
  
  cur_dlg.SetText(title);
  for (auto &desc : list) {
    if (!desc.shouldPresent()) continue;
    cur_dlg.AddButton(desc.text(), desc.clickEvent);
  }

  cur_dlg.Display(ply);
  last_dlg.handle = cur_dlg.handle;
  return *this;
}
