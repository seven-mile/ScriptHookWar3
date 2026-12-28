#pragma once
#include <array>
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
  struct ScriptSignature {
    const char* returns;
    uint8_t count{};
    // The VM argument rank is one byte. Never walk a function looking for its end.
    std::array<uint8_t, UINT8_MAX> parameters{};
    const char* parameter(size_t i) const;
  };
  using ScriptValue = std::variant<std::monostate, int32_t, float, bool, const char*>;

  // The selected VM owns names and values. Do not retain either across a call
  // into the game. Lua descriptors carry only copied names.
  class ScriptSymbols {
  public:
    enum class Table { Globals, Functions };
    explicit ScriptSymbols(Table source) : source(source) {}
    bool contains(std::string_view name) const { return entries.contains(name); }
    std::string_view next(std::optional<std::string_view> previous) const;
    ScriptType type(std::string_view name) const;
    ScriptValue read(std::string_view name, std::optional<uint32_t> index) const;

    void clear();
    std::optional<ScriptSignature> signature(std::string_view name) const;
    bool bind(size_t vm);
  private:
    Table source;
    size_t owner{}, table{};
    std::map<std::string_view, size_t> entries;
  };

  const ScriptSymbols* scriptGlobals();
  const ScriptSymbols* scriptFunctions();
  void resetScriptSymbols();
}
