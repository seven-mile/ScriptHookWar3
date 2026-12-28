#pragma once
#include "engine/classic/ability.h"
#include <algorithm>

namespace classic {
  struct ProductionQueue {
    size_t ability;
    static constexpr unsigned capacity = 7;
    enum class Kind { Unknown, Train, Research, Revive };
    struct Entry {
      uint32_t id;
      Kind kind;
      uint32_t level;
      uint64_t hero;
    };

    static ProductionQueue borrow(size_t handle) {
      const auto unit = BorrowAgent(handle);
      ProductionQueue result{};
      if (unit) VisitAbilities(unit, [&](size_t a) {
        if (AgentClassId(a) != objects::rawcode::toEngine("Aque")) return true;
        // CAbilityQueue stores three parallel fixed arrays, each prefixed by its length.
        const auto ids = a + g_build->queue.ids;
        if (MemRead<unsigned>(ids - 4) == capacity &&
            MemRead<unsigned>(ids + links - 4) == capacity &&
            MemRead<unsigned>(ids + params - 4) == capacity) result.ability = a;
        return false;
      });
      return result;
    }

    unsigned count() const {
      unsigned n = 0;
      while (n < capacity && id(n)) ++n;
      return n;
    }

    Entry entry(unsigned i) const {
      const auto code = id(i);
      const auto ids = ability + g_build->queue.ids;
      const auto tag = MemRead<uint64_t>(ids + links + 12 * i);
      const auto param = MemRead<uint32_t>(ids + params + 4 * i);
      // Revival also sets the parameter. Only the link identifies the actual hero.
      if (tag != UINT64_MAX)
        return {code, resolveIdentity(tag) ? Kind::Revive : Kind::Unknown, 0, tag};
      const auto name = objects::rawcode::fromEngine(code);
      if (param && publishedUpgrade(name.data())) return {code, Kind::Research, param, tag};
      if (!param && publishedUnit(name.data())) return {code, Kind::Train, 0, tag};
      return {code, Kind::Unknown, 0, tag};
    }

    struct Clock { float duration, remaining; };
    Clock clock() const {
      if (!id(0)) return {};
      const auto timer = ability + g_build->queue.ids - (sizeof(size_t) == 8 ? 0x40 : 0x28);
      Clock result{MemRead<float>(timer - sizeof(size_t)), 0};
      using Get = float* (__thiscall*)(size_t, float*);
      if (result.duration > 0)
        reinterpret_cast<Get>(g_engineBase + g_build->queue.remaining)(timer, &result.remaining);
      return result;
    }

    bool cancel(unsigned i) const {
      // Native cancellation dispatches synchronous events before the queue settles.
      // A callback may cancel on another building, including a nested A -> B -> A.
      struct Frame { size_t queue; Frame* previous; };
      static thread_local Frame* active;
      for (auto f = active; f; f = f->previous) if (f->queue == ability) return false;
      if (i >= count()) return false;
      const auto kind = entry(i).kind;
      if (kind == Kind::Unknown) return false;
      Frame frame{ability, active};
      active = &frame;
      using Cancel = void (__thiscall*)(size_t, int, int, int);
      reinterpret_cast<Cancel>(g_engineBase + g_build->queue.cancel)(ability, i, kind != Kind::Revive, 0);
      active = frame.previous;
      return true;
    }

  private:
    static constexpr size_t links = 0x20, params = 0x78;
    uint32_t id(unsigned i) const {
      return MemRead<uint32_t>(ability + g_build->queue.ids + 4 * i);
    }
  };
}
