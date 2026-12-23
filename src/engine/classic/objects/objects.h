#pragma once
#include "objects/source.h"
#include "packages/plan.h"

namespace classic {
  void objectSessionEnd();
  size_t openSheet(const char* path);
  bool buildFile(const objects::Source&, const objects::Database&, objects::Kind,
                 const std::string& baseline, std::string& bytes, void* file);
  bool activateSource(const objects::Source&, const objects::Database&, const objects::ByKind<std::string>& map);
  void restoreSource();
  enum class Publication { Rejected, Applied, Fault };
  // Game thread, outside Lua callbacks. Reevaluate against this World's baseline.
  Publication publish(const packages::Plan& plan, const objects::Database& runtime = {});
  Publication publishRecords(const objects::Source&, const objects::Candidate&,
                             const objects::ByKind<std::string>& map);
}
