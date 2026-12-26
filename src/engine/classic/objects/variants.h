#pragma once
#include "engine/classic/objects/variant_native.h"
#include "objects/ability_overlay.h"

namespace classic {
  class Variants {
    struct Entry {
      VariantRecord record;
      size_t users = 0;
    };
    std::map<objects::Overlay, Entry> pool;
    objects::Overrides live;
    objects::Overrides pending;

  public:
    const auto& bindings() const { return live; }
    auto& incoming() { return pending; }
    bool owns(size_t ability) const;
    bool assign(size_t ability, objects::SavedAbility saved, const objects::Source& source,
                const objects::Database& db, const std::string& map);
    bool publish(const objects::Source&, const objects::Database&, const objects::Candidate&,
                 const std::string& map);
    bool sweep();
  };
}
