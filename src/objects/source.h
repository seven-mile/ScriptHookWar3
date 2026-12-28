#pragma once
#include "objects/database.h"
#include <functional>
#include <optional>
#include <vector>

namespace objects {
  struct Changes {
    std::set<Key> added, removed, rebased, modified;
    // One hop only, including both old and new references. Never recursively expand.
    std::set<Key> consumers;
  };

  // Immutable for the entire evaluation, including every reload in the same
  // world.
  struct Source {
    Database map;
    std::map<Kind, std::set<std::string>> ids;
    using Row = std::map<std::string, std::string, std::less<>>;
    using Sheet = std::map<std::string, Row, std::less<>>;
    std::map<std::string, Sheet> tables;
    using Read = std::function<std::string(const std::string&)>;
    using ReadSheet = std::function<bool(const std::string&, Sheet&, bool)>;
    // A native TXT loader can supply the already split components. Preserve
    // them for indexed fields instead of reparsing commas and quotes.
    using Profile = std::map<std::string, std::map<std::string, std::vector<std::string>>>;
    Profile profileValues;
    struct Backend {
      ReadSheet sheet;
      bool (*profiles)(Profile&);
    };
    static bool applicable(Kind, const Row&);
    bool load(const Read& read, const Backend* backend = nullptr);
    bool occupied(const Database&, const std::string& id) const;
    std::string baseId(const Database& edits, const Key& key) const;
    Definition effective(const Database& edits, const Key& key) const;
    std::optional<Value> stock(Key key, const Field& field) const;
    std::optional<Value> get(const Database& edits, Key key, const Field& field) const;
  };
  // A candidate owns its edits. Dropping it leaves the previous layers intact.
  // Runtime fields are final values, not callbacks to replay on the next base.
  struct Candidate {
    Database edits;
    Changes changes;
    // Edges run from the consumer to the referenced object.
    using Edge = std::pair<Key, Key>;
    std::vector<Edge> removedEdges, addedEdges;
    // Within a World, registered keys keep their family and stock parent.
    bool preservesIdentities(const Source& source, const Database& live) const;
  };
  // One per World. Always prepare against the same frozen Source and live
  // database. Only accept a candidate after successful native publication.
  class ReferenceIndex {
    struct Column {
      Field field;
      Kind target;
      bool repeated, list;
    };
    ByKind<std::vector<Column>> columns;
    std::map<Key, std::set<Key>> incoming;
    bool ready = false;
    void build(const Source&, const Database&);
    std::set<Key> targets(const Source&, const Database&, const Key&) const;

  public:
    Candidate prepare(const Source&, const Database& live, Database stage,
                      const Database& runtime = {});
    void accept(Database& live, Candidate&&);
  };
} // namespace objects
