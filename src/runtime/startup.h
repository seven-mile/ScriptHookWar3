#pragma once

#include "runtime/build.h"

// Installs process-wide startup handling for one exact runtime descriptor.
bool PrepareStartupEnvironment(const runtime::RuntimeBuild& build) noexcept;
