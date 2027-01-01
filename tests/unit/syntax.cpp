#include <filesystem>
#include <iostream>
#include "lua/api.h"

// Compile the shipped scripts with the same Lua as the plugin, without executing them.
int main(int argc, char** argv) {
  auto* L = luaL_newstate();
  if (!L) return 1;
  unsigned count = 0;
  bool ok = true;
  for (int i = 1; i < argc; ++i) {
    for (const auto& file : std::filesystem::recursive_directory_iterator(argv[i])) {
      if (!file.is_regular_file() || file.path().extension() != ".lua") continue;
      if (luaL_loadfilex(L, file.path().string().c_str(), "t") != LUA_OK) {
        std::cerr << lua_tostring(L, -1) << '\n';
        ok = false;
      }
      lua_pop(L, 1);
      ++count;
    }
  }
  lua_close(L);
  std::cout << "Checked " << count << " Lua scripts\n";
  return ok && count ? 0 : 1;
}
