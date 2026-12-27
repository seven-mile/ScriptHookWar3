#pragma once
#include "objects/source.h"
#include "objects/rawcode.h"
#include <vector>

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
  // A present but empty list means this item grants nothing.
  struct GrantList {
    uint32_t type;
    std::string text;
    bool operator==(const GrantList&) const = default;

    bool valid() const {
      if (!type || text.find('\0') != std::string::npos) return false;
      if (text.empty()) return true;
      constexpr size_t stride = rawcode::width + 1;
      if (text.size() % stride != rawcode::width) return false;
      for (size_t i = 0; i < text.size(); ++i)
        if ((text[i] == ',') != (i % stride == rawcode::width)) return false;
      return true;
    }
  };
  using GrantLists = std::map<uint64_t, GrantList>;
  using GrantOverrides = std::map<GrantSlot, Overlay>;
  // Until the first erase, identity is the initial slot number. Native
  // removal fills a hole from the tail, then frees the tail for append.
  // Allocate a fresh identity for that future append, even for the same ID.
  struct GrantOrder {
    std::vector<uint64_t> tokens;
    uint64_t next;

    explicit GrantOrder(unsigned capacity) : next(capacity) {
      for (unsigned i = 0; i < capacity; ++i) tokens.push_back(i);
    }

    void erase(unsigned index, unsigned tail) {
      tokens[index] = tokens[tail];
      tokens[tail] = next++;
    }
  };

  inline bool eraseGrant(GrantOverrides& grants, uint64_t item, unsigned index, unsigned tail) {
    bool changed = grants.erase({item, index}) != 0;
    if (index == tail) return changed;
    auto moved = grants.extract(GrantSlot{item, tail});
    if (!moved) return changed;
    moved.key().index = index;
    grants.insert(std::move(moved));
    return true;
  }

  using Overrides = std::map<uint64_t, AbilityBinding>;
}
