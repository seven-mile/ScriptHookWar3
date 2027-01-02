#pragma once

#include "host/build.h"

namespace host {

bool PrepareDeferredCodePages(const HostBuild& build) noexcept;
void AbandonDeferredCodePages() noexcept;

}  // namespace host
