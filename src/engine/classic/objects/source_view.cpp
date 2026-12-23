#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/objects/objects.h"
#include "objects/map_wire.h"
#include <array>
#include <memory>
#include <utility>

namespace classic {
  namespace {
    template <class T> struct SourceRoots {
      std::array<T, 2> owner{}, reader{}, metadata{};
      bool operator==(const SourceRoots&) const = default;
    };
    using Roots = SourceRoots<size_t>;
    template <class F> F native(size_t rva) { return reinterpret_cast<F>(g_engineBase + rva); }

    struct Routes {
      SourceRoots<size_t*> slot;
      Roots read() const {
        Roots values;
        for (int i : {0, 1}) {
          values.owner[i] = *slot.owner[i];
          values.reader[i] = *slot.reader[i];
          values.metadata[i] = *slot.metadata[i];
        }
        return values;
      }
      void set(const Roots& values) const {
        for (int i : {0, 1}) {
          *slot.owner[i] = values.owner[i];
          *slot.reader[i] = values.reader[i];
          *slot.metadata[i] = values.metadata[i];
        }
      }
      bool locate(const SourceViewLayout& layout) {
        auto manager = g_build->stackGlobals
                           ? native<size_t(__cdecl*)(int)>(g_build->getInstance)(layout.manager)
                           : native<size_t(__fastcall*)(int)>(g_build->getInstance)(layout.manager);
        auto table = manager ? MemRead(manager + layout.table) : 0;
        if (!table)
          return false;
        for (int i : {0, 1}) {
          slot.owner[i] = reinterpret_cast<size_t*>(table + layout.owner[i]);
          slot.reader[i] = native<size_t*>(layout.readers[i]);
          slot.metadata[i] = native<size_t*>(layout.metadata[i]);
        }
        return true;
      }
    };

    // In-place native objects. The deleting destructor's free flag stays clear.
    // Storage covers the largest verified constructor on each architecture.
    struct Local {
      alignas(16) unsigned char bytes[SourceViewLayout::storage]{};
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
      SourceViewLayout::Owner owners[2]{};
      Roots roots{};
      // Materialized Profiles may retain native resources across commits.
      bool pinned = false;
      View* older = nullptr;
      bool prepare(const SourceViewLayout& layout, const Roots& live, const objects::Source& source,
                   const objects::Database& edits, const std::string (&map)[2]) {
        for (int i : {0, 1}) {
          const auto& abi = g_build->objects;
          auto vtable = g_engineBase + (i ? abi.abilityVtable : abi.unitVtable);
          if (!live.owner[i] || !live.reader[i] || !live.metadata[i])
            return false;
          memcpy(&owners[i], reinterpret_cast<void*>(live.owner[i]), sizeof owners[i]);
          if (!owners[i].file || MemRead(owners[i].file) != vtable ||
              owners[i].metadata != live.metadata[i])
            return false;
          bytes[i] = map[i];
          if (!objects::wire::Merge(bytes[i], objects::wire::encode(source, edits, i != 0), i != 0,
                                    nullptr, nullptr, true))
            return false;
          files[i].init(layout.fileCtor);
          memcpy(files[i].bytes, &vtable, sizeof vtable);
          if (!parseSource(bytes[i], files[i].bytes))
            return false;
          meta[i].init(layout.metadataCtor[i]);
          readers[i].init(layout.readerCtor[i]);
          if (MemRead(readers[i].address()) != MemRead(live.reader[i]) ||
              MemRead(meta[i].address()) != MemRead(live.metadata[i]))
            return false;
          native<void(__thiscall*)(size_t, int, size_t)>(layout.bind)(readers[i].address(), 0,
                                                                      files[i].address());
          owners[i].file = files[i].address();
          owners[i].metadata = meta[i].address();
          roots.owner[i] = reinterpret_cast<size_t>(&owners[i]);
          roots.reader[i] = readers[i].address();
          roots.metadata[i] = meta[i].address();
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
    if (!g_build->view)
      return false;
    const auto& layout = *g_build->view;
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

  void restoreSource() {
    if (!binding.current) return;
    binding.routes.set(binding.baseline);
    while (auto view = binding.current) {
      binding.current = view->older;
      delete view;
    }
  }
} // namespace classic
