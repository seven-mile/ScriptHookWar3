#pragma once
#include "packages/plan.h"
namespace classic {
  bool bindCasc(size_t fileExists, size_t fileRead, size_t fileAlloc);
  void bindArchive(size_t open, size_t close);
  bool mountAssets(const packages::Plan& plan);
  void unmountAssets();
  const packages::Plan* loadingPlan();
  const packages::Plan& sessionPlan();
} // namespace classic