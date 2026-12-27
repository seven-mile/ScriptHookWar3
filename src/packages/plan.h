#pragma once
#include <array>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace packages {
  inline constexpr std::array stages{"data.lua", "updates.lua", "final.lua"};
  struct Asset {
    std::string path, bytes;
    bool operator==(const Asset&) const = default;
  };
  struct Package {
    std::string id, version, main;
    std::vector<Asset> jass;
    std::string jassInit;
    std::array<std::string, 3> scripts;
    std::map<std::string, Asset> assets;
    std::map<std::string, std::string> modules;
    std::set<std::string> imports;
  };
  using Plan = std::vector<Package>;
  bool present(const std::filesystem::path& root);
  Plan discover(const std::filesystem::path& root);
} // namespace packages
