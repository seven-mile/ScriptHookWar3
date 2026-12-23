#pragma once
#include "objects/source.h"

namespace classic {
  void objectSessionEnd();
  // Game thread only, outside nested callbacks. Replaces source inputs;
  // callers still have to rebuild any materialized Definition/Profile.
  bool updateSource(objects::Database stage, const objects::Database& runtime, objects::Changes& out);
  bool buildFile(const objects::Source&, const objects::Database&, objects::Kind,
                 const std::string& baseline, std::string& bytes, void* file);
  bool parseSource(const std::string& bytes, void* file);
  bool activateSource(const objects::Source&, const objects::Database&, const objects::ByKind<std::string>& map, bool pin = false);
  void restoreSource();
  enum class Publication { Rejected, Applied, Fault };
  Publication publish(objects::Database stage, const objects::Database& runtime = {});
  Publication publishRecords(const objects::Source&, const objects::Candidate&,
                             const objects::ByKind<std::string>& map);
#ifdef SHW3_TEST_PUBLICATION
  bool requestPublication(bool boost);
  void testPublication();
#endif
#ifdef SHW3_TEST_CAMPAIGN
  bool copyFile(objects::Kind, bool (*)(void*, std::string&), std::string&);
#endif
#ifdef SHW3_TEST_SOURCE
  void testSource();
#endif
}
