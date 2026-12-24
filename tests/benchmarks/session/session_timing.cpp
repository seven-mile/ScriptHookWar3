#include "pch.h"
#include "engine/classic/adapter.h"
#include "engine/classic/objects/objects.h"
#include "runtime/mod_session.h"
#include <chrono>

namespace {
  using Clock = std::chrono::steady_clock;
  struct Sample {
    Clock::duration flush{}, frame{}, access{}, model{};
    int calls{};
  };
  Sample samples[180];
  size_t index = 0;

  auto ns(Clock::duration delta) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(delta).count();
  }
}

namespace classic {
  void FlushProbe() {
    auto start = Clock::now();
    flushObjects();
    if (index < std::size(samples)) samples[index].flush = Clock::now() - start;
  }

  bool AccessProbe(bool write,
                   const std::function<bool(const objects::Source&, objects::Database&)>& fn,
                   Receipt& receipt) {
    if (index >= std::size(samples)) return accessObjects(write, fn, receipt);
    auto& s = samples[index];
    ++s.calls;
    auto start = Clock::now();
    bool ok = accessObjects(write, [&](const objects::Source& source, objects::Database& data) {
      auto begin = Clock::now();
      bool result = fn(source, data);
      s.model += Clock::now() - begin;
      return result;
    }, receipt);
    s.access += Clock::now() - start;
    return ok;
  }
}

namespace mods {
  void FrameProbe() {
    auto start = Clock::now();
    Frame();
    if (index >= std::size(samples)) return;
    samples[index++].frame = Clock::now() - start;
    if (index != std::size(samples)) return;
    for (auto& s : samples)
      SessionTrace(std::format("audit {} {} {} {} {}", s.calls, ns(s.flush), ns(s.frame),
                               ns(s.access), ns(s.model)).c_str());
    SessionTrace("audit complete");
  }
}
