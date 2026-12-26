#pragma once
#include "objects/source.h"
#include "objects/rawcode.h"
#include <bit>
#include <cstring>

// Classic v2 object files. Works on little-endian hosts without a live engine.
namespace objects::wire {
using Id = uint32_t;
struct Record {
  uint32_t id;
  bool patch;
  std::string bytes;
};
using Records = std::vector<Record>;
inline void Word(std::string& out, uint32_t n) { out.append(reinterpret_cast<const char*>(&n), 4); }

// Walk both v2 lists. Capture raw overrides only during baseline creation.
inline bool Merge(std::string& bytes, const Records& records, Kind objectKind, Id* custom = nullptr,
                  objects::Database* rows = nullptr, bool overlay = false) {
  const bool indexed = family(objectKind).encoding == FieldEncoding::LevelColumn;
  size_t pos = 0, countAt = 0;
  auto next = [&](Id& word) {
    if (bytes.size() - pos < 4)
      return false;
    memcpy(&word, bytes.data() + pos, 4);
    pos += 4;
    return true;
  };
  Id version, count, originals{};
  if (!next(version) || version != 2)
    return false;
  std::set<Id> used;
  // A parent appearing in a custom record does not occupy its own stock row.
  // Replacement is keyed by the target identity and retains the original slot.
  std::map<Id, const Record*> pending;
  if (overlay)
    for (auto& r : records)
      if (!pending.emplace(r.id, &r).second)
        return false;
  for (int list = 0; list < 2; ++list) {
    countAt = pos;
    if (!next(count) || count > 65535)
      return false;
    if (!list)
      originals = count;
    for (Id i = 0; i < count; ++i) {
      auto start = pos;
      Id base, id, fields;
      if (!next(base) || !next(id) || !next(fields))
        return false;
      auto target = id ? id : base;
      if ((overlay || rows) &&
          (!target || !base || bool(list) != bool(id) || !used.insert(target).second))
        return false;
      objects::Definition* row = nullptr;
      if (rows) {
        row = &(*rows)[{objectKind, rawcode::fromWire(id ? id : base)}];
        if (id)
          row->base = rawcode::fromWire(base);
      }
      if (!overlay && !rows) {
        used.insert(base);
        used.insert(id);
      }
      for (Id j = 0; j < fields; ++j) {
        Id key, kind, value, end, level = 0, column = 0;
        if (!next(key) || !next(kind) || kind > 3)
          return false;
        if (indexed && (!next(level) || !next(column)))
          return false;
        objects::Value v;
        v.type = static_cast<objects::Value::Type>(kind);
        if (kind == 3) {
          auto zero = bytes.find('\0', pos);
          if (zero == std::string::npos)
            return false;
          if (row)
            v.data = bytes.substr(pos, zero - pos);
          pos = zero + 1;
        } else if (!next(value))
          return false;
        if (row) {
          if (!kind)
            v.data = std::bit_cast<int32_t>(value);
          else if (kind != 3)
            v.data = std::bit_cast<float>(value);
          if (!row->fields.emplace(objects::Field{rawcode::fromWire(key), int(level), int(column)}, std::move(v))
                   .second)
            return false;
        }
        if (!next(end))
          return false;
      }
      if (auto it = pending.find(target); it != pending.end()) {
        auto& replacement = *it->second;
        if (replacement.bytes.compare(0, 8, bytes, start, 8) != 0)
          return false;
        bytes.replace(start, pos - start, replacement.bytes);
        pos = start + replacement.bytes.size();
        pending.erase(it);
      }
    }
  }
  if (pos != bytes.size())
    return false;
  std::string patches;
  for (auto& r : records) {
    if (overlay && !pending.contains(r.id))
      continue;
    if (used.contains(r.id))
      return false;
    if (r.patch) {
      patches += r.bytes;
      ++originals;
    } else {
      bytes += r.bytes;
      ++count;
    }
  }
  if (originals > 65535 || count > 65535)
    return false;
  memcpy(bytes.data() + 4, &originals, 4);
  memcpy(bytes.data() + countAt, &count, 4);
  if (custom)
    *custom = count;
  bytes.insert(countAt, patches);
  return true;
}

inline Records encode(const objects::Source& source, const objects::Database& data, Kind objectKind) {
  const bool indexed = family(objectKind).encoding == FieldEncoding::LevelColumn;
  Records out;
  for (const auto& [key, edits] : data) {
    if (key.kind != objectKind ||
        (edits.base.empty() && edits.fields.empty()))
      continue;
    auto row = source.effective(data, key);
    // An empty custom W3A record can fail to materialize in the native
    // Reader. Emit one inherited value without changing the logical edit.
    // Snapshot encoding has no stock tables and keeps the sparse row.
    if (objectKind == Kind::Ability && !row.base.empty() && row.fields.empty()) {
      if (auto levels = source.stock({objectKind, row.base}, {"alev"}))
        row.fields.emplace(Field{"alev"}, *levels);
    }
    auto id = rawcode::toWire(key.id);
    Record r{id, row.base.empty()};
    Word(r.bytes, r.patch ? id : rawcode::toWire(row.base));
    Word(r.bytes, r.patch ? 0 : id);
    Word(r.bytes, static_cast<Id>(row.fields.size()));
    for (const auto& [field, value] : row.fields) {
      Word(r.bytes, rawcode::toWire(field.id));
      Word(r.bytes, value.type);
      if (indexed) {
        Word(r.bytes, field.level);
        Word(r.bytes, field.column);
      }
      if (auto s = std::get_if<std::string>(&value.data))
        r.bytes.append(s->c_str(), s->size() + 1);
      else if (auto f = std::get_if<float>(&value.data))
        Word(r.bytes, std::bit_cast<Id>(*f));
      else
        Word(r.bytes, std::get<int32_t>(value.data));
      Word(r.bytes, r.patch ? 0 : id);
    }
    out.push_back(std::move(r));
  }
  return out;
}
} // namespace objects::wire
