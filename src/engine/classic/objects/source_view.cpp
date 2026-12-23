#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/adapter.h"
#include "engine/classic/objects/objects.h"
#include "objects/map_wire.h"
#include <array>
#include <memory>
#include <utility>

namespace classic {
  namespace {
    template <class T> struct SourceRoots {
      objects::ByKind<T> owner{}, reader{}, metadata{};
      bool operator==(const SourceRoots&) const = default;
    };
    using Roots = SourceRoots<size_t>;
    template <class F> F native(size_t rva) { return reinterpret_cast<F>(g_engineBase + rva); }

    struct Routes {
      SourceRoots<size_t*> slot;
      Roots read() const {
        Roots values;
        for (const auto& spec : objects::families) {
          auto kind = spec.kind;
          values.owner[kind] = *slot.owner[kind];
          values.reader[kind] = *slot.reader[kind];
          values.metadata[kind] = *slot.metadata[kind];
        }
        return values;
      }
      void set(const Roots& values) const {
        for (const auto& spec : objects::families) {
          auto kind = spec.kind;
          *slot.owner[kind] = values.owner[kind];
          *slot.reader[kind] = values.reader[kind];
          *slot.metadata[kind] = values.metadata[kind];
        }
      }
      bool locate(const SourceViewLayout& layout) {
        auto manager = g_build->stackGlobals
                           ? native<size_t(__cdecl*)(int)>(g_build->getInstance)(layout.manager)
                           : native<size_t(__fastcall*)(int)>(g_build->getInstance)(layout.manager);
        auto table = manager ? MemRead(manager + layout.table) : 0;
        if (!table)
          return false;
        for (const auto& spec : objects::families) {
          auto kind = spec.kind;
          slot.owner[kind] = reinterpret_cast<size_t*>(table + layout.owner[kind]);
          slot.reader[kind] = native<size_t*>(layout.readers[kind]);
          slot.metadata[kind] = native<size_t*>(layout.metadata[kind]);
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
      objects::ByKind<std::string> bytes;
      objects::ByKind<Local> files, meta, readers;
      objects::ByKind<SourceViewLayout::Owner> owners;
      Roots roots{};
      // Materialized Profiles may retain native resources across commits.
      bool pinned = false;
      View* older = nullptr;
      bool prepare(const SourceViewLayout& layout, const Roots& live, const objects::Source& source,
                   const objects::Database& edits, const objects::ByKind<std::string>& map) {
        for (const auto& spec : objects::families) {
          auto kind = spec.kind;
          const auto& abi = g_build->objects;
          auto vtable = g_engineBase + abi.files[kind];
          if (!live.owner[kind] || !live.reader[kind] || !live.metadata[kind])
            return false;
          memcpy(&owners[kind], reinterpret_cast<void*>(live.owner[kind]), sizeof owners[kind]);
          if (!owners[kind].file || MemRead(owners[kind].file) != vtable ||
              owners[kind].metadata != live.metadata[kind])
            return false;
          files[kind].init(layout.fileCtor);
          memcpy(files[kind].bytes, &vtable, sizeof vtable);
          if (!buildFile(source, edits, kind, map[kind], bytes[kind], files[kind].bytes))
            return false;
          meta[kind].init(layout.metadataCtor[kind]);
          readers[kind].init(layout.readerCtor[kind]);
          if (MemRead(readers[kind].address()) != MemRead(live.reader[kind]) ||
              MemRead(meta[kind].address()) != MemRead(live.metadata[kind]))
            return false;
          native<void(__thiscall*)(size_t, int, size_t)>(layout.bind)(readers[kind].address(), 0,
                                                                      files[kind].address());
          owners[kind].file = files[kind].address();
          owners[kind].metadata = meta[kind].address();
          roots.owner[kind] = reinterpret_cast<size_t>(&owners[kind]);
          roots.reader[kind] = readers[kind].address();
          roots.metadata[kind] = meta[kind].address();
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

#ifdef SHW3_TEST_CAMPAIGN
  bool copyFile(objects::Kind kind, bool (*write)(void*, std::string&), std::string& bytes) {
    if (!g_build->view || !g_build->probe.merge) return false;
    Routes routes;
    if (!routes.locate(*g_build->view)) return false;
    auto owner = reinterpret_cast<const SourceViewLayout::Owner*>(routes.read().owner[kind]);
    if (!owner || !owner->file || MemRead(owner->file) != g_engineBase + g_build->objects.files[kind])
      return false;
    Local copy;
    copy.init(g_build->view->fileCtor);
    auto vtable = MemRead(owner->file);
    memcpy(copy.bytes, &vtable, sizeof vtable);
    native<int(__thiscall*)(size_t, size_t)>(g_build->probe.merge)(copy.address(), owner->file);
    if (auto find = g_build->probe.find) {
      // File lookup key orders column before level. Never enable create-on-miss.
      auto lookup = native<unsigned*(__thiscall*)(size_t, unsigned*, int)>(find);
      auto query = [&](const char* id, const char* field, unsigned level) {
        unsigned key[]{objects::wire::literal(id), objects::wire::literal(field), 0, level, 0};
        auto result = lookup(copy.address(), key, 0);
        SessionTrace(std::format("find {} {} {} {}", id, field, level, result ? int(result[4]) : -1).c_str());
      };
      if (kind == objects::Kind::Unit) {
        query("hfoo", "uhpm", 0);
        query("hC01", "uhpm", 0);
        query("hfoo", "ua1b", 0);
      } else if (kind == objects::Kind::Ability)
        for (unsigned i = 1; i <= 3; ++i) query("AHhb", "amcs", i);
    }
    return write(copy.bytes, bytes);
  }
#endif
  bool activateSource(const objects::Source& source, const objects::Database& edits,
                      const objects::ByKind<std::string>& map, bool pin) {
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
