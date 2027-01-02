#pragma once

#include <cstddef>

namespace host {

bool MaterializeCode(const void* address, std::size_t size) noexcept;

}  // namespace host
