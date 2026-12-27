#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string_view>
#include <variant>

namespace classic {
  struct ScriptType {
    const char* name;
    bool array;
  };
  using ScriptValue = std::variant<std::monostate, int32_t, float, bool, const char*>;

  // The selected VM owns names and values. Do not retain either across a call
  // into the game. Lua descriptors carry only copied names.
  class ScriptSymbols {
  public:
    bool contains(std::string_view name) const { return entries.contains(name); }
    std::string_view next(std::optional<std::string_view> previous) const;
    ScriptType type(std::string_view name) const;
    ScriptValue read(std::string_view name, std::optional<uint32_t> index) const;

    void clear();
    bool bind(size_t vm);
  private:
    size_t owner{}, table{};
    std::map<std::string_view, size_t> entries;
  };

  const ScriptSymbols* scriptGlobals();
  void resetScriptSymbols();
}
