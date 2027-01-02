#pragma once

#include "host/materialize_code.h"

#include <detours/detours.h>

#include <cstddef>

namespace classic {

constexpr std::size_t kDetourPreparationBytes = 32;

inline LONG AttachDetour(PVOID* target, PVOID detour) noexcept {
  if (!target || !*target) return ERROR_INVALID_PARAMETER;
  if (!host::MaterializeCode(*target, kDetourPreparationBytes))
    return ERROR_ACCESS_DENIED;
  PVOID code = DetourCodeFromPointer(*target, nullptr);
  if (!code || (code != *target &&
                !host::MaterializeCode(code, kDetourPreparationBytes)))
    return ERROR_ACCESS_DENIED;
  return DetourAttach(target, detour);
}

}  // namespace classic
