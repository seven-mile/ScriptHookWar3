#pragma once
#include "objects/database.h"
#include <functional>
#include <optional>
#include <vector>

namespace objects {
  // Immutable for the entire evaluation, including every reload in the same
  // world.
  struct Source {
    Database map;
    std::map<Kind, std::set<std::string>> ids;
    using Row = std::map<std::string, std::string, std::less<>>;
    using Sheet = std::map<std::string, Row, std::less<>>;
    std::map<std::string, Sheet> tables;
    using Read = std::function<std::string(const std::string&)>;
    using ReadSheet = std::function<bool(const std::string&, Sheet&, bool)>;
    // A native TXT loader can supply the already split components. Preserve
    // them for indexed fields instead of reparsing commas and quotes.
    using Profile = std::map<std::string, std::map<std::string, std::vector<std::string>>>;
    Profile profileValues;
    struct Backend {
      ReadSheet sheet;
      bool (*profiles)(Profile&);
    };
    bool load(const Read& read, const Backend* backend = nullptr);
    Definition effective(const Database& edits, const Key& key) const;
    std::optional<Value> stock(Key key, const Field& field) const;
    std::optional<Value> get(const Database& edits, Key key, const Field& field) const;
  };
} // namespace objects
