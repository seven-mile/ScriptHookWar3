#pragma once
#include <map>
#include <string>
#include "engine/classic/jass/native_table.h"

bool HasScriptVM();
size_t FindSymbol(size_t vm, const char* name);
size_t RunningScriptInstance();

namespace classic {
  std::map<std::string, std::string> takeCompiledScripts();
  void resetCompiledScripts();
}
