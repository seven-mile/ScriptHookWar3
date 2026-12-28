#include "objects/source.h"
#include "objects/schema.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <string_view>

namespace objects {
  namespace {
    using Text = std::string_view;
    std::string lower(Text t) {
      std::string s(t);
      for (auto& c : s)
        if (c >= 'A' && c <= 'Z')
          c += 'a' - 'A';
      return s;
    }
    Text take(Text& t, char sep) {
      auto pos = t.find(sep);
      auto r = t.substr(0, pos);
      t = pos == Text::npos ? Text{} : t.substr(pos + 1);
      return r;
    }
    Text trim(Text t) {
      auto i = t.find_first_not_of(" \t\r");
      return i == Text::npos ? Text{} : t.substr(i, t.find_last_not_of(" \t\r") - i + 1);
    }
    template <class T> bool number(Text t, T& n) {
      if (t.empty())
        return false;
      auto r = std::from_chars(t.data(), t.data() + t.size(), n);
      return r.ec == std::errc{} && r.ptr == t.data() + t.size();
    }
    std::string decode(Text t) {
      if (t.size() >= 2 && t.front() == '"' && t.back() == '"')
        t = t.substr(1, t.size() - 2);
      std::string out;
      for (size_t i = 0; i < t.size(); ++i) {
        out += t[i];
        if (t[i] == '"' && i + 1 < t.size() && t[i + 1] == '"')
          ++i;
      }
      return out;
    }
    // SLK coordinates carry across records. Doubled semicolons are data.
    bool sheet(Text input, Source::Sheet& out, bool metadata = false) {
      std::map<int, std::string> header;
      std::map<int, Source::Row> grid;
      int x = 0, y = 0;
      while (!input.empty()) {
        auto line = trim(take(input, '\n'));
        // Excel writes coordinates on an F record followed by C;K...
        // in 1.31 balance layers. Formatting records never supply data.
        const bool cellRecord = line.starts_with("C;");
        if (!cellRecord && !line.starts_with("F;"))
          continue;
        line.remove_prefix(2);
        while (!line.empty()) {
          if (cellRecord && line.front() == 'K') {
            line.remove_prefix(1);
            std::string cell;
            while (!line.empty()) {
              auto c = line.front();
              line.remove_prefix(1);
              if (c == ';') {
                if (!line.starts_with(';'))
                  break;
                line.remove_prefix(1);
              }
              cell += c;
            }
            if (x <= 0 || y <= 0)
              return false;
            if (y == 1)
              header[x] = lower(decode(cell));
            else if (header.contains(x))
              grid[y][header.at(x)] = decode(cell);
          } else {
            auto p = take(line, ';');
            if (p.starts_with('X') && !number(p.substr(1), x))
              return false;
            if (p.starts_with('Y') && !number(p.substr(1), y))
              return false;
          }
        }
      }
      if (!header.contains(1))
        return false;
      for (auto& [i, row] : grid) {
        auto it = row.find(header.at(1));
        if (it != row.end() && (metadata ? !it->second.empty() : it->second.size() == 4)) {
          auto id = it->second;
          out.insert_or_assign(id, std::move(row));
        }
      }
      return !out.empty();
    }
    // Profile values preserve significant spaces. Duplicate keys in one
    // source select the first entry (e.g. AIaa and AIdd in ItemAbilityStrings).
    void profile(Text input, Source::Sheet& out) {
      Source::Sheet local;
      Source::Row* current = nullptr;
      if (input.starts_with("\xef\xbb\xbf"))
        input.remove_prefix(3);
      while (!input.empty()) {
        auto raw = take(input, '\n');
        if (raw.ends_with('\r'))
          raw.remove_suffix(1);
        auto line = trim(raw);
        if (line.empty() || line.starts_with("//"))
          continue;
        if (line.front() == '[') {
          current = line.size() == 6 && line.back() == ']' ? &local[std::string(line.substr(1, 4))]
                                                           : nullptr;
        } else if (current && line.find('=') != Text::npos) {
          auto name = lower(trim(take(line, '=')));
          current->try_emplace(name, raw.substr(raw.find('=') + 1));
        }
      }
      for (auto& [id, row] : local)
        for (auto& [key, value] : row)
          out[id][key] = std::move(value);
    }
    std::optional<std::string> component(Text t, int index) {
      if (index < 0)
        return std::string(t);
      bool quoted = false;
      for (size_t i = 0; i <= t.size(); ++i) {
        if (i < t.size() && t[i] == '"')
          quoted = !quoted;
        if (i == t.size() || (!quoted && t[i] == ',')) {
          if (!index--)
            return decode(t.substr(0, i));
          if (i == t.size())
            break;
          t.remove_prefix(i + 1);
          i = size_t(-1);
        }
      }
      return {};
    }
    Text col(const Source::Row& row, Text field) {
      auto it = row.find(field);
      return it == row.end() ? Text{} : Text(it->second);
    }
  } // namespace
  bool Source::applicable(Kind kind, const Row& row) {
    if (kind == Kind::Item) return col(row, "useitem") == "1";
    if (kind != Kind::Unit || col(row, "useitem") != "1") return true;
    return col(row, "useunit") == "1" || col(row, "usehero") == "1" ||
           col(row, "usebuilding") == "1";
  }

  bool Source::load(const Read& read, const Backend* backend) {
    auto loadTable = [&](const std::string& path, Sheet& out, bool metadata) {
      return backend ? backend->sheet(path, out, metadata) : sheet(read(path + ".slk"), out, metadata);
    };
    std::set<std::string> loaded;
    auto required = [&](const std::string& name, bool metadata) {
      return !loaded.insert(name).second ||
             loadTable("Units\\" + name, tables[name], metadata);
    };
    for (const auto& spec : families)
      if (!required(spec.metadata, true) || !required(spec.data, false)) return false;
    for (auto name : {"UnitUI", "UnitBalance", "UnitWeapons", "UnitAbilities"})
      if (!required(name, false)) return false;
    // Additional catalogs are discoverable even without an editing adapter.
    for (auto family : {"AbilityBuff", "UpgradeEffect", "Destructable", "Doodad"}) {
      std::string name = std::string(family) + "MetaData";
      auto file = std::string(name == "DoodadMetaData" ? "Doodads\\" : "Units\\") + name;
      Sheet extra;
      if (loadTable(file, extra, true))
        tables.emplace(name, std::move(extra));
    }
    if (backend && !backend->profiles(profileValues)) return false;
    for (const auto& spec : families) {
      auto kind = spec.kind;
      for (auto& [id, row] : tables[spec.data])
        ids[kind].insert(id);
      if (backend) continue;
      auto& p = tables[spec.profile];
      if (kind == Kind::Item) {
        for (auto suffix : {"Func.txt", "Strings.txt"})
          profile(read(std::string("Units\\Item") + suffix), p);
        continue;
      }
      for (auto prefix :
           {"Common", "Human", "Orc", "Undead", "NightElf", "Neutral", "Campaign", "Item"})
        for (auto suffix : {"Func.txt", "Strings.txt"})
          profile(read(std::string("Units\\") + prefix + spec.txtPrefix + suffix), p);
    }
    return true;
  }
  std::string Source::baseId(const Database& edits, const Key& key) const {
    auto base = key.id;
    for (const auto* layer : {&edits, &map}) {
      auto it = layer->find(key);
      if (it != layer->end() && !it->second.base.empty()) {
        base = it->second.base;
        break;
      }
    }
    auto known = ids.find(key.kind);
    return known != ids.end() && known->second.contains(base) ? base : std::string{};
  }

  Definition Source::effective(const Database& edits, const Key& key) const {
    Definition out;
    if (auto i = map.find(key); i != map.end())
      out = i->second;
    if (auto i = edits.find(key); i != edits.end()) {
      if (!i->second.base.empty())
        out.base = i->second.base;
      for (auto& [field, value] : i->second.fields)
        out.fields[field] = value;
    }
    return out;
  }
  std::optional<Value> Source::stock(Key k, const Field& f) const {
    const auto& spec = family(k.kind);
    auto meta = tables.find(spec.metadata);
    if (meta == tables.end() || !meta->second.contains(f.id))
      return {};
    auto& m = meta->second.at(f.id);
    if (!applicable(k.kind, m)) return {};
    std::string table(col(m, "slk"));
    bool prof = table == "Profile";
    if (prof)
      table = spec.profile;
    auto t = tables.find(table);
    if ((!prof || profileValues.empty()) && (t == tables.end() || !t->second.contains(k.id)))
      return {};
    int repeat = 0, data = 0, index = -1;
    number(col(m, "repeat"), repeat);
    number(col(m, "data"), data);
    number(col(m, "index"), index);
    if (data != f.column || bool(repeat) != (f.level > 0))
      return {};
    auto field = lower(col(m, "field"));
    if (k.kind == Kind::Ability) {
      auto& abilities = tables.at("AbilityData");
      if (!abilities.contains(k.id))
        return {};
      auto& row = abilities.at(k.id);
      auto specific = col(m, "usespecific");
      if (!specific.empty() && specific != "_") {
        bool valid = false;
        while (!specific.empty()) {
          auto id = trim(take(specific, ','));
          if (id == k.id || id == col(row, "code"))
            valid = true;
        }
        if (!valid)
          return {};
      }
      if (data > 0 && data <= 26)
        field += char('a' + data - 1);
      if (repeat && !prof) field += std::to_string(f.level);
    }
    if (prof && repeat) index = f.level - 1;
    std::optional<std::string> value;
    if (prof && !profileValues.empty()) {
      auto section = profileValues.find(k.id);
      if (section == profileValues.end()) return {};
      auto it = section->second.find(field);
      if (it == section->second.end()) return {};
      const auto& parts = it->second;
      if (index >= 0) {
        if (size_t(index) >= parts.size()) return {};
        value = parts[index];
      } else {
        value.emplace();
        for (size_t n = 0; n < parts.size(); ++n) {
          if (n) *value += ',';
          *value += parts[n];
        }
      }
    } else {
      auto& row = t->second.at(k.id);
      if (!row.contains(field)) return {};
      value = component(row.at(field), prof ? index : -1);
    }
    if (!value || *value == "_" || *value == "-")
      return {};
    auto type = col(m, "type");
    if (type == "int" || type == "bool") {
      int32_t n;
      if (number(*value, n))
        return Value{Value::Integer, n};
      return {};
    }
    if (type == "real" || type == "unreal") {
      float n;
      if (number(*value, n) && std::isfinite(n))
        return Value{type == "real" ? Value::Real : Value::Unreal, n};
      return {};
    }
    return Value{Value::String, *value};
  }
  std::optional<Value> Source::get(const Database& edits, Key key, const Field& field) const {
    for (auto db : {&edits, &map}) {
      auto it = db->find(key);
      if (it == db->end())
        continue;
      auto& row = it->second;
      if (auto v = row.fields.find(field); v != row.fields.end())
        return v->second;
      // W3U/W3A inheritance selects a stock row. Re-entering the map or mod
      // layer under the parent's ID would incorrectly inherit sibling patches.
      if (!row.base.empty())
        return stock({key.kind, row.base}, field);
    }
    return stock(key, field);
  }

  std::set<Key> ReferenceIndex::targets(const Source& source, const Database& db, const Key& key) const {
    std::set<Key> result;
    // Upgrade Code is a string on disk. The effect in the same slot decides
    // whether it names an ability or a unit. A kind change can redirect an
    // edge even when the raw Code itself is unchanged.
    if (key.kind == Kind::Upgrade) {
      auto types = source.tables.find("UpgradeEffectMetaData");
      if (types != source.tables.end()) {
        for (int slot = 1; slot <= 4; ++slot) {
          auto value = [&](const char* prefix) -> std::string {
            auto v = source.get(db, key, {prefix + std::to_string(slot)});
            return v && v->type == Value::String ? std::get<std::string>(v->data) : std::string{};
          };
          auto code = value("gco");
          if (code.size() != 4) continue;
          auto effect = value("gef");
          for (auto& [_, row] : types->second) {
            if (col(row, "effectid") != effect || col(row, "datatype") != "Code") continue;
            auto type = describe(col(row, "type"));
            if (type.target)
              for (const auto& spec : families)
                if (Text(type.target) == spec.name) result.insert({spec.kind, code});
            break;
          }
        }
      }
    }
    int levels = 0;
    for (const auto& column : columns[key.kind]) {
      if (column.repeated && !levels) {
        auto count = source.get(db, key, {"alev"});
        levels = count && count->type == Value::Integer
            ? std::clamp(std::get<int32_t>(count->data), 1, 255) : 1;
      }
      auto field = column.field;
      for (int level = 1; level <= (column.repeated ? levels : 1); ++level) {
        if (column.repeated) field.level = level;
        auto v = source.get(db, key, field);
        if (!v || v->type != Value::String) continue;
        Text rest = std::get<std::string>(v->data);
        while (!rest.empty()) {
          auto ref = trim(take(rest, ','));
          if (ref.size() == 4) result.insert({column.target, std::string(ref)});
          if (!column.list) break;
        }
      }
    }
    return result;
  }

  void ReferenceIndex::build(const Source& source, const Database& live) {
    for (const auto& spec : families) {
      auto meta = source.tables.find(spec.metadata);
      if (meta == source.tables.end()) continue;
      for (const auto& [id, row] : meta->second) {
        if (!Source::applicable(spec.kind, row)) continue;
        auto type = describe(col(row, "type"));
        if (!type.target) continue;
        for (const auto& target : families) {
          if (Text(type.target) != target.name) continue;
          int repeat = 0, column = 0;
          number(col(row, "repeat"), repeat);
          number(col(row, "data"), column);
          columns[spec.kind].push_back({{id, 0, column}, target.kind, repeat != 0, type.list});
        }
      }
    }
    std::set<Key> keys;
    for (const auto& [kind, names] : source.ids)
      for (const auto& id : names) keys.insert({kind, id});
    for (auto db : {&source.map, &live})
      for (const auto& [key, _] : *db) keys.insert(key);
    for (const auto& key : keys)
      for (const auto& target : targets(source, live, key))
        incoming[target].insert(key);
    ready = true;
  }

  bool Source::occupied(const Database& db, const std::string& id) const {
    if (profileValues.contains(id)) return true;
    for (const auto& spec : families) {
      Key key{spec.kind, id};
      auto stock = ids.find(spec.kind);
      if ((stock != ids.end() && stock->second.contains(id)) ||
          map.contains(key) || db.contains(key))
        return true;
    }
    return false;
  }

  bool Candidate::preservesIdentities(const Source& source, const Database& live) const {
    if (!changes.removed.empty() || !changes.rebased.empty())
      return false;
    for (const auto& key : changes.added) {
      auto stock = source.ids.find(key.kind);
      if (stock == source.ids.end() || !stock->second.contains(edits.at(key).base))
        return false;
      // Profiles can be queried across families by rawcode alone. Reject
      // ambiguous new claims without invalidating old maps that reuse IDs.
      if (source.occupied(live, key.id)) return false;
      for (const auto& spec : families)
        if (spec.kind != key.kind && edits.contains({spec.kind, key.id}))
          return false;
    }
    return true;
  }

  Candidate ReferenceIndex::prepare(const Source& source, const Database& live, Database stage,
                                    const Database& runtime) {
    for (const auto& [key, patch] : runtime) {
      auto& row = stage[key];
      if (!patch.base.empty())
        row.base = patch.base;
      for (const auto& [field, value] : patch.fields)
        row.fields[field] = value;
    }
    Candidate next;
    next.edits = std::move(stage);
    auto& result = next.changes;
    std::set<Key> touched, changed;
    for (const auto& [key, row] : live) {
      auto it = next.edits.find(key);
      if (it == next.edits.end() || it->second != row) touched.insert(key);
    }
    for (const auto& [key, _] : next.edits)
      if (!live.contains(key)) touched.insert(key);
    if (touched.empty()) return next;
    if (!ready) build(source, live);

    for (const auto& key : touched) {
      // Preserve map overrides and explicit writes equal to stock values.
      auto a = source.effective(live, key), b = source.effective(next.edits, key);
      if (a == b) continue;
      changed.insert(key);
      if (a.base == b.base) result.modified.insert(key);
      else if (a.base.empty()) result.added.insert(key);
      else if (b.base.empty()) result.removed.insert(key);
      else result.rebased.insert(key);
      if (auto it = incoming.find(key); it != incoming.end())
        result.consumers.insert(it->second.begin(), it->second.end());
    }

    // get() only reads this row and immutable stock, including when a
    // derived row selects a parent. No untouched row can change its edges.
    for (const auto& key : touched) {
      auto old = targets(source, live, key);
      auto fresh = targets(source, next.edits, key);
      // The original scan visits the union of both row sets. A lookup can
      // still resolve stock data on the absent side (e.g. a Profile-only
      // name), but only rows present in each view belong in its index.
      auto ids = source.ids.find(key.kind);
      bool fixed = source.map.contains(key) || (ids != source.ids.end() && ids->second.contains(key.id));
      bool was = fixed || live.contains(key), now = fixed || next.edits.contains(key);
      for (const auto& target : old) {
        if (changed.contains(target)) result.consumers.insert(key);
        if (was && (!now || !fresh.contains(target))) next.removedEdges.emplace_back(key, target);
      }
      for (const auto& target : fresh) {
        if (changed.contains(target)) result.consumers.insert(key);
        if (now && (!was || !old.contains(target))) next.addedEdges.emplace_back(key, target);
      }
    }
    return next;
  }

  void ReferenceIndex::accept(Database& live, Candidate&& next) {
    for (const auto& [key, target] : next.removedEdges) {
      auto it = incoming.find(target);
      it->second.erase(key);
      if (it->second.empty()) incoming.erase(it);
    }
    for (const auto& [key, target] : next.addedEdges)
      incoming[target].insert(key);
    live.swap(next.edits);
  }
} // namespace objects
