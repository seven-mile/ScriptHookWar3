#pragma once
#include "../objects/source.h"
#include <filesystem>
#include "../packages/plan.h"

namespace objects {
  bool evaluate(const std::filesystem::path& mods, Database& result, std::string& error,
                const Source* source = nullptr);
  bool evaluate(const packages::Plan& plan, Database& result, std::string& error,
                const Source* source = nullptr);
  bool hasSources(const std::filesystem::path& mods);
} // namespace objects
