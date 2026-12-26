#pragma once
#include "objects/map_wire.h"
#include "objects/overlay.h"
#include "packages/plan.h"
#include <algorithm>
#include <span>

namespace objects {
  struct ItemTint {
    uint32_t type, argb, mask;
    bool operator==(const ItemTint&) const = default;
    bool valid() const {
      return type && (mask == 0xffffff || mask == 0xff000000 || mask == UINT32_MAX) && !(argb & ~mask);
    }
  };
  using ItemTints = std::map<uint64_t, ItemTint>;
}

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
                            const Overrides& overrides = {}, const ItemTints& tints = {}) {
    Database delta;
    for (auto& [key, row] : data) {
      auto it = initial.find(key);
      if (it != initial.end() && it->second == row) continue;
      delta.emplace(key, row);
    }
    // No map rows here. They will be merged exactly once by the destination
    // World. Keep the stock parent even for a new clone with no overrides.
    const auto instances = overrides.size() + tints.size();
    auto out = header(plan, false, instances != 0);
    for (auto kind : sections) {
      std::string file;
      for (auto word : {2, 0, 0}) wire::Word(file, word);
      if (!wire::Merge(file, wire::encode(Source{}, delta, kind), kind) ||
          file.size() > UINT32_MAX) return {};
      wire::Word(out, static_cast<uint32_t>(file.size()));
      out += file;
    }
    if (instances) {
      // Store sparse edits as single-row family files. The surrounding
      // snapshot compressor shares repeated payloads across instances.
      wire::Word(out, uint32_t(instances));
      // Presentation state is not an item File. Keep it distinct from .w3t.
      for (auto& [tag, tint] : tints) {
        if (!tint.valid() || tag == UINT64_MAX || overrides.contains(tag)) return {};
        out += "tint";
        for (auto value : {uint32_t(tag), uint32_t(tag >> 32), tint.type, tint.argb, tint.mask})
          wire::Word(out, value);
      }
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
                                        Overrides* overrides = nullptr, ItemTints* tints = nullptr) {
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
    ItemTints colors;
    if (instances) {
      if (!overrides || bytes.size() < 4) return {};
      uint32_t count;
      memcpy(&count, bytes.data(), 4);
      bytes.remove_prefix(4);
      if (!count) return {};
      Overrides result;
      while (!bytes.empty()) {
        if (bytes.starts_with("tint")) {
          if (!tints || bytes.size() < 24) return {};
          uint64_t tag;
          ItemTint tint;
          memcpy(&tag, bytes.data() + 4, 8);
          memcpy(&tint.type, bytes.data() + 12, 4);
          memcpy(&tint.argb, bytes.data() + 16, 4);
          memcpy(&tint.mask, bytes.data() + 20, 4);
          if (!tint.valid() || tag == UINT64_MAX || result.contains(tag) ||
              !colors.emplace(tag, tint).second) return {};
          bytes.remove_prefix(24);
          continue;
        }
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
        if (colors.contains(tag) || !row.base.empty() || row.fields.empty() ||
            !result.emplace(tag, SavedOverlay{owner, {key, std::move(row.fields)}}).second) return {};
      }
      if (result.size() + colors.size() != count) return {};
      *overrides = std::move(result);
    }
    if (!bytes.empty()) return {};
    if (tints) *tints = std::move(colors);
    return rows;
  }
} // namespace objects::snapshot
