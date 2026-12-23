#include "pch.h"
#include "engine/classic/objects/objects.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "objects/map_wire.h"
#include <array>
#include <memory>
#include <utility>

namespace classic {
  namespace {
    // Owner, reader and metadata for units and abilities. Use the actual
    // singleton slots so inlined and out-of-line queries agree.
    struct Layout {
      DWORD stamp;
      size_t table, owner[2], slots[4], ctor[4], file, bind;
    };
    constexpr Layout layouts[] = {
#ifdef _M_X64
        {0x5cf873d1,
         40,
         {0x230, 0x338},
         {0x215a240, 0x215a288, 0x215a2b0, 0x215a2c8},
         {0xe982c0, 0xe8beb0, 0xe170e0, 0xe16d40},
         0xe3a7f0,
         0xe3a770},
#else
        {0x448e538c,
         16,
         {0x30, 0x40},
         {0x875728, 0x87574c, 0x875760, 0x87576c},
         {0x3bd3d0, 0x3b61d0, 0x3c9110, 0x3c9310},
         0x3c0160,
         0x3ce0c0},
        {0x4b88323b,
         16,
         {0x30, 0x40},
         {0xaf1f28, 0xaf1f4c, 0xaf1f60, 0xaf1f6c},
         {0x710430, 0x710c30, 0x70ed10, 0x70ede0},
         0x70c890,
         0x6f52f0},
        {0x56bd0e1c,
         16,
         {0x30, 0x40},
         {0xbed470, 0xbed494, 0xbed4a8, 0xbed4b4},
         {0x6c0380, 0x6bf400, 0x6c0460, 0x6bf480},
         0x6bf790,
         0x6e4420},
        {0x5ae8f617,
         12,
         {0x30, 0x40},
         {0xd3ffcc, 0xd3fff0, 0xd40004, 0xd40010},
         {0x366ba0, 0x36f700, 0x323bf0, 0x323960},
         0x32aed0,
         0x323780},
        {0x5cf8737a,
         20,
         {0x118, 0x19c},
         {0x1b2ef78, 0x1b2ef9c, 0x1b2efb0, 0x1b2efbc},
         {0xd02a10, 0xcf83d0, 0xc95e80, 0xc95a70},
         0xcb2960,
         0xcb28f0},
#endif
    };
    using Roots = std::array<size_t, 6>;
    template <class F> F native(size_t rva) { return reinterpret_cast<F>(g_engineBase + rva); }

    struct Routes {
      std::array<size_t*, 6> slot{};
      Roots read() const {
        Roots values;
        for (int i = 0; i < 6; ++i)
          values[i] = *slot[i];
        return values;
      }
      void set(const Roots& values) const {
        for (int i = 0; i < 6; ++i)
          *slot[i] = values[i];
      }
      bool locate(const Layout& layout) {
        auto manager = g_build->stackGlobals
                           ? native<size_t(__cdecl*)(int)>(g_build->getInstance)(13)
                           : native<size_t(__fastcall*)(int)>(g_build->getInstance)(13);
        auto table = manager ? MemRead(manager + layout.table) : 0;
        if (!table)
          return false;
        for (int i : {0, 1})
          slot[i] = reinterpret_cast<size_t*>(table + layout.owner[i]);
        for (int i = 0; i < 4; ++i)
          slot[i + 2] = native<size_t*>(layout.slots[i]);
        return true;
      }
    };

    // In-place native objects. The deleting destructor's free flag stays clear.
    // Storage covers the largest verified constructor on each architecture.
    struct Local {
      alignas(16) unsigned char bytes[sizeof(size_t) == 8 ? 0x308 : 0x248]{};
      size_t address() { return reinterpret_cast<size_t>(bytes); }
      void init(size_t ctor) { native<void(__thiscall*)(size_t)>(ctor)(address()); }
      ~Local() {
        if (auto vtable = MemRead(address()))
          reinterpret_cast<void(__thiscall*)(size_t, int)>(MemRead(vtable))(address(), 0);
      }
      Local() = default;
      Local(const Local&) = delete;
    };

    struct View {
      // Member order keeps files and bytes alive through reader destruction.
      std::string bytes[2];
      Local files[2], meta[2], readers[2];
      size_t owners[2][4]{};
      Roots roots{};
      // Materialized Profiles may retain native resources across commits.
      bool pinned = false;
      View* older = nullptr;
      bool prepare(const Layout& layout, const Roots& live, const objects::Source& source,
                   const objects::Database& edits, const std::string (&map)[2]) {
        for (int i : {0, 1}) {
          const auto& abi = g_build->objects;
          auto vtable = g_engineBase + (i ? abi.abilityVtable : abi.unitVtable);
          if (!live[i] || !live[i + 2] || !live[i + 4])
            return false;
          memcpy(owners[i], reinterpret_cast<void*>(live[i]), sizeof owners[i]);
          if (!owners[i][2] || MemRead(owners[i][2]) != vtable || owners[i][3] != live[i + 4])
            return false;
          bytes[i] = map[i];
          if (!objects::wire::Merge(bytes[i], objects::wire::encode(source, edits, i != 0), i != 0,
                                    nullptr, nullptr, true))
            return false;
          files[i].init(layout.file);
          memcpy(files[i].bytes, &vtable, sizeof vtable);
          if (!parseSource(bytes[i], files[i].bytes))
            return false;
          meta[i].init(layout.ctor[i + 2]);
          readers[i].init(layout.ctor[i]);
          if (MemRead(readers[i].address()) != MemRead(live[i + 2]) ||
              MemRead(meta[i].address()) != MemRead(live[i + 4]))
            return false;
          native<void(__thiscall*)(size_t, int, size_t)>(layout.bind)(readers[i].address(), 0,
                                                                      files[i].address());
          owners[i][2] = files[i].address();
          owners[i][3] = meta[i].address();
          roots[i] = reinterpret_cast<size_t>(owners[i]);
          roots[i + 2] = readers[i].address();
          roots[i + 4] = meta[i].address();
        }
        return true;
      }
    };

    struct Binding {
      Routes routes;
      Roots baseline;
      // Never call into engine destructors from CRT/DLL teardown. These
      // allocations are retired explicitly on the game thread.
      View* current = nullptr;
    };
    Binding binding;
  } // namespace

  bool activateSource(const objects::Source& source, const objects::Database& edits,
                      const std::string (&map)[2], bool pin) {
    for (const auto& layout : layouts) {
      if (layout.stamp != g_build->timestamp)
        continue;
      Routes routes;
      if (!routes.locate(layout))
        return false;
      auto live = routes.read();
      if (binding.current && (routes.slot != binding.routes.slot || live != binding.current->roots))
        return false;
      auto next = std::make_unique<View>();
      if (!next->prepare(layout, live, source, edits, map) || routes.read() != live)
        return false;
      if (!binding.current) {
        binding.routes = routes;
        binding.baseline = live;
      }
      auto previous = binding.current;
      next->pinned = pin;
      if (previous)
        next->older = previous->pinned ? previous : previous->older;
      routes.set(next->roots);
      binding.current = next.release();
      if (previous && !previous->pinned) delete previous;
      return true;
    }
    return false;
  }

  void restoreSource() {
    if (!binding.current) return;
    binding.routes.set(binding.baseline);
    while (auto view = binding.current) {
      binding.current = view->older;
      delete view;
    }
  }
} // namespace classic
