#pragma once
#include "objects/map_wire.h"
#include "packages/plan.h"

namespace objects::snapshot {
  // Ordered package identity is part of the format. No migration across
  // package changes. The game save already selects the map and ruleset.
  inline std::string header(const packages::Plan& plan) {
    std::string out = "SHW3/1/";
    for (auto& pkg : plan) out += pkg.id + "@" + pkg.version + "/";
    return out + ":";
  }

  inline std::string encode(const packages::Plan& plan, const Database& initial, const Database& data) {
    Database delta;
    for (auto& [key, row] : data) {
      auto it = initial.find(key);
      if (it == initial.end() || it->second != row) delta.emplace(key, row);
    }
    // No map rows here. They will be merged exactly once by the destination
    // World. Keep the stock parent even for a new clone with no overrides.
    auto out = header(plan);
    for (auto& spec : families) {
      std::string file;
      for (auto word : {2, 0, 0}) wire::Word(file, word);
      if (!wire::Merge(file, wire::encode(Source{}, delta, spec.kind), spec.kind) ||
          file.size() > UINT32_MAX) return {};
      wire::Word(out, static_cast<uint32_t>(file.size()));
      out += file;
    }
    return out;
  }

  inline std::optional<Database> decode(const packages::Plan& plan, std::string_view bytes) {
    auto prefix = header(plan);
    if (!bytes.starts_with(prefix)) return {};
    bytes.remove_prefix(prefix.size());
    Database rows;
    for (auto& spec : families) {
      uint32_t size;
      if (bytes.size() < sizeof(size)) return {};
      memcpy(&size, bytes.data(), sizeof(size));
      bytes.remove_prefix(sizeof(size));
      if (size > bytes.size()) return {};
      std::string file(bytes.substr(0, size));
      bytes.remove_prefix(size);
      if (!wire::Merge(file, {}, spec.kind, nullptr, &rows)) return {};
    }
    if (!bytes.empty()) return {};
    return rows;
  }
} // namespace objects::snapshot
