#pragma once
#include "objects/map_wire.h"
#include "objects/ability_binding.h"
#include "objects/grants.h"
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
  inline constexpr std::array sections{Kind::Unit, Kind::Ability, Kind::Item, Kind::Upgrade};
  static_assert(std::ranges::is_permutation(sections, families, {}, {}, &Family::kind));
  enum class Format { Original = 1, Items, Instances, Upgrades };
  inline auto order(Format format) {
    return std::span<const Kind>(sections).first(format == Format::Original ? 2 :
                                                format == Format::Upgrades ? sections.size() : 3);
  }

  // Ordered package identity is part of the format. No migration across
  // package changes. The game save already selects the map and ruleset.
  inline std::string header(const packages::Plan& plan, Format format = Format::Items) {
    std::string out = "SHW3/" + std::to_string(int(format)) + "/";
    for (auto& pkg : plan) out += pkg.id + "@" + pkg.version + "/";
    return out + ":";
  }

  inline std::string encode(const packages::Plan& plan, const Database& initial, const Database& data,
                            const AbilityBindings& overrides = {}, const ItemTints& tints = {},
                            const GrantOverrides& grants = {}, const GrantLists& lists = {}) {
    Database delta;
    for (auto& [key, row] : data) {
      auto it = initial.find(key);
      if (it != initial.end() && it->second == row) continue;
      delta.emplace(key, row);
    }
    // No map rows here. They will be merged exactly once by the destination
    // World. Keep the stock parent even for a new clone with no overrides.
    const auto instances = overrides.size() + tints.size() + grants.size() + lists.size();
    const bool upgrades = std::ranges::any_of(delta, [](auto& row) { return row.first.kind == Kind::Upgrade; });
    auto format = upgrades ? Format::Upgrades : instances ? Format::Instances : Format::Items;
    auto out = header(plan, format);
    for (auto kind : order(format)) {
      std::string file;
      for (auto word : {2, 0, 0}) wire::Word(file, word);
      if (!wire::Merge(file, wire::encode(Source{}, delta, kind), kind) ||
          file.size() > UINT32_MAX) return {};
      wire::Word(out, static_cast<uint32_t>(file.size()));
      out += file;
    }
    if (instances || upgrades) {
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
      for (auto& [tag, list] : lists) {
        if (tag == UINT64_MAX || overrides.contains(tag) || !list.valid() || list.text.size() > UINT32_MAX)
          return {};
        out += "glst";
        for (auto word : {uint32_t(tag), uint32_t(tag >> 32), list.type, uint32_t(list.text.size())})
          wire::Word(out, word);
        out += list.text;
      }
      // The second word pair identifies either the owning unit or a
      // zero-based grant position. Both payloads are sparse ability rows.
      auto append = [&](uint64_t tag, uint64_t owner, const Overlay& overlay) {
        auto& [key, fields] = overlay;
        if (key.kind != Kind::Ability || fields.empty()) return false;
        std::string file;
        for (auto word : {2, 0, 0}) wire::Word(file, word);
        Database row{{key, Definition{"", fields}}};
        if (!wire::Merge(file, wire::encode(Source{}, row, key.kind), key.kind) ||
            file.size() > UINT32_MAX) return false;
        for (auto id : {tag, owner}) {
          wire::Word(out, uint32_t(id));
          wire::Word(out, uint32_t(id >> 32));
        }
        wire::Word(out, uint32_t(file.size()));
        out += file;
        return true;
      };
      for (auto& [tag, saved] : overrides) {
        out += family(Kind::Ability).extension;
        if (!append(tag, saved.owner, saved.overlay)) return {};
      }
      for (auto& [slot, overlay] : grants) {
        out += "grnt";
        if (slot.item == UINT64_MAX || overrides.contains(slot.item) ||
            !append(slot.item, slot.index, overlay)) return {};
      }
    }
    return out;
  }

  inline std::optional<Database> decode(const packages::Plan& plan, std::string_view bytes,
                                        AbilityBindings* overrides = nullptr, ItemTints* tints = nullptr,
                                        GrantOverrides* grants = nullptr, GrantLists* lists = nullptr) {
    if (bytes.size() < 7 || bytes[5] < '1' || bytes[5] > '4') return {};
    auto format = Format(bytes[5] - '0');
    auto prefix = header(plan, format);
    if (!bytes.starts_with(prefix)) return {};
    bytes.remove_prefix(prefix.size());
    Database rows;
    for (auto kind : order(format)) {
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
    GrantOverrides rules;
    GrantLists declarations;
    if (format >= Format::Instances) {
      if (bytes.size() < 4) return {};
      uint32_t count;
      memcpy(&count, bytes.data(), 4);
      bytes.remove_prefix(4);
      if ((!count && format == Format::Instances) || (count && !overrides)) return {};
      AbilityBindings result;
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
        if (bytes.starts_with("glst")) {
          if (!lists || bytes.size() < 20) return {};
          uint64_t tag;
          uint32_t type, length;
          memcpy(&tag, bytes.data() + 4, 8);
          memcpy(&type, bytes.data() + 12, 4);
          memcpy(&length, bytes.data() + 16, 4);
          bytes.remove_prefix(20);
          if (length > bytes.size() || tag == UINT64_MAX) return {};
          GrantList list{type, std::string(bytes.substr(0, length))};
          if (!list.valid() || !declarations.emplace(tag, std::move(list)).second) return {};
          bytes.remove_prefix(length);
          continue;
        }
        bool grant = bytes.starts_with("grnt");
        if (grant && !grants) return {};
        if (!grant && !bytes.starts_with(family(Kind::Ability).extension)) return {};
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
        if (!wire::Merge(file, {}, Kind::Ability, nullptr, &single) || single.size() != 1) return {};
        auto& [key, row] = *single.begin();
        if (!row.base.empty() || row.fields.empty()) return {};
        Overlay overlay{key, std::move(row.fields)};
        if (grant) {
          if (owner > UINT32_MAX || !rules.emplace(GrantSlot{tag, unsigned(owner)}, std::move(overlay)).second)
            return {};
        } else if (colors.contains(tag) || !result.emplace(tag, AbilityBinding{owner, std::move(overlay)}).second)
          return {};
      }
      if (result.size() + colors.size() + rules.size() + declarations.size() != count) return {};
      for (auto& [tag, _] : declarations) if (result.contains(tag)) return {};
      for (auto& [slot, _] : rules) if (result.contains(slot.item)) return {};
      if (overrides) *overrides = std::move(result);
    }
    if (!bytes.empty()) return {};
    if (lists) *lists = std::move(declarations);
    if (grants) *grants = std::move(rules);
    if (tints) *tints = std::move(colors);
    return rows;
  }
} // namespace objects::snapshot
