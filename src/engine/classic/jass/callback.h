#pragma once
#include "pch.h"
#include "engine/classic/jass/handles.h"

// Anonymous closures last one VM. Their restored slots do nothing.
HCode CreateJassCallback(const std::function<void()>& callback);
