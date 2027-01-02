#pragma once

#include <cstddef>

namespace host {

bool EnableDeferredCodePages() noexcept;
bool MaterializeCode(const void* address, std::size_t size) noexcept;

}  // namespace host
