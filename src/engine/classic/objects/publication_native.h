#pragma once
#include "objects/database.h"
#include <cstddef>
#include <map>
#include <vector>

namespace classic::publication {
  using Ptr = size_t;
  using objects::Kind;
  // Item names and tooltips live in the same keyed cache as units.
  constexpr Kind profileKind(Kind kind) { return kind == Kind::Item ? Kind::Unit : kind; }
  bool install();
  bool acceptsVersion(int version);
  Ptr find(Kind kind, int id);
  Ptr peekProfile(Kind kind, int id);
  Ptr loadProfile(Kind kind, int id);

  struct Record {
    Kind kind;
    int id;
    Ptr body = 0, ui = 0;
  };

  // ID -> one-based distance from the end of the custom rows, or zero if unknown.
  using Units = std::map<int, int>;
  bool rebuild(const Units& units, std::vector<Record>& batch,
               std::vector<Record>& refresh);
}
