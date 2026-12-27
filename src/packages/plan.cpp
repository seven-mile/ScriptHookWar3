#include "packages/plan.h"
#include <toml++/toml.hpp>
#define NOMINMAX
#include <windows.h>
#include <charconv>
#include <fstream>
#include <stdexcept>
#include <algorithm>

namespace packages {
  namespace {
    namespace fs = std::filesystem;
    using Error = std::runtime_error;
    using Version = std::array<unsigned, 3>;
    Version parse(std::string_view v) {
      Version result{};
      for (int i = 0; i < 3; i++) {
        auto pos = v.find('.');
        if (v.empty() || (pos == v.npos) != (i == 2))
          throw Error("expected major.minor.patch");
        auto word = v.substr(0, pos);
        auto end = word.data() + word.size();
        auto r = std::from_chars(word.data(), end, result[i]);
        if (r.ec != std::errc{} || r.ptr != end || (word.size() > 1 && word[0] == '0'))
          throw Error("invalid version");
        if (i < 2)
          v.remove_prefix(pos + 1);
      }
      return result;
    }
    void id(std::string_view name) {
      if (name.empty() || name.size() > 48 ||
          name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != name.npos)
        throw Error("expected 1-48 lowercase ASCII letters, digits, _ or - in " +
                    std::string(name));
    }
    bool regular(const fs::path& file) {
      if (fs::is_symlink(file))
        throw Error("symlink in package");
      if (!fs::exists(file))
        return false;
      if (!fs::is_regular_file(file))
        throw Error("expected regular file");
      return true;
    }
    std::string read(const fs::path& file, size_t max = 256 * 1024) {
      std::ifstream in(file, std::ios::binary | std::ios::ate);
      auto n = in.tellg();
      if (!in || n < 0 || size_t(n) > max)
        throw Error("unreadable or oversized file: " + file.filename().string());
      std::string bytes(size_t(n), '\0');
      if (!in.seekg(0).read(bytes.data(), n))
        throw Error("short read");
      return bytes;
    }
    void jassSources(Package& p, const toml::table& table, const fs::path& dir, size_t& budget) {
      const auto files = table["sources"].as_array();
      if (!files || files->empty() || files->size() > 128 || fs::is_symlink(dir))
        throw Error("expected 1-128 sources under jass/");
      for (const auto& [key, value] : table) {
        if (key.str() == "sources") continue;
        if (key.str() != "init") throw Error("unknown jass key " + std::string(key.str()));
        p.jassInit = value.value_or(std::string{});
        if (p.jassInit.empty() || p.jassInit == "main" || p.jassInit == "config" ||
            p.jassInit.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") == 0 ||
            p.jassInit.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") !=
                p.jassInit.npos)
          throw Error("expected JASS initializer name");
      }
      std::set<std::string> unique;
      for (const auto& item : *files) {
        auto name = item.value_or(std::string{});
        if (name.size() <= 2 || !name.ends_with(".j") ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") != name.npos ||
            !regular(dir / name))
          throw Error("expected JASS filename under jass/");
        auto key = name;
        for (char& c : key) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (!unique.insert(key).second) throw Error("duplicate JASS source " + name);
        auto bytes = read(dir / name, std::min<size_t>(budget, 256 * 1024));
        budget -= bytes.size();
        if (bytes.starts_with("\xef\xbb\xbf")) bytes.erase(0, 3);
        if (bytes.empty() || bytes.find('\0') != bytes.npos ||
            !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), int(bytes.size()), nullptr, 0))
          throw Error("expected UTF-8 JASS source " + name);
        p.jass.push_back({"SHW3\\" + p.id + "\\" + name, std::move(bytes)});
      }
    }

    struct Node {
      Package pkg;
      std::map<std::string, std::string> required, optional;
      std::set<std::string> before, after;
    };
    Node manifest(const fs::path& dir, size_t& budget) {
      auto root = toml::parse(read(dir / "mod.toml", 64 * 1024));
      Node n;
      auto& p = n.pkg;
      p.id = root["id"].value_or(std::string{});
      id(p.id);
      p.version = root["version"].value_or(std::string{});
      parse(p.version);
      for (auto& [key, val] : root) {
        auto k = key.str();
        if (k == "id" || k == "version")
          continue;
        if (k == "jass" && val.is_table()) {
          jassSources(p, *val.as_table(), dir / "jass", budget);
          continue;
        }
        if (k == "before" || k == "after") {
          auto a = val.as_array();
          if (!a)
            throw Error("order hints must be arrays");
          for (auto& item : *a) {
            auto other = item.value_or(std::string{});
            id(other);
            (k == "before" ? n.before : n.after).insert(other);
          }
          continue;
        }
        if ((k != "requires" && k != "optional" && k != "assets" && k != "modules") ||
            !val.is_table())
          throw Error("unknown or malformed manifest key " + std::string(k));
        for (auto& [name, value] : *val.as_table()) {
          auto alias = std::string(name.str());
          id(alias);
          auto spec = value.value_or(std::string{});
          if (spec.empty())
            throw Error("expected nonempty string for " + alias);
          if (k == "modules") {
            if (!spec.ends_with(".lua") ||
                spec.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") !=
                    spec.npos)
              throw Error("expected module filename under lua/");
            auto dirLua = dir / "lua";
            if (fs::is_symlink(dirLua) || !regular(dirLua / spec))
              throw Error("missing module " + alias);
            if (p.modules.size() >= 128)
              throw Error("too many modules");
            p.modules.emplace(alias, read(dirLua / spec));
          } else if (k == "assets") {
            if (spec.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-/") !=
                spec.npos)
              throw Error("invalid asset path " + spec);
            auto path = dir / "assets";
            if (!fs::is_directory(path) || fs::is_symlink(path))
              throw Error("invalid assets directory");
            fs::path relative(spec);
            if (relative.is_absolute() || relative.has_root_name())
              throw Error("expected relative asset path");
            for (auto& part : relative) {
              if (part == "." || part == ".." || part.empty())
                throw Error("invalid asset path component");
              path /= part;
              if (fs::is_symlink(path))
                throw Error("asset symlink");
            }
            auto ext = path.extension().string();
            if (!regular(path) || ext.empty() || ext.size() > 12)
              throw Error("missing asset " + spec);
            auto bytes = read(path, std::min<size_t>(budget, 16 * 1024 * 1024));
            if (bytes.empty())
              throw Error("empty asset " + spec);
            budget -= bytes.size();
            p.assets.emplace(alias, Asset{"SHW3\\" + p.id + "\\" + alias + ext, std::move(bytes)});
          } else {
            if (spec != "*")
              parse(spec.starts_with(">=") ? spec.substr(2) : spec);
            (k == "requires" ? n.required : n.optional).emplace(alias, spec);
          }
        }
      }
      for (size_t i = 0; i < stages.size(); ++i)
        if (regular(dir / stages[i]))
          p.scripts[i] = read(dir / stages[i]);
      if (regular(dir / "main.lua"))
        p.main = read(dir / "main.lua");
      if (regular(dir / "objects.lua"))
        throw Error("use data.lua in a manifest package");
      return n;
    }
  } // namespace
  bool present(const std::filesystem::path& root) {
    try {
      if (!fs::exists(root))
        return false;
      for (auto& d : fs::directory_iterator(root))
        if (!d.is_symlink() && d.is_directory() &&
            fs::exists(d.path() / "mod.toml"))
          return true;
      return false;
    } catch (...) {
      return true;
    }
  }
  Plan discover(const std::filesystem::path& root) {
    if (!fs::exists(root))
      return {};
    size_t budget = 64 * 1024 * 1024;
    std::map<std::string, Node> nodes;
    for (auto& d : fs::directory_iterator(root)) {
      if (d.is_symlink() || !d.is_directory())
        continue;
      auto dir = d.path();
      Node n;
      try {
        if (!regular(dir / "mod.toml"))
          continue;
        n = manifest(dir, budget);
        auto key = n.pkg.id;
        if (!nodes.emplace(key, std::move(n)).second)
          throw Error("duplicate package " + key);
      } catch (const std::exception& e) {
        throw Error(dir.filename().string() + ": " + e.what());
      }
    }
    std::map<std::string, std::set<std::string>> outgoing;
    std::map<std::string, size_t> degree;
    auto edge = [&](const std::string& a, const std::string& b) {
      if (nodes.contains(a) && nodes.contains(b) && outgoing[a].insert(b).second)
        ++degree[b];
    };
    for (auto& [name, n] : nodes) {
      degree.try_emplace(name, 0);
      for (auto& [dep, rule] : n.required)
        if (n.optional.contains(dep))
          throw Error(name + ": duplicate dependency " + dep);
      for (auto deps : {&n.required, &n.optional})
        for (auto& [dep, rule] : *deps) {
          auto it = nodes.find(dep);
          if (it == nodes.end()) {
            if (deps == &n.optional)
              continue;
            throw Error(name + " requires missing " + dep);
          }
          auto& version = it->second.pkg.version;
          if (rule != "*" &&
              (rule.starts_with(">=") ? parse(version) < parse(rule.substr(2)) : version != rule))
            throw Error(name + " needs " + dep + " " + rule + ", found " + version);
          edge(dep, name);
          n.pkg.imports.insert(dep);
        }
      for (auto& a : n.before)
        edge(name, a);
      for (auto& a : n.after)
        edge(a, name);
    }
    std::set<std::string> ready;
    for (auto& [name, count] : degree)
      if (!count)
        ready.insert(name);
    Plan plan;
    while (!ready.empty()) {
      auto name = *ready.begin();
      ready.erase(ready.begin());
      plan.push_back(std::move(nodes.at(name).pkg));
      for (auto& other : outgoing[name])
        if (!--degree.at(other))
          ready.insert(other);
    }
    if (plan.size() != nodes.size()) {
      std::string blocked;
      for (auto& [name, count] : degree)
        if (count)
          blocked += " " + name;
      throw Error("dependency cycle blocks" + blocked);
    }
    return plan;
  }
} // namespace packages
