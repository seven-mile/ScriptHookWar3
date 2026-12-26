#pragma once
#include "objects/source.h"
#include <cmath>

namespace objects {
  using Fields = std::map<Field, Value>;
  struct Overlay {
    Key key;
    Fields fields;
    auto operator<=>(const Overlay&) const = default;

    bool valid(const Source& source, const Database& db) const {
      if (key.kind != Kind::Ability || fields.empty() || fields.size() > 512) return false;
      auto levels = source.get(db, key, {"alev"});
      if (!levels || levels->type != Value::Integer) return false;
      const auto& meta = source.tables.at("AbilityMetaData");
      for (const auto& [f, value] : fields) {
        if (f.level < 1 || f.level > std::get<int32_t>(levels->data) || !meta.contains(f.id)) return false;
        const auto& row = meta.at(f.id);
        if (!row.contains("slk") || row.at("slk") != "AbilityData") return false;
        auto base = source.get(db, key, f);
        if (!base || base->type != value.type || value.type == Value::String) return false;
        if (auto n = std::get_if<float>(&value.data); n && !std::isfinite(*n)) return false;
      }
      return true;
    }

    bool affected(const Source& source, const Database& old, const Candidate& next) const {
      if (next.changes.consumers.contains(key)) return true;
      if (!next.changes.modified.contains(key)) return false;
      auto exposed = [&](const Database& db) {
        auto row = source.effective(db, key);
        for (auto& [f, _] : fields) row.fields.erase(f);
        return row;
      };
      return exposed(old) != exposed(next.edits);
    }
  };

  // Agent tags include the generation. Keep the owner as an independent check.
  struct SavedAbility {
    uint64_t owner;
    Overlay overlay;
    bool operator==(const SavedAbility&) const = default;
  };
  using Overrides = std::map<uint64_t, SavedAbility>;
}
