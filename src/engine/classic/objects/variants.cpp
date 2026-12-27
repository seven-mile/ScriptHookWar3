#include "pch.h"
#include "engine/classic/objects/variants.h"
#include "engine/classic/ability.h"
#include "engine/classic/objects/publication_native.h"

namespace classic {
  namespace {
    bool materialize(VariantRecord& record, bool rebuild, const objects::Overlay& overlay, const objects::Source& source,
                     objects::Database& edits, const std::string& map) {
      auto [pos, added] = edits.try_emplace(overlay.key);
      auto& fields = pos->second.fields;
      auto original = fields;
      for (auto& [field, value] : overlay.fields) fields[field] = value;
      auto id = objects::rawcode::toEngine(overlay.key.id);
      bool ok = prepareVariant(source, edits, map);
      if (ok && rebuild) ok = withVariantSource([&] { return record.rebuild(id); }) != 0;
      if (added) edits.erase(pos);
      else fields = std::move(original);
      return ok;
    }
  }

  Variants::Entry* Variants::acquire(const objects::Overlay& overlay, const objects::Source& source,
                                     const objects::Database& db, const std::string& map, bool prepareReader) {
    auto [it, added] = pool.try_emplace(overlay);
    auto& entry = it->second;
    // Cached assignments need only the record. Construction also reads
    // the private source, even when another instance owns the same row.
    if (added || prepareReader) {
      auto edits = db;
      if (!materialize(entry.record, added, overlay, source, edits, map)) {
        if (added) {
          entry.record.release();
          pool.erase(it);
        }
        return nullptr;
      }
    }
    ++entry.users;
    return &entry;
  }

  size_t Variants::construct(const objects::Overlay& overlay, const objects::Source& source,
                             const objects::Database& db, const std::string& map,
                             const std::function<size_t(size_t)>& factory) {
    if (!ensurePublicAbility(objects::rawcode::toEngine(overlay.key.id))) return 0;
    auto entry = acquire(overlay, source, db, map, true);
    if (!entry) return 0;
    struct Pin {
      Entry& entry;
      ~Pin() { --entry.users; }
    } pin{*entry};
    return withVariantSource([&] { return factory(entry->record.row); });
  }

  bool Variants::owns(size_t a) const {
    if (nativeOverride(a)) return false;
    auto it = live.find(AgentIdentity(a));
    auto cached = cachedDefinition(a);
    if (it == live.end())
      return !cached || cached == publication::find(objects::Kind::Ability, AbilityId(a));
    return cached == pool.at(it->second.overlay).record.row;
  }

  // Bind only after construction succeeds. An individual edit never mutates
  // the record still borrowed by another instance.
  bool Variants::assign(size_t a, objects::AbilityBinding saved, const objects::Source& source,
                        const objects::Database& db, const std::string& map) {
    auto tag = AgentIdentity(a);
    auto prev = live.find(tag);
    auto& overlay = saved.overlay;
    if (prev != live.end() && prev->second.overlay == overlay) return true;
    if (overlay.fields.empty()) {
      if (prev == live.end()) return true;
      bindDefinition(a, pool.at(prev->second.overlay).record.shared);
    } else {
      auto entry = acquire(overlay, source, db, map, false);
      if (!entry) return false;
      bindDefinition(a, entry->record.row);
    }
    if (prev != live.end()) {
      --pool.at(prev->second.overlay).users;
      live.erase(prev);
    }
    if (!overlay.fields.empty()) live.emplace(tag, std::move(saved));
    return true;
  }

  bool Variants::publish(const objects::Source& source, const objects::Database& old,
                         const objects::Candidate& next, const std::string& map) {
    std::optional<objects::Database> edits;
    for (auto& [overlay, entry] : pool) {
      if (!entry.users || !overlay.affected(source, old, next)) continue;
      if (!edits) edits.emplace(next.edits);
      auto previous = entry.record.row;
      if (!materialize(entry.record, true, overlay, source, *edits, map)) {
        // A pool contract failure after release is terminal for publication.
        // Do not leave known borrowers pointing at the old allocation.
        for (auto& [tag, saved] : live) {
          if (saved.overlay != overlay) continue;
          auto a = resolveIdentity(tag);
          if (a && cachedDefinition(a) == previous) bindDefinition(a, entry.record.shared);
        }
        return false;
      }
    }
    return true;
  }

  bool Variants::sweep() {
    std::erase_if(live, [&](const auto& pair) {
      if (resolveIdentity(pair.first)) return false;
      --pool.at(pair.second.overlay).users;
      return true;
    });
    bool ok = true;
    std::erase_if(pool, [&](auto& pair) {
      if (pair.second.users) return false;
      if (!pair.second.record.release()) ok = false;
      return true;
    });
    return ok;
  }
}
