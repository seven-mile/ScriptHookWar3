#pragma once
#include <cstddef>
#include <set>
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

  bool rebuild(const std::set<int>& units, const std::vector<Record>& batch,
               const std::vector<Record>& refresh);
}
