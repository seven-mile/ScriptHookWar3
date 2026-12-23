#pragma once
#include "objects/source.h"
#include <filesystem>
#include "packages/plan.h"

struct lua_State;
namespace objects {
  // Function at index 1. Push its first return value or an error. The caller
  // owns the draft and must discard it on failure.
  bool access(lua_State*, const Source&, Database& draft, bool writable);
  bool evaluate(const std::filesystem::path& mods, Database& result, std::string& error,
                const Source* source = nullptr);
  bool evaluate(const packages::Plan& plan, Database& result, std::string& error,
                const Source* source = nullptr);
  bool hasSources(const std::filesystem::path& mods);
} // namespace objects
