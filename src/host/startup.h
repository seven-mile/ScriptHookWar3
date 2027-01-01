#pragma once

#include "host/build.h"

// Starts one exact host build through its versioned startup work queue.
bool PrepareStartupEnvironment(const host::HostBuild& build) noexcept;
