#include "pch.h"
#include "engine/classic/adapter.h"
#include "engine/classic/objects/objects.h"
#include "runtime/mod_session.h"
#include <chrono>

namespace {
  using Clock = std::chrono::steady_clock;
  // Single game thread. Ignore empty frames, rejected batches and save restores.
  struct Sample {
    Clock::time_point begin, encoded, reserved, committed, assigned;
    Clock::duration records{};
    size_t bytes{};
  } sample;

  auto us(Clock::duration delta) {
    return std::chrono::duration_cast<std::chrono::microseconds>(delta).count();
  }
}

namespace mods {
  bool ReserveProbe(size_t bytes) {
    sample.encoded = Clock::now();
    sample.bytes = bytes;
    auto ok = ReserveObjects(bytes);
    sample.reserved = Clock::now();
    return ok;
  }

  void SaveProbe(std::string_view bytes) {
    sample.committed = Clock::now();
    SaveObjects(bytes);
    sample.assigned = Clock::now();
  }
}

namespace classic {
  using Files = objects::ByKind<std::string>;
  Publication PublishReal(const objects::Source&, const objects::Candidate&, const Files&);
  Publication publishRecords(const objects::Source& source, const objects::Candidate& candidate,
                             const Files& files) {
    auto start = Clock::now();
    auto result = PublishReal(source, candidate, files);
    sample.records += Clock::now() - start;
    return result;
  }

  void FlushReal();
  void flushObjects() {
    sample = {};
    sample.begin = Clock::now();
    FlushReal();
    auto end = Clock::now();
    if (!sample.bytes || sample.assigned == Clock::time_point{}) return;
    SessionTrace(std::format("flush bytes={} encode={} reserve={} commit={} records={} assign={} total={}",
                             sample.bytes, us(sample.encoded - sample.begin),
                             us(sample.reserved - sample.encoded), us(sample.committed - sample.reserved),
                             us(sample.records), us(sample.assigned - sample.committed),
                             us(end - sample.begin)).c_str());
  }
}
