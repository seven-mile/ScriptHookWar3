#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/objects/objects.h"
#include "engine/classic/objects/publication_native.h"
#include "objects/rawcode.h"

namespace classic {
  Publication publishRecords(const objects::Source& source, const objects::Candidate& candidate,
                             const objects::ByKind<std::string>& map) {
    using namespace publication;
    auto& changes = candidate.changes;
    auto keys = changes.modified;
    keys.insert(changes.added.begin(), changes.added.end());
    constexpr std::array passes{Kind::Upgrade, Kind::Ability, Kind::Item, Kind::Unit};
    static_assert(std::ranges::is_permutation(passes, objects::families, {}, {}, &objects::Family::kind));
    // Unit and Item builders can reject the stock parent after the source
    // switch. Ability checks at attachment instead. Keep its row publishable.
    for (const auto& key : keys) {
      if (key.kind != Kind::Unit && key.kind != Kind::Item) continue;
      const auto base = source.baseId(candidate.edits, key);
      if (base.empty()) continue; // Profile-only rows such as HERO.
      const auto& row = source.tables.at(objects::family(key.kind).data).at(base);
      const auto version = row.find("version");
      if (version == row.end()) continue;
      if (version->second.size() != 1 || !acceptsVersion(version->second.front() - '0'))
        return Publication::Rejected;
    }
    // A cold, unchanged consumer can be visible in the sheet without a
    // live Definition. It must not veto edits to a referenced type.
    keys.insert(changes.consumers.begin(), changes.consumers.end());
    if (!install())
      return Publication::Rejected;
    std::vector<Record> batch;
    Units units;
    std::set<std::pair<Kind, int>> profiles;
    // Resolve existing nodes before switching sources. A typed reference can
    // point to a pseudo-unit (HERO) or a cold skill without a Definition.
    for (auto k : passes)
      for (auto& key : keys)
        if (key.kind == k) {
          int id = objects::rawcode::toEngine(key.id);
          // GetObjectName caches even a miss in the Unit Profile pool.
          if ((k == Kind::Ability || k == Kind::Upgrade) && peekProfile(Kind::Unit, id))
            profiles.emplace(Kind::Unit, id);
          // The new Reader supplies future research. Do not create or
          // migrate player upgrade records when publishing the template.
          if (!hasGlobalDefinition(k)) continue;
          auto body = find(k, id);
          const bool added = changes.added.contains(key);
          // A prior name miss may have allocated a Profile, but a live
          // Definition under an unregistered key has unknown ownership.
          if (added && body)
            return Publication::Rejected;
          if (!body && k == Kind::Unit && changes.modified.contains(key)) {
            // Profile-only rows such as HERO have no UnitData row, even
            // when their Profile is still cold after a save restore.
            if (source.ids.at(k).contains(key.id) ||
                !source.profileValues.contains(key.id) ||
                !source.effective(candidate.edits, key).base.empty())
              return Publication::Rejected;
          }
          if ((added || body) && k == Kind::Unit)
            units.emplace(id, 0);
          auto ui = peekProfile(k, id);
          if (body && !ui) {
            ui = loadProfile(k, id);
            if (!ui)
              return Publication::Rejected;
          }
          if (ui || added)
            profiles.emplace(profileKind(k), id);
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
        auto pos = units.find(objects::rawcode::toEngine(key.id));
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
