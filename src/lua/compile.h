#pragma once
#include "packages/plan.h"
#include <string_view>

namespace packages {
  enum class Declaration { Function, Native, Type, Global, Constant };
  using Declarations = std::map<std::string_view, Declaration, std::less<>>;

  // Step once per native end of input. Never retain a borrowed declaration.
  class Compilation {
  public:
    std::vector<Asset> next(const Plan&, const Declarations&);
    std::map<std::string, std::string> included; // Empty init is valid.
    std::vector<std::string> diagnostics;
  private:
    static constexpr size_t sourceBudget = 64 * 1024 * 1024;
    size_t remaining = sourceBudget;
    size_t index{};
    std::string pending, init;
    std::set<std::string> skipped;
    void skip(const std::string& id, std::string reason);
  };
}
