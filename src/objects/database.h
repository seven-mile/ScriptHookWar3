#pragma once
#include <compare>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <variant>

namespace objects {
  enum class Kind { Unit, Ability };
  struct Key {
    Kind kind;
    std::string id;
    auto operator<=>(const Key&) const = default;
  };
  struct Field {
    std::string id;
    int level = 0, column = 0;
    auto operator<=>(const Field&) const = default;
  };
  struct Value {
    enum Type { Integer, Real, Unreal, String } type;
    std::variant<int32_t, float, std::string> data;
    bool operator==(const Value&) const = default;
  };
  struct Definition {
    std::string base; // Empty for edits to a stock record.
    std::map<Field, Value> fields;
    bool operator==(const Definition&) const = default;
  };
  using Database = std::map<Key, Definition>;
} // namespace objects
