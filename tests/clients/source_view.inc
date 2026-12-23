// Disposable offline fixture only. Exercise real downstream consumers of the
// installed source. Destructive cache eviction is NOT the product publication API.
namespace source_test {
  using namespace objects;
  constexpr bool wide = sizeof(size_t) == 8;
  constexpr size_t word = sizeof(size_t);
  template <class F> F fn(size_t rva) { return reinterpret_cast<F>(g_engineBase + rva); }
  struct Driver {
    DWORD stamp;
    size_t table, hash, init, bind, build;
  };
  constexpr Driver drivers[] = {
#ifdef _M_X64
      {0x5cf873d1, 0x20bd9e0, 0x10d8e70, 0xdda160, 0xdddd50, 0xd26a20},
#else
      {0x448e538c, 0x870ac0, 0x414d0, 0x18e3f0, 0x18fa20, 0x1a55d0},
      {0x4b88323b, 0xacb2b4, 0x4c9020, 0x257120, 0x264360, 0x2a7270},
      {0x56bd0e1c, 0xbec470, 0x17a710, 0x682b00, 0x693130, 0x64e810},
      {0x5ae8f617, 0xd3e8d8, 0x55c860, 0x2a71e0, 0x2b3bf0, 0x27c4c0},
      {0x5cf8737a, 0x1ab21f8, 0xefc930, 0xc61830, 0xc66b40, 0xbc39b0},
#endif
  };
  size_t evict(const Driver& d, bool ability, int id) {
    auto table = g_engineBase + (ability ? (wide ? 0x20b9b50 : 0x1aaf8d4) : d.table);
    auto hash = fn<unsigned(__thiscall*)(int*)>(d.hash)(&id);
    auto mask = MemRead<unsigned>(table + 9 * word);
    if (mask > 65535)
      return 0;
    auto lists = MemRead(table + (g_build->stackGlobals ? 6 : 7) * word);
    if (!lists)
      return 0;
    auto p = MemRead(lists + (3 * (hash & mask) + 2) * word);
    for (int i = 0; i < 65536 && intptr_t(p) > 0 && !(p & 1); ++i, p = MemRead(p + 2 * word)) {
      if (MemRead<int>(p + 5 * word) != id)
        continue;
      reinterpret_cast<void(__thiscall*)(size_t, size_t)>(MemRead(MemRead(table)))(table, p);
      return p;
    }
    return 0;
  }

  bool rebuild(const Driver& d) {
    auto shared = g_build->source->api == SourceApi::SharedDb;
    size_t sheets[5]{};
    int k = 0;
    auto open = g_build->source->slkOpen;
    for (auto path : {"units\\UnitData", "units\\unitUI", "units\\UnitAbilities", "units\\UnitWeapons",
                      "units\\UnitBalance"}) {
      sheets[k] = shared                  ? fn<size_t(__cdecl*)(const char*)>(open)(path)
                  : g_build->stackGlobals ? fn<size_t(__cdecl*)(const char*, int)>(open)(path, 0)
                                          : fn<size_t(__fastcall*)(const char*, int)>(open)(path, 0);
      if (!sheets[k++])
        return false;
    }
    alignas(16) unsigned char memory[0xc28]{};
    auto ctx = reinterpret_cast<size_t>(memory);
    fn<void(__thiscall*)(size_t)>(d.init)(ctx);
    fn<void(__thiscall*)(size_t, size_t, size_t, size_t, size_t, size_t)>(d.bind)(
        ctx, sheets[0], sheets[1], sheets[2], sheets[3], sheets[4]);
    log("view bound");
    bool ok = true;
    if (shared) {
      auto a = evict(d, true, 'Argl');
      ok = a && fn<size_t(__cdecl*)(int, int)>(wide ? 0x348970 : 0x2f1a00)('Argl', 0) == a;
      log(std::format("view Argl {}", ok));
    }
    for (int id : {'hZ71', 'htow'}) {
      if (id == 'htow' && !shared)
        continue;
      auto p = evict(d, false, id);
      if (!p) {
        log("view missing");
        ok = false;
        break;
      }
      auto n = g_build->stackGlobals ? fn<size_t(__cdecl*)(size_t, int)>(d.build)(ctx, id)
                                     : fn<size_t(__fastcall*)(size_t, int)>(d.build)(ctx, id);
      log(std::format("view rebuild {:x} {}", id, n == p));
      if (n != p) {
        ok = false;
        break;
      }
    }
    reinterpret_cast<void(__thiscall*)(size_t, int)>(MemRead(MemRead(ctx) + (shared ? 0 : 3 * word)))(
        ctx, 0);
    return ok;
  }
} // namespace source_test
void classic::testSource() {
  using namespace source_test;
  static int tick;
  // Only the first world in the test process. Its load must start at the baseline.
  if (world.packages.empty() || world.packages.back().id != "source-test")
    return;
  ++tick;
  if (tick == 2 || tick == 10 || tick == 11) {
    Database patch;
    patch[{Kind::Unit, "hZ71"}].fields[{"ua1b"}] = {Value::Integer, tick == 10 ? 777 : 600};
    patch[{Kind::Ability, "Argl"}].fields[{"Rtn1", 1, 1}] = {Value::Integer, 0};
    Changes plan;
    if (!updateSource(world.data, patch, plan) || !plan.modified.contains({Kind::Unit, "hZ71"}) ||
        (tick == 2 && !plan.consumers.contains({Kind::Unit, "htow"}))) {
      log("view rejected");
      tick = 100;
      return;
    }
    log(std::format("view applied {} {}", plan.modified.size(), plan.consumers.size()));
  }
  if (tick == 7 || tick == 14) {
    for (auto& d : drivers)
      if (d.stamp == g_build->timestamp && !rebuild(d)) {
        log("view failed");
        tick = 100;
      }
  }
}
