#pragma once
#include "hash_table.h"
#include "native_table.h"

bool HasScriptVM();
size_t FindSymbol(size_t vm, const char* name);
size_t RunningScriptInstance();
