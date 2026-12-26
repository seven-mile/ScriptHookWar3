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
  struct SavedOverlay {
    uint64_t owner;
    Overlay overlay;
    bool operator==(const SavedOverlay&) const = default;
  };
  using Overrides = std::map<uint64_t, SavedOverlay>;
}
