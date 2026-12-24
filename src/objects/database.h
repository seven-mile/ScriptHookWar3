#pragma once
#include <algorithm>
#include <array>
#include <compare>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <variant>

namespace objects {
  enum class Kind { Unit, Ability, Item, Count };
  enum class FieldEncoding { Plain, LevelColumn };
  // Membership requires a stock Source and a Data Stage file codec.
  // Catalog-only sheets need neither. Runtime publication opts in separately.
  struct Family {
    Kind kind;
    const char *name, *extension, *data, *metadata, *profile, *txtPrefix;
    FieldEncoding encoding;
  };
  inline constexpr std::array families{
      Family{Kind::Unit, "units", ".w3u", "UnitData", "UnitMetaData", "UnitProfile", "Unit",
             FieldEncoding::Plain},
      Family{Kind::Ability, "abilities", ".w3a", "AbilityData", "AbilityMetaData", "AbilityProfile",
             "Ability", FieldEncoding::LevelColumn},
      Family{Kind::Item, "items", ".w3t", "ItemData", "UnitMetaData", "ItemProfile", "Item",
             FieldEncoding::Plain},
  };
  static_assert([] {
    if (families.size() != static_cast<size_t>(Kind::Count)) return false;
    for (size_t i = 0; i < families.size(); ++i)
      if (static_cast<size_t>(families[i].kind) != i) return false;
    return true;
  }());
  constexpr const Family& family(Kind kind) { return families.at(static_cast<size_t>(kind)); }

  // Session edits and live source views require the same set of families.
  // The adapter owns rebuild order. Save sections belong to the wire format.
  inline constexpr std::array runtimeKinds{Kind::Unit, Kind::Ability};
  constexpr bool supportsRuntime(Kind kind) {
    return std::find(runtimeKinds.begin(), runtimeKinds.end(), kind) != runtimeKinds.end();
  }

  template <class T> struct ByKind {
    std::array<T, families.size()> values{};
    constexpr T& operator[](Kind k) { return values.at(static_cast<size_t>(k)); }
    constexpr const T& operator[](Kind k) const { return values.at(static_cast<size_t>(k)); }
    bool operator==(const ByKind&) const = default;
  };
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
