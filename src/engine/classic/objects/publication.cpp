#include "pch.h"
#include "engine/classic/objects/objects.h"
#include "engine/classic/objects/publication_native.h"
#include "objects/map_wire.h"
#include <intrin.h>

namespace classic {
  Publication publishRecords(const objects::Source& source, const objects::Candidate& candidate,
                             const objects::ByKind<std::string>& map) {
    using namespace publication;
    auto& changes = candidate.changes;
    auto keys = changes.modified;
    keys.insert(changes.consumers.begin(), changes.consumers.end());
    // The native rebuild order and table columns are independent of the
    // editable file catalog. Never silently skip an unsupported consumer.
    struct Pass { objects::Kind kind; int column; };
    constexpr Pass passes[] = {{objects::Kind::Ability, 1}, {objects::Kind::Unit, 0}};
    for (const auto& key : keys) {
      bool supported = false;
      for (auto pass : passes)
        if (pass.kind == key.kind) supported = true;
      if (!supported)
        return Publication::Rejected;
    }
    if (!install())
      return Publication::Rejected;
    std::vector<Record> batch;
    std::set<int> units;
    std::set<std::pair<int, int>> profiles;
    // Resolve existing nodes before switching sources. A typed reference can
    // point to a pseudo-unit (HERO) or a cold skill without a Definition.
    for (auto [family, k] : passes)
      for (auto& key : keys)
        if (key.kind == family) {
          int id = _byteswap_ulong(objects::wire::literal(key.id));
          auto body = find(k, id);
          if (!body && !k && changes.modified.contains(key))
            return Publication::Rejected;
          if (body && !k)
            units.insert(id);
          auto ui = peekProfile(k, id);
          if (!ui && body)
            ui = loadProfile(k, id);
          if (body && !ui)
            return Publication::Rejected;
          if (ui)
            profiles.emplace(k, id);
          // GetObjectName can cache the name of a skill in a unit Profile.
          if (k && peekProfile(0, id))
            profiles.emplace(0, id);
          if (body)
            batch.push_back({k, id, body, ui});
        }
    std::vector<Record> refresh;
    for (auto [kind, id] : profiles) {
      auto ui = peekProfile(kind, id);
      if (!ui)
        return Publication::Rejected;
      refresh.push_back({kind, id, 0, ui});
    }
    if (!activateSource(source, candidate.edits, map))
      return Publication::Rejected;
    // Past this point an engine failure can leave partially rebuilt records.
    // The caller blocks further publication until World teardown.
    if (!rebuild(units, batch, refresh))
      return Publication::Fault;
    return Publication::Applied;
  }
} // namespace classic
