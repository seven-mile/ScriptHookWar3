#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/objects/objects.h"
#include "objects/map_wire.h"
#include "engine/classic/objects/variant_native.h"
#include <array>
#include <memory>
#include <utility>
#include <vector>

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
          slot.metadata[kind] = native<size_t*>(layout.metadata[metadataKind(kind)]);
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
          auto m = metadataKind(kind);
          if (!MemRead(meta[m].address())) meta[m].init(layout.metadataCtor[m]);
          readers[kind].init(layout.readerCtor[kind]);
          if (MemRead(readers[kind].address()) != MemRead(live.reader[kind]) ||
              MemRead(meta[m].address()) != MemRead(live.metadata[kind]))
            return false;
          native<void(__thiscall*)(size_t, int, size_t)>(layout.bind)(readers[kind].address(), 0,
                                                                      files[kind].address());
          owners[kind].file = files[kind].address();
          owners[kind].metadata = meta[m].address();
          roots.owner[kind] = reinterpret_cast<size_t>(&owners[kind]);
          roots.reader[kind] = readers[kind].address();
          roots.metadata[kind] = meta[m].address();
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

    // Each active factory borrows a distinct Reader. Keep its last File alive until rebind.
    struct Input {
      std::string bytes;
      Local file;
    };
    struct Scratch {
      std::unique_ptr<Input> input;
      Local metadata, reader;
    };
    std::vector<Scratch*> scratchPool;
    size_t depth{};
    struct RouteScope {
      const Routes& routes;
      Roots saved;
      RouteScope(const Routes& r, const Roots& next) : routes(r), saved(r.read()) { routes.set(next); }
      ~RouteScope() { routes.set(saved); }
    };
    const RouteScope* outer{};
    struct Lease {
      explicit Lease(const RouteScope& scope) {
        if (depth == 0) outer = &scope;
        ++depth;
      }
      ~Lease() { if (!--depth) outer = nullptr; }
    };
  } // namespace

  bool activateSource(const objects::Source& source, const objects::Database& edits,
                      const objects::ByKind<std::string>& map) {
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
    next->older = binding.current;
    routes.set(next->roots);
    binding.current = next.release();
    return true;
  }

  bool prepareVariant(VariantRecord* record, int key, const objects::Source& source,
                    const objects::Database& edits, const std::string& map) {
    constexpr auto k = objects::Kind::Ability;
    const auto& layout = *g_build->view;
    Routes routes;
    if (!routes.locate(layout)) return false;
    const auto live = routes.read();
    if (!live.owner[k] || !live.reader[k] || !live.metadata[k]) return false;
    auto owner = *reinterpret_cast<const SourceViewLayout::Owner*>(live.owner[k]);
    auto vtable = g_engineBase + g_build->objects.files[k];
    if (!owner.file || MemRead(owner.file) != vtable || owner.metadata != live.metadata[k])
      return false;

    auto input = std::make_unique<Input>();
    input->file.init(layout.fileCtor);
    memcpy(input->file.bytes, &vtable, sizeof vtable);
    if (!buildFile(source, edits, k, map, input->bytes, input->file.bytes)) return false;
    if (depth == scratchPool.size()) {
      auto scratch = new Scratch{};
      scratchPool.push_back(scratch);
      scratch->metadata.init(layout.metadataCtor[metadataKind(k)]);
      scratch->reader.init(layout.readerCtor[k]);
    }
    auto scratch = scratchPool[depth];
    auto reader = scratch->reader.address();
    auto metadata = scratch->metadata.address();
    if (MemRead(reader) != MemRead(live.reader[k]) || MemRead(metadata) != MemRead(live.metadata[k]))
      return false;
    owner.file = input->file.address();
    owner.metadata = metadata;
    native<void(__thiscall*)(size_t, int, size_t)>(layout.bind)(reader, 0, owner.file);
    scratch->input = std::move(input);
    if (!record) return true;
    auto roots = live;
    roots.reader[k] = reader;
    roots.metadata[k] = metadata;
    roots.owner[k] = reinterpret_cast<size_t>(&owner);
    RouteScope scope(routes, roots);
    return record->rebuild(key);
  }

  size_t withPublicSource(const std::function<size_t()>& run) {
    if (!outer) return run();
    RouteScope scope(outer->routes, outer->saved);
    return run();
  }

  size_t withVariantSource(const std::function<size_t()>& run) {
    constexpr auto k = objects::Kind::Ability;
    Routes routes;
    if (!routes.locate(*g_build->view)) return 0;
    auto roots = routes.read();
    if (!roots.owner[k] || depth >= scratchPool.size()) return 0;
    auto owner = *reinterpret_cast<const SourceViewLayout::Owner*>(roots.owner[k]);
    auto scratch = scratchPool[depth];
    roots.reader[k] = scratch->reader.address();
    roots.metadata[k] = owner.metadata = scratch->metadata.address();
    owner.file = scratch->input->file.address();
    roots.owner[k] = reinterpret_cast<size_t>(&owner);
    RouteScope scope(routes, roots);
    Lease lease(scope);
    return run();
  }

  void restoreSource() {
    for (auto scratch : scratchPool) delete scratch;
    scratchPool.clear();
    if (!binding.current) return;
    binding.routes.set(binding.baseline);
    while (auto view = binding.current) {
      binding.current = view->older;
      delete view;
    }
  }
} // namespace classic
