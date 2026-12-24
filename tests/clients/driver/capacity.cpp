#include "pch.h"
#include "engine/classic/adapter.h"
#include "runtime/mod_session.h"
#include "objects/snapshot_codec.h"
#include "objects/map_wire.h"
#include "engine/classic/objects/objects.h"
#include <psapi.h>
#include <chrono>

void TraceReal(const char*);
namespace {
  using Clock = std::chrono::steady_clock;
  Clock::time_point begin, encoded, reserved, recordsBegin, published, committed, assigned;
  size_t length{};
  int setting(const char* key) {
    char buf[16]{};
    auto len = GetEnvironmentVariableA(key, buf, sizeof buf);
    return len && len < sizeof buf ? atoi(buf) : 0;
  }
  void sample(std::string_view event) {
    using namespace std::chrono;
    auto t = duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
    PROCESS_MEMORY_COUNTERS_EX m{};
    K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof m);
    TraceReal(std::format("sample {} {} {} {}", t, m.PrivateUsage, m.WorkingSetSize, event).c_str());
  }
  constexpr std::string_view tag = "@shw3/table/bench/";
  int count{}, width{}, seen{};
  bool allocated{};
  std::string label(unsigned i) {
    auto out = std::format("{}{}/", tag, i);
    unsigned x = i + 1;
    while (out.size() < static_cast<size_t>(width)) {
      x = 1664525u * x + 1013904223u;
      out += char('A' + ((x >> 24) % 26));
    }
    return out;
  }
}

void SessionTrace(const char* message) {
  if (std::string_view(message).starts_with("forge ")) sample(message);
  TraceReal(message);
}

namespace mods {
  // Exercise the production transport at its maximum size without giving
  // artificial large fields to Warcraft's native object builders.
  std::string padding(size_t n) {
    std::string out(n, 0);
    uint32_t x = 1;
    for (auto& c : out) {
      x = 1664525u * x + 1013904223u;
      c = static_cast<char>(x >> 24);
    }
    return out;
  }

  bool ReserveProbe(size_t bytes) {
    encoded = Clock::now();
    length = bytes;
    auto ok = ReserveObjects(setting("CAP_FULL") ? (objects::snapshot::limit + 4096) * 4 / 3 : bytes);
    reserved = Clock::now();
    return ok;
  }

  void SaveProbe(std::string_view bytes) {
    committed = Clock::now();
    if (!setting("CAP_FULL")) {
      SaveObjects(bytes);
      assigned = Clock::now();
      return;
    }
    auto raw = objects::snapshot::unpack(bytes).value();
    std::string body;
    objects::wire::Word(body, static_cast<uint32_t>(raw.size()));
    body += raw;
    body += padding(objects::snapshot::limit - body.size());
    sample("pack");
    auto text = objects::snapshot::pack(body);
    sample("packed");
    TraceReal(std::format("encoded {}", text.size()).c_str());
    SaveObjects(text);
    sample("assigned");
  }

  bool ReserveReal(size_t);
  bool ReserveObjects(size_t bytes) {
    if (!allocated) {
      allocated = true;
      count = setting("CAP_COUNT");
      width = setting("CAP_WIDTH");
      if (count < 0 || count > 131072 || width < 32 || width > 2047) return false;
      sample("allocate");
      for (int i = 0; i < count; ++i)
        if (!AddMarker(label(i))) return false;
      sample("allocated");
    }
    return ReserveReal(bytes);
  }

  void WatchSlot(std::string_view name) {
    if (name.starts_with(tag)) {
      if (!seen) sample("read");
      if (name != label(seen++)) TraceReal("capacity mismatch");
      if (seen == count) {
        sample("readback");
        seen = 0;
      }
    } else ObserveSlot(name);
  }
}
namespace classic {
  using Files = objects::ByKind<std::string>;
  Publication PublishReal(const objects::Source&, const objects::Candidate&, const Files&);
  Publication publishRecords(const objects::Source& source, const objects::Candidate& candidate,
                             const Files& files) {
    recordsBegin = Clock::now();
    auto result = PublishReal(source, candidate, files);
    published = Clock::now();
    return result;
  }

  void FlushReal();
  void flushObjects() {
    length = 0;
    begin = Clock::now();
    FlushReal();
    if (!length || assigned < begin) return;
    auto us = [](auto delta) { return std::chrono::duration_cast<std::chrono::microseconds>(delta).count(); };
    TraceReal(std::format("flush bytes={} encode={} reserve={} commit={} records={} assign={} total={}",
                          length, us(encoded - begin), us(reserved - encoded),
                          us(committed - reserved), recordsBegin < begin ? 0 : us(published - recordsBegin),
                          us(assigned - committed), us(Clock::now() - begin)).c_str());
  }

  bool RestoreReal(std::string_view);
  bool restoreObjects(std::string_view bytes) {
    if (!setting("CAP_FULL")) return RestoreReal(bytes);
    sample("unpack");
    auto raw = objects::snapshot::unpack(bytes);
    sample("unpacked");
    if (!raw || raw->size() != objects::snapshot::limit) return false;
    uint32_t n;
    memcpy(&n, raw->data(), 4);
    if (n > raw->size() - 4 || raw->substr(n + 4) != mods::padding(raw->size() - n - 4))
      return false;
    TraceReal("verified full snapshot");
    return RestoreReal(objects::snapshot::pack(std::string_view(*raw).substr(4, n)));
  }
}
