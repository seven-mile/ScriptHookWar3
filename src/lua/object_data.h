#pragma once
#include "objects/overlay.h"
#include <filesystem>
#include "packages/plan.h"

struct lua_State;
namespace objects {
  int readProperty(lua_State*, const Source&, Database&, const Fields&);
  void editProperty(lua_State*, Fields&, bool unset);
  int definitionView(lua_State*, uint32_t id);
  int abilityDefinition(lua_State*);
  int addGrant(lua_State*);
  int grantDefinition(lua_State*, unsigned index, uint32_t id);

  // Function at index 1. Push its first return value or an error. The caller
  // supplies one fixed Source per VM. Failure restores the incoming draft.
  bool access(lua_State*, const Source&, Database& draft, bool writable);
  bool evaluate(const std::filesystem::path& mods, Database& result, std::string& error,
                const Source* source = nullptr);
  bool evaluate(const packages::Plan& plan, Database& result, std::string& error,
                const Source* source = nullptr);
  bool hasSources(const std::filesystem::path& mods);
} // namespace objects
