#pragma once
#include "pch.h"
#include "engine/classic/jass/handles.h"
#include <string_view>

// Anonymous closures last one VM. Their restored slots do nothing.
HCode CreateJassCallback(const std::function<void()>& callback);

// Declare each versioned key once at module startup, before any game loads.
// Handlers may run before ScriptInit. No captures, session handles or late binding.
using PersistentAction = void(*)();
bool RegisterPersistentAction(std::string_view key, PersistentAction handler);
HCode CreatePersistentAction(std::string_view key);
