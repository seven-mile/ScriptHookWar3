#pragma once
#include "objects/overlay.h"
#include <cmath>

namespace objects {
  inline bool validAbilityOverlay(const Overlay& overlay, const Source& source, const Database& db) {
    const auto& [key, fields] = overlay;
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
}
