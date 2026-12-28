#include "pch.h"
#include "runtime/runtime_adapter.h"
#include "runtime/startup.h"

#include <atomic>
#include <cstdint>

#ifdef _M_X64
#include "runtime/builds.inc"
#endif

namespace {

enum class State : std::uint32_t {
  Idle,
  Preparing,
  Active,
  Inactive,
  Failed,
};

std::atomic<State> g_state{State::Idle};

#ifdef _M_X64

bool MatchesImageIdentity(HMODULE module,
                          const runtime::ImageIdentity& identity) noexcept {
  if (!module) return false;
  const auto address = reinterpret_cast<std::uintptr_t>(module);
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(address);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 ||
      dos->e_lfanew >= 0x1000)
    return false;
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
      address + static_cast<std::uintptr_t>(dos->e_lfanew));
  if (nt->Signature != IMAGE_NT_SIGNATURE ||
      nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
      nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
    return false;
  return nt->FileHeader.TimeDateStamp == identity.timestamp &&
         nt->OptionalHeader.SizeOfImage == identity.imageSize;
}

const runtime::RuntimeBuild* MatchRuntimeBuild() noexcept {
  for (const auto& build : runtime::catalog::builds) {
    if (MatchesImageIdentity(GetModuleHandleW(build.host.module),
                             build.host))
      return &build;
  }
  return nullptr;
}

#endif

}  // namespace

bool StartRuntimeAdapter() noexcept {
#ifdef _M_X64
  State prior = State::Idle;
  if (!g_state.compare_exchange_strong(prior, State::Preparing,
                                       std::memory_order_acq_rel))
    return prior == State::Active;

  const runtime::RuntimeBuild* build = MatchRuntimeBuild();
  if (!build) {
    g_state.store(State::Inactive, std::memory_order_release);
    return false;
  }

  if (!PrepareStartupEnvironment(*build)) {
    g_state.store(State::Failed, std::memory_order_release);
    return false;
  }

  g_state.store(State::Active, std::memory_order_release);
  return true;
#else
  g_state.store(State::Inactive, std::memory_order_release);
  return false;
#endif
}

bool RuntimeAdapterActive() noexcept {
  return g_state.load(std::memory_order_acquire) == State::Active;
}
