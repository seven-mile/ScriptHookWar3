#pragma once
#include "objects/source.h"

namespace objects {
  using Fields = std::map<Field, Value>;
  struct Overlay {
    Key key;
    Fields fields;
    auto operator<=>(const Overlay&) const = default;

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
  struct AbilityBinding {
    uint64_t owner;
    Overlay overlay;
    bool operator==(const AbilityBinding&) const = default;
  };
  // A declaration outlives individual equip cycles. The overlay key
  // identifies the expected ability, even for repeated IDs on one item.
  struct GrantSlot {
    uint64_t item;
    unsigned index;
    auto operator<=>(const GrantSlot&) const = default;
  };
  using GrantOverrides = std::map<GrantSlot, Overlay>;
  using Overrides = std::map<uint64_t, AbilityBinding>;
}
