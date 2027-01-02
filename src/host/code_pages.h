#pragma once

#include "host/build.h"

bool PrepareDeferredCodePages(const host::HostBuild& build) noexcept;
void AbandonDeferredCodePages() noexcept;
