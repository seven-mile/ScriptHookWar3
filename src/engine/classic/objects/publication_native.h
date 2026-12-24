#pragma once
#include <cstddef>
#include <map>
#include <vector>

namespace classic::publication {
  using Ptr = size_t;
  bool install();
  Ptr find(int kind, int id);
  Ptr peekProfile(int kind, int id);
  Ptr loadProfile(int kind, int id);

  struct Record {
    int kind, id;
    Ptr body = 0, ui = 0;
  };

  // ID -> one-based distance from the end of the custom rows, or zero if unknown.
  using Units = std::map<int, int>;
  bool rebuild(const Units& units, std::vector<Record>& batch,
               std::vector<Record>& refresh);
}
