#pragma once
#include "objects/map_wire.h"
#include "objects/overlay.h"
#include "packages/plan.h"
#include <algorithm>
#include <span>

namespace objects::snapshot {
  // Section order belongs to the save format, independent of native build order.
  inline constexpr std::array sections{Kind::Unit, Kind::Ability, Kind::Item};
  static_assert(std::ranges::is_permutation(sections, families, {}, {}, &Family::kind));
  inline constexpr std::array legacySections{Kind::Unit, Kind::Ability};

  // Ordered package identity is part of the format. No migration across
  // package changes. The game save already selects the map and ruleset.
  inline std::string header(const packages::Plan& plan, bool legacy = false, bool instances = false) {
    std::string out = legacy ? "SHW3/1/" : instances ? "SHW3/3/" : "SHW3/2/";
    for (auto& pkg : plan) out += pkg.id + "@" + pkg.version + "/";
    return out + ":";
  }

  inline std::string encode(const packages::Plan& plan, const Database& initial, const Database& data,
                            const Overrides& overrides = {}) {
    Database delta;
    for (auto& [key, row] : data) {
      auto it = initial.find(key);
      if (it != initial.end() && it->second == row) continue;
      delta.emplace(key, row);
    }
    // No map rows here. They will be merged exactly once by the destination
    // World. Keep the stock parent even for a new clone with no overrides.
    auto out = header(plan, false, !overrides.empty());
    for (auto kind : sections) {
      std::string file;
      for (auto word : {2, 0, 0}) wire::Word(file, word);
      if (!wire::Merge(file, wire::encode(Source{}, delta, kind), kind) ||
          file.size() > UINT32_MAX) return {};
      wire::Word(out, static_cast<uint32_t>(file.size()));
      out += file;
    }
    if (!overrides.empty()) {
      // Store sparse edits as single-row family files. The surrounding
      // snapshot compressor shares repeated payloads across instances.
      wire::Word(out, uint32_t(overrides.size()));
      for (auto& [tag, saved] : overrides) {
        auto& [key, fields] = saved.overlay;
        // The file extension is stable across enum reordering. Only abilities
        // currently have a restore contract (the extra tag identifies their unit).
        if (key.kind != Kind::Ability || fields.empty()) return {};
        out += family(key.kind).extension;
        std::string file;
        for (auto word : {2, 0, 0}) wire::Word(file, word);
        Database row{{key, Definition{"", fields}}};
        if (!wire::Merge(file, wire::encode(Source{}, row, key.kind), key.kind) ||
            file.size() > UINT32_MAX) return {};
        for (auto id : {tag, saved.owner}) {
          wire::Word(out, uint32_t(id));
          wire::Word(out, uint32_t(id >> 32));
        }
        wire::Word(out, uint32_t(file.size()));
        out += file;
      }
    }
    return out;
  }

  inline std::optional<Database> decode(const packages::Plan& plan, std::string_view bytes,
                                        Overrides* overrides = nullptr) {
    const bool instances = bytes.starts_with("SHW3/3/");
    const bool legacy = bytes.starts_with("SHW3/1/");
    auto prefix = header(plan, legacy, instances);
    if (!bytes.starts_with(prefix)) return {};
    bytes.remove_prefix(prefix.size());
    Database rows;
    std::span<const Kind> order = sections;
    if (legacy) order = legacySections;
    for (auto kind : order) {
      uint32_t size;
      if (bytes.size() < sizeof(size)) return {};
      memcpy(&size, bytes.data(), sizeof(size));
      bytes.remove_prefix(sizeof(size));
      if (size > bytes.size()) return {};
      std::string file(bytes.substr(0, size));
      bytes.remove_prefix(size);
      if (!wire::Merge(file, {}, kind, nullptr, &rows)) return {};
    }
    if (instances) {
      if (!overrides || bytes.size() < 4) return {};
      uint32_t count;
      memcpy(&count, bytes.data(), 4);
      bytes.remove_prefix(4);
      if (!count) return {};
      Overrides result;
      while (!bytes.empty()) {
        auto type = std::ranges::find(families, bytes.substr(0, 4), &Family::extension);
        if (type == families.end() || type->kind != Kind::Ability) return {};
        bytes.remove_prefix(4);
        uint64_t tag, owner;
        uint32_t size;
        if (bytes.size() < 20) return {};
        memcpy(&tag, bytes.data(), 8);
        memcpy(&owner, bytes.data() + 8, 8);
        memcpy(&size, bytes.data() + 16, 4);
        bytes.remove_prefix(20);
        if (size > bytes.size() || tag == UINT64_MAX || owner == UINT64_MAX) return {};
        std::string file(bytes.substr(0, size));
        bytes.remove_prefix(size);
        Database single;
        if (!wire::Merge(file, {}, type->kind, nullptr, &single) || single.size() != 1) return {};
        auto& [key, row] = *single.begin();
        if (!row.base.empty() || row.fields.empty() ||
            !result.emplace(tag, SavedOverlay{owner, {key, std::move(row.fields)}}).second) return {};
      }
      if (result.size() != count) return {};
      *overrides = std::move(result);
    }
    if (!bytes.empty()) return {};
    return rows;
  }
} // namespace objects::snapshot
