#pragma once
#include "engine/classic/build.h"

// Join the session adapter's Detours transaction.
bool AttachCallbackHooks(size_t base, const GameBuild& build);
void ResetCallbacks();
void SelectCallbackVM(size_t vm);
size_t SelectedScriptVM();
