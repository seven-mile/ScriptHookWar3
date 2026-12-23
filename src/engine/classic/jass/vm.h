#pragma once
#include "engine/classic/jass/hash_table.h"
#include "engine/classic/jass/native_table.h"

bool HasScriptVM();
size_t FindSymbol(size_t vm, const char* name);
size_t RunningScriptInstance();
