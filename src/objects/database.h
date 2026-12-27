#pragma once
#include <array>
#include <compare>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <variant>

namespace objects {
  enum class Kind { Unit, Ability, Item, Upgrade, Count };
  enum class FieldEncoding { Plain, LevelColumn };
  // Membership requires a stock Source and a Data Stage file codec.
  // Catalog-only sheets need neither.
  struct Family {
    Kind kind;
    const char *name, *extension, *data, *metadata, *profile, *txtPrefix;
    FieldEncoding encoding;
    char prefix;
  };
  inline constexpr std::array families{
      Family{Kind::Unit, "units", ".w3u", "UnitData", "UnitMetaData", "UnitProfile", "Unit",
             FieldEncoding::Plain, 'z'},
      Family{Kind::Ability, "abilities", ".w3a", "AbilityData", "AbilityMetaData", "AbilityProfile",
             "Ability", FieldEncoding::LevelColumn, 'Q'},
      Family{Kind::Item, "items", ".w3t", "ItemData", "UnitMetaData", "ItemProfile", "Item",
             FieldEncoding::Plain, 'I'},
      Family{Kind::Upgrade, "upgrades", ".w3q", "UpgradeData", "UpgradeMetaData", "UpgradeProfile",
             "Upgrade", FieldEncoding::LevelColumn, 'R'},
  };
  static_assert([] {
    if (families.size() != static_cast<size_t>(Kind::Count)) return false;
    for (size_t i = 0; i < families.size(); ++i)
      if (static_cast<size_t>(families[i].kind) != i) return false;
    return true;
  }());
  constexpr const Family& family(Kind kind) { return families.at(static_cast<size_t>(kind)); }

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
    auto operator<=>(const Value&) const = default;
  };
  struct Definition {
    std::string base; // Empty for edits to a stock record.
    std::map<Field, Value> fields;
    bool operator==(const Definition&) const = default;
  };
  using Database = std::map<Key, Definition>;
} // namespace objects
