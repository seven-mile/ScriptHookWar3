#include "pch.h"
#include "host/code_pages.h"
#include "host/host_adapter.h"
#include "host/startup.h"

#include <atomic>
#include <cstdint>

#ifdef _M_X64
#include "host/builds.inc"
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

const host::HostBuild* MatchHostBuild() noexcept {
  const auto image = client::identify(GetModuleHandleW(nullptr));
  for (const auto& build : host::catalog::builds) {
    if (image == build.host)
      return &build;
  }
  return nullptr;
}

#endif

}  // namespace

bool StartHostAdapter() noexcept {
#ifdef _M_X64
  State prior = State::Idle;
  if (!g_state.compare_exchange_strong(prior, State::Preparing,
                                       std::memory_order_acq_rel))
    return prior == State::Active;

  const host::HostBuild* build = MatchHostBuild();
  if (!build) {
    g_state.store(State::Inactive, std::memory_order_release);
    return false;
  }

  if (!host::PrepareDeferredCodePages(*build)) {
    g_state.store(State::Failed, std::memory_order_release);
    return false;
  }
  if (!PrepareStartupEnvironment(*build)) {
    host::AbandonDeferredCodePages();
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
