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
    keys.insert(changes.added.begin(), changes.added.end());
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
    Units units;
    std::set<std::pair<int, int>> profiles;
    // Resolve existing nodes before switching sources. A typed reference can
    // point to a pseudo-unit (HERO) or a cold skill without a Definition.
    for (auto [family, k] : passes)
      for (auto& key : keys)
        if (key.kind == family) {
          int id = _byteswap_ulong(objects::wire::literal(key.id));
          auto body = find(k, id);
          const bool added = changes.added.contains(key);
          // A prior name miss may have allocated a Profile, but a live
          // Definition under an unregistered key has unknown ownership.
          if (added && body)
            return Publication::Rejected;
          if (!body && !k && changes.modified.contains(key)) {
            // Profile-only rows such as HERO have no UnitData row, even
            // when their Profile is still cold after a save restore.
            if (source.ids.at(family).contains(key.id) ||
                !source.profileValues.contains(key.id) ||
                !source.effective(candidate.edits, key).base.empty())
              return Publication::Rejected;
          }
          if ((added || body) && !k)
            units.emplace(id, 0);
          auto ui = peekProfile(k, id);
          if (body && !ui) {
            ui = loadProfile(k, id);
            if (!ui)
              return Publication::Rejected;
          }
          if (ui || added)
            profiles.emplace(k, id);
          // GetObjectName can cache the name of a skill in a unit Profile.
          if (k && peekProfile(0, id))
            profiles.emplace(0, id);
          if (body || added)
            batch.push_back({k, id, body, ui});
        }
    // Merge appends new W3U rows in edit order. Map replacements stay in
    // place. Only try random access for sparse batches, never assume that
    // the engine kept our wire order.
    if (!units.empty() && units.size() < candidate.edits.size() / 2) {
      int distance = 0;
      for (auto it = candidate.edits.rbegin(); it != candidate.edits.rend(); ++it) {
        const auto& [key, row] = *it;
        if (key.kind != objects::Kind::Unit || row.base.empty() || source.map.contains(key))
          continue;
        ++distance;
        auto pos = units.find(_byteswap_ulong(objects::wire::literal(key.id)));
        if (pos != units.end()) pos->second = distance;
      }
    }
    std::vector<Record> refresh;
    for (auto [kind, id] : profiles)
      refresh.push_back({kind, id, 0, peekProfile(kind, id)});
    if (!activateSource(source, candidate.edits, map))
      return Publication::Rejected;
    // Past this point an engine failure can leave partially rebuilt records.
    // The caller blocks further publication until World teardown.
    if (!rebuild(units, batch, refresh))
      return Publication::Fault;
    return Publication::Applied;
  }
} // namespace classic
