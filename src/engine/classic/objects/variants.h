#pragma once
#include "engine/classic/objects/variant_native.h"
#include "objects/ability_binding.h"
#include "objects/grants.h"

namespace classic {
  class Variants {
    struct Entry {
      VariantRecord record;
      size_t users = 0;
    };
    std::map<objects::Overlay, Entry> pool;
    objects::AbilityBindings live;
    objects::AbilityBindings pending;

    Entry* acquire(const objects::Overlay&, const objects::Source&, const objects::Database&,
                   const std::string& map, bool prepareReader);

  public:
    size_t construct(const objects::Overlay&, const objects::Source&, const objects::Database&,
                     const std::string& map, const std::function<size_t(size_t)>& factory);
    const auto& bindings() const { return live; }
    auto& incoming() { return pending; }
    bool owns(size_t ability) const;
    bool assign(size_t ability, objects::AbilityBinding saved, const objects::Source& source,
                const objects::Database& db, const std::string& map);
    bool publish(const objects::Source&, const objects::Database&, const objects::Candidate&,
                 const std::string& map);
    bool sweep();
  };
}
