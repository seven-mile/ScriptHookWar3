#pragma once

#include "runtime/build.h"

// Starts one exact host build through its versioned startup work queue.
bool PrepareStartupEnvironment(const runtime::RuntimeBuild& build) noexcept;
