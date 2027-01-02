#include "pch.h"
#include "engine/classic/appearance.h"
#include "engine/classic/adapter.h"
#include "engine/classic/ability.h"
#include "engine/classic/inventory.h"
#include "engine/classic/objects/variants.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "lua/object_data.h"
#include "objects/ability_overlay.h"
#include "objects/snapshot.h"
#include "objects/snapshot_codec.h"
#include "engine/classic/objects/objects.h"
#include "engine/classic/objects/assets.h"
#include "engine/classic/detour.h"
#include "runtime/mod_session.h"
#include <bit>
#include <detours/detours.h>
#include <filesystem>
#include <memory>
#include <utility>

const objects::Source::Backend& GameSource();
bool AttachMapLayers(size_t, const GameBuild&);

namespace {
  using objects::wire::encode;
  using objects::wire::Merge;
  std::filesystem::path directory;

  struct DataWorld {
    objects::Database data, draft, initial;
    objects::ReferenceIndex references;
    classic::Variants variants;
    objects::ItemTints tints, pendingTints;
    objects::GrantOverrides grants, pendingGrants;
    objects::GrantLists lists;
    std::map<uint64_t, objects::GrantOrder> orders;
    std::vector<uint64_t> items;
    size_t sweepAt = 1024;
    classic::Receipt receipt;
    bool switching = false;
    bool fault = false;
    packages::Plan packages;
    objects::Source source;
    objects::ByKind<std::string> map;
    // Transferred to the game one family at a time. Release unclaimed
    // files at World end, never from a static destructor during DLL unload.
    objects::ByKind<void*> pending;
    objects::ByKind<bool> loaded;
    bool discovered = false, evaluated = false, failed = false;
    bool ready() const {
      if (failed) return false;
      for (const auto& spec : objects::families)
        if (!loaded[spec.kind]) return false;
      return true;
    }
  };
  DataWorld world;
  struct ObjectScope {
    ObjectScope() { world.switching = true; }
    ~ObjectScope() { world.switching = false; }
  };
  bool dataMode = false;
  void log(std::string msg) {
    SessionTrace(msg.c_str());
    OutputDebugStringA(("SHW3 objects " + msg + "\n").c_str());
  }
  bool evaluate() {
    std::string error;
    auto plan = classic::loadingPlan();
    if (!plan) return false;
    if (objects::evaluate(*plan, world.data, error, &world.source)) return true;
    log("rejected " + error);
    return false;
  }
  // The engine owns the file stream. Feed its parser a synchronous borrowed
  // view, never change or release the original buffer.
  struct Stream {
    size_t vtable;
    const char* data;
    uint32_t start, capacity, length, cursor;
  };
  using Load = int(__thiscall*)(void*, const char*);
  using Reader = int(__fastcall*)(Stream*, int, void*);
  using ReadFileFn = int(__fastcall*)(const char*, const char*, Reader, void*, int);
  Load original;
  Reader parse;
  ReadFileFn readObject;
  // Both engine readers call back synchronously. Keep the stack ABI at this boundary.
  using StackReader = int(__cdecl*)(Stream*, int, void*);
  using StackFile = int(__cdecl*)(const char*, const char*, StackReader, void*, int);
  StackFile stackFile;
  StackReader stackParse;
  int __fastcall parseStack(Stream* input, int mode, void* self) {
    const int value = stackParse(input, mode, self);
    return g_build->objects.byteResult() ? value & 255 : value;
  }
  struct Bridge {
    Reader reader;
    void* ctx;
  };
  int __cdecl dispatchStack(Stream* input, int mode, void* opaque) {
    auto& b = *static_cast<Bridge*>(opaque);
    return b.reader(input, mode, b.ctx);
  }
  int __fastcall readStack(const char* path, const char* ext, Reader reader, void* ctx, int mode) {
    Bridge bridge{reader, ctx};
    const int value = stackFile(path, ext, dispatchStack, &bridge, mode);
    return g_build->objects.byteResult() ? value & 255 : value;
  }
  objects::ByKind<size_t> fileVtables;
  size_t streamVtable;

  int __fastcall capture(Stream* input, int mode, void* out) {
    if (mode || !input || input->vtable != streamVtable || input->start || input->cursor ||
        input->length > 16 * 1024 * 1024)
      return 0;
    static_cast<std::string*>(out)->assign(input->data, input->length);
    return 1;
  }
  std::string mounted(const std::string& name) {
    std::string bytes;
    readObject(name.c_str(), nullptr, capture, &bytes, 0);
    return bytes;
  }
  bool mount() {
    if (!classic::mountAssets(world.packages)) {
      log("asset mount failed");
      return false;
    }
    for (auto& pkg : world.packages) {
      log("package " + pkg.id + " " + pkg.version);
      for (auto& [name, a] : pkg.assets) {
        if (mounted(a.path) != a.bytes) {
          log("asset lookup failed " + a.path);
          classic::unmountAssets();
          return false;
        }
        log("asset verified " + a.path);
      }
    }
    return true;
  }
  bool exportFile(void* file, std::string& out) {
    Stream stream{streamVtable};
    auto result = parse(&stream, 1, file);
    using Drop = void(__thiscall*)(Stream*, const char**, uint32_t*, uint32_t*);
    struct Cleanup {
      Stream& s;
      ~Cleanup() {
        reinterpret_cast<Drop>(MemRead(streamVtable + sizeof(size_t)))(&s, &s.data, &s.start, &s.capacity);
      }
    } cleanup{stream};
    if (!result || !stream.data || !stream.length || stream.start || stream.length > stream.capacity)
      return false;
    out.assign(stream.data, stream.length);
    return true;
  }

  using Owner = SourceViewLayout::Owner;
  using Layer = void*(__thiscall*)(Owner*, const char*);
  Layer layer;
  // The game owns returned Files. The deleting destructor is also used for
  // private assembly results that never reach a live Reader.
  struct DropFile {
    void operator()(void* p) const {
      reinterpret_cast<void(__thiscall*)(void*, int)>(MemRead(MemRead(p)))(p, 1);
    }
  };
  using File = std::unique_ptr<void, DropFile>;

  // Assembly resets and then binds its owner through slot 3. A private
  // owner has no Reader. Both notifications must stay local.
  size_t __fastcall detached(Owner*) { return 0; }
  const size_t detachedTable[]{0, 0, 0, reinterpret_cast<size_t>(detached)};
  bool snapshot(objects::Kind kind, std::string& bytes) {
    auto& abi = g_build->assembly;
    Owner owner{{reinterpret_cast<size_t>(detachedTable), abi.category[kind]}};
    auto assemble = reinterpret_cast<void(__thiscall*)(Owner*)>(g_engineBase + abi.entry);
    assemble(&owner);
    File file{reinterpret_cast<void*>(owner.file)};
    if (!file) {
      constexpr uint32_t empty[] = {2, 0, 0};
      bytes.assign(reinterpret_cast<const char*>(empty), sizeof(empty));
      return true;
    }
    return MemRead(file.get()) == fileVtables[kind] && exportFile(file.get(), bytes);
  }

  bool baseline() {
    auto started = GetTickCount64();
    if (!world.source.load(mounted, &GameSource())) {
      log("missing or malformed source table");
      return false;
    }
    for (const auto& spec : objects::families) {
      auto& bytes = world.map[spec.kind];
      if (!snapshot(spec.kind, bytes)) return false;
      if (!Merge(bytes, {}, spec.kind, nullptr, &world.source.map))
        return false;
    }
    log(std::format("source {} {} {} {}ms", world.source.ids[objects::Kind::Unit].size(),
                    world.source.ids[objects::Kind::Ability].size(), world.source.map.size(),
                    GetTickCount64() - started));
    return true;
  }
  // Ask the native layer factory for a fresh, correctly allocated File.
  // Run WTS resolution on an empty File before parsing the already resolved bytes.
  // Match the private path by identity, never intercept other resource reads.
  char emptyPath[] = "war3map";
#ifdef _M_X64
  int OnLoad(void* self, const char* path) {
#else
  int __fastcall OnLoad(void* self, void*, const char* path) {
#endif
    return path == emptyPath ? 1 : original(self, path);
  }

  bool prepare(objects::ByKind<File>& pending) {
    if (!baseline() || !evaluate()) return false;
    world.initial = world.data;
    for (auto& spec : objects::families) {
      auto kind = spec.kind;
      Owner owner{{0, g_build->assembly.category[kind]}};
      auto& file = pending[kind];
      file.reset(layer(&owner, emptyPath));
      std::string bytes;
      if (!file || MemRead(file.get()) != fileVtables[kind] ||
          !classic::buildFile(world.source, world.data, kind, world.map[kind], bytes, file.get()))
        return false;
    }
    return mount();
  }

#ifdef _M_X64
  void* OnLayer(Owner* owner, const char* path) {
#else
  void* __fastcall OnLayer(Owner* owner, void*, const char* path) {
#endif
    if (owner->prefix[0] == reinterpret_cast<size_t>(detachedTable) || !path ||
        (_stricmp(path, "war3campaign") && _stricmp(path, "war3map")))
      return layer(owner, path);
    for (auto& spec : objects::families) {
      auto kind = spec.kind;
      if (uint32_t(owner->prefix[1]) != g_build->assembly.category[kind]) continue;
      if (!world.evaluated) {
        world.evaluated = true;
        objects::ByKind<File> next;
        if (!prepare(next)) {
          world.failed = true;
          log("object assembly failed");
        } else {
          for (auto& item : objects::families) world.pending[item.kind] = next[item.kind].release();
          log("initial " + std::to_string(world.data.size()));
        }
      }
      if (world.failed || !world.pending[kind]) break;
      // Hand the real assembler a single premerged map. It retains full
      // responsibility for deleting the old File and notifying the Reader.
      if (!_stricmp(path, "war3campaign")) return nullptr;
      SessionTrace((std::string("war3map") + spec.extension).c_str());
      world.loaded[kind] = true;
      return std::exchange(world.pending[kind], nullptr);
    }
    return layer(owner, path);
  }
} // namespace

bool AttachScriptCompiler(size_t base, const GameBuild& build);

bool AttachObjectLoader(size_t base, const GameBuild& build) {
  const auto& layout = build.objects;
  HMODULE module;
  wchar_t path[MAX_PATH];
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(&AttachObjectLoader), &module))
    return false;
  auto n = GetModuleFileNameW(module, path, MAX_PATH);
  if (!n || n >= MAX_PATH)
    return false;
  directory = std::filesystem::path(path).parent_path() / L"mods";
  dataMode = layout.load && objects::hasSources(directory);
  if (!dataMode)
    return true;
  auto calls = [](size_t site, size_t target) {
    return MemRead<BYTE>(site) == 0xe8 && MemReadOffsetPtr<size_t>(site + 1) == target;
  };
  const auto entry = base + layout.load;
#ifdef _M_X64
  if (!calls(base + layout.caller, entry) || !calls(entry + 0x2b, base + layout.readFile) ||
      MemReadOffsetPtr<size_t>(entry + 0x24) != base + layout.callback) {
#else
  if (!calls(base + layout.caller, entry) ||
      !calls(entry + (layout.stackReader() ? 0x14 : 0x15), base + layout.readFile) ||
      MemRead(entry + 9) != base + layout.callback) {
#endif
    OutputDebugStringA("ScriptHookWar3: object loader mismatch\n");
    return false;
  }
  const auto& abi = build.assembly;
  layer = reinterpret_cast<Layer>(base + abi.layer);
  if (!calls(base + abi.entry + abi.firstCall, base + abi.layer) ||
      !calls(base + abi.entry + abi.secondCall, base + abi.layer)) return false;
  if (!AttachScriptCompiler(base, build) || !AttachMapLayers(base, build))
    return false;
  original = reinterpret_cast<Load>(entry);
  if (layout.stackReader()) {
    stackFile = reinterpret_cast<StackFile>(base + layout.readFile);
    stackParse = reinterpret_cast<StackReader>(base + layout.callback);
    parse = parseStack;
    readObject = readStack;
  } else {
    parse = reinterpret_cast<Reader>(base + layout.callback);
    readObject = reinterpret_cast<ReadFileFn>(base + layout.readFile);
  }
  for (const auto& spec : objects::families)
    fileVtables[spec.kind] = base + layout.files[spec.kind];
  streamVtable = base + layout.streamVtable;
  if (classic::AttachDetour(reinterpret_cast<PVOID*>(&layer), reinterpret_cast<PVOID>(OnLayer)) != NO_ERROR)
    return false;
  return classic::AttachDetour(reinterpret_cast<PVOID*>(&original), reinterpret_cast<PVOID>(OnLoad)) ==
         NO_ERROR;
}

// Script compilation can precede object assembly. Both stages must see
// the same package order and immutable source bytes for this world.
const packages::Plan* classic::loadingPlan() {
  if (!world.discovered) {
    world.discovered = true;
    try {
      world.packages = packages::discover(directory);
    } catch (const std::exception& e) {
      log(std::string("rejected ") + e.what());
      world.failed = true;
    }
  }
  return world.failed ? nullptr : &world.packages;
}

const packages::Plan& classic::sessionPlan() {
  static const packages::Plan empty;
  if (!g_build->objects.load) {
    const auto* plan = loadingPlan();
    return plan ? *plan : empty;
  }
  return !world.ready() ? empty : world.packages;
}
void classic::objectSessionEnd() {
  if (!dataMode) {
    world = {};
    return;
  }
  restoreSource();
  unmountAssets();
  for (auto file : world.pending.values)
    if (file) DropFile{}(file);
  world = {};
}

bool classic::buildFile(const objects::Source& source, const objects::Database& edits,
                        objects::Kind kind, const std::string& baseline, std::string& bytes, void* file) {
  bytes = baseline;
  if (!Merge(bytes, encode(source, edits, kind), kind, nullptr, nullptr, true) ||
      bytes.size() > UINT32_MAX) return false;
  Stream s{streamVtable, bytes.data(), 0, UINT32_MAX, static_cast<uint32_t>(bytes.size()), 0};
  const auto result = parse(&s, 0, file);
  return (!g_build->objects.byteResult() || result) && s.cursor == s.length;
}

namespace classic {
  static Publication commit(objects::Candidate next) {
    if (!g_build->view || !g_build->definitions || !g_build->publication)
      return Publication::Rejected;
    if (!next.preservesIdentities(world.source, world.data))
      return Publication::Rejected;
    // A learned ability can still reference a removed level. No migration in C.
    for (const auto& key : next.changes.modified) {
      if (key.kind != objects::Kind::Ability) continue;
      auto old = world.source.get(world.data, key, {"alev"});
      auto count = world.source.get(next.edits, key, {"alev"});
      if (old != count && (!old || !count || old->type != objects::Value::Integer ||
                           count->type != objects::Value::Integer ||
                           std::get<int32_t>(count->data) < std::get<int32_t>(old->data)))
        return Publication::Rejected;
    }
    if (!next.changes.modified.empty() || !next.changes.added.empty()) {
      world.fault = true;
      auto result = publishRecords(world.source, next, world.map);
      world.fault = result == Publication::Fault;
      if (result != Publication::Applied) return result;
      if (!world.variants.publish(world.source, world.data, next, world.map[objects::Kind::Ability])) {
        world.fault = true;
        return Publication::Fault;
      }
    }
    world.references.accept(world.data, std::move(next));
    return Publication::Applied;
  }

  // A Lua read/edit also holds ObjectScope. Querying the committed logical
  // source is safe there. Do not enter a native builder or consult the draft.
  bool publishedUpgrade(const std::string& id) {
    return world.ready() && !world.fault &&
           !world.source.baseId(world.data, {objects::Kind::Upgrade, id}).empty();
  }

  bool publishedUnit(const std::string& id) {
    // Never consult the pending draft or create a negative native cache entry.
    if (!world.ready() || world.fault || world.switching) return false;
    return !world.source.baseId(world.data, {objects::Kind::Unit, id}).empty();
  }

  AbilityKind abilityKind(uint32_t id) {
    if (!world.ready() || world.fault || world.switching) return AbilityKind::Unsupported;
    const auto raw = objects::rawcode::fromEngine(id);
    const objects::Key key{objects::Kind::Ability, {raw.data(), objects::rawcode::width}};
    const auto base = world.source.baseId(world.data, key);
    if (base.empty()) return AbilityKind::Unsupported;
    // Resolve stock aliases and published clones before calling an ID-based native.
    const auto& row = world.source.tables.at("AbilityData").at(base);
    auto it = row.find("code");
    const auto& code = it == row.end() ? base : it->second;
    static constexpr std::string_view components[]{
        "Aatk", "Amov", "AHer", "AHbu", "AObu", "AUbu", "AEbu", "ANbu", "AGbu"};
    for (auto special : components)
      if (code == special || base == special) return AbilityKind::Unsupported;
    auto item = world.source.get(world.data, key, {"aite"});
    if (item && (item->type != objects::Value::Integer || std::get<int32_t>(item->data)))
      return AbilityKind::Item;
    return code == "AInv" ? AbilityKind::Inventory : AbilityKind::Ordinary;
  }

  // An item can be on the ground and never have had a JASS handle.
  // Keep weak agent tags only. Compact outside native initialization.
  void trackItem(size_t item) {
    world.items.push_back(AgentIdentity(item));
  }

  const char* privateGrantList(size_t item) {
    if (world.lists.empty()) return nullptr;
    auto it = world.lists.find(AgentIdentity(item));
    return it != world.lists.end() && it->second.type == itemType(item) ? it->second.text.c_str() : nullptr;
  }

  static std::string declarations(const objects::Database& db, const objects::Key& key) {
    auto field = world.source.get(db, key, {"iabi"});
    if (!field || field->type != objects::Value::String) return {};
    auto text = std::get<std::string>(field->data);
    return text == "_" || text == "-" ? std::string{} : text;
  }

  std::string itemAbilities(size_t item) {
    if (auto list = privateGrantList(item)) return list;
    if (!world.ready() || world.fault) return {};
    return declarations(world.data, {objects::Kind::Item, objects::rawcode::fromEngine(itemType(item)).data()});
  }

  // Only structural changes to existing types require a walk. A list
  // describes composition, never the parameters of the granted skills.
  static void preserveGrants(const objects::Candidate& next, objects::GrantLists& lists) {
    if (g_build->inventory.declaredId) return;
    std::map<uint32_t, std::pair<std::string, std::string>> changes;
    for (auto& key : next.changes.modified) {
      if (key.kind != objects::Kind::Item) continue;
      auto old = declarations(world.data, key);
      auto now = declarations(next.edits, key);
      if (old != now) changes.emplace(objects::rawcode::toEngine(key.id), std::pair{old, now});
    }
    if (changes.empty()) return;
    for (auto tag : world.items) {
      auto item = resolveIdentity(tag);
      if (!item) continue;
      auto type = itemType(item);
      auto it = changes.find(type);
      if (it == changes.end()) continue;
      auto& [old, now] = it->second;
      auto [pos, added] = lists.try_emplace(tag, objects::GrantList{type, old});
      if (pos->second.text == now) lists.erase(pos);
    }
  }

  bool definitionAvailable(DefinitionTarget target) {
    if (!target.agent || !g_build->view || !g_build->definitions || !g_build->publication ||
        !g_build->variant.build || abilityKind(target.id) == AbilityKind::Unsupported) return false;
    if (target.grant) {
      auto list = Grants::declarations(target.agent);
      return *target.grant < list.count && list.ids[*target.grant] == target.id;
    }
    return AbilityId(target.agent) == target.id && AttachedUnit(target.agent) && world.variants.owns(target.agent);
  }

  bool readDefinition(DefinitionTarget target, const std::function<void(const objects::Source&,
                      objects::Database&, const objects::Fields&)>& read) {
    if (!definitionAvailable(target)) return false;
    auto tag = AgentIdentity(target.agent);
    const objects::Overlay* overlay = nullptr;
    if (target.grant) {
      auto it = world.grants.find({tag, *target.grant});
      if (it != world.grants.end() && objects::rawcode::toEngine(it->second.key.id) == target.id)
        overlay = &it->second;
    } else {
      const auto& live = world.variants.bindings();
      if (auto it = live.find(tag); it != live.end()) overlay = &it->second.overlay;
    }
    static const objects::Fields empty;
    read(world.source, world.data, overlay ? overlay->fields : empty);
    return true;
  }

  static std::string snapshot(const objects::Database& db, const objects::AbilityBindings& overrides,
                              const objects::GrantOverrides& grants) {
    return objects::snapshot::pack(objects::snapshot::encode(world.packages, world.initial, db, overrides,
                                                             world.tints, grants, world.lists));
  }

  uint64_t grantToken(uint64_t tag, unsigned index) {
    auto it = world.orders.find(tag);
    return it == world.orders.end() ? index : it->second.tokens[index];
  }

  std::optional<unsigned> grantIndex(uint64_t tag, uint64_t token) {
    auto it = world.orders.find(tag);
    if (it == world.orders.end()) return static_cast<unsigned>(token);
    const auto& tokens = it->second.tokens;
    auto pos = std::ranges::find(tokens, token);
    if (pos == tokens.end()) return {};
    return unsigned(pos - tokens.begin());
  }

  void removedGrant(uint64_t tag, unsigned index, unsigned tail) {
    auto [it, inserted] = world.orders.try_emplace(tag, g_build->inventory.capacity);
    it->second.erase(index, tail);
    // Save slots, not Lua tokens. A restored VM interns new views in the
    // restored order. Keep the overlay with the surviving declaration.
    if (!objects::eraseGrant(world.grants, tag, index, tail)) return;
    auto bytes = snapshot(world.data, world.variants.bindings(), world.grants);
    if (bytes.empty() || !mods::ReserveObjects(bytes.size())) {
      log("cannot persist native grant removal");
      world.fault = true;
      return;
    }
    mods::SaveObjects(bytes);
  }

  const objects::ItemTints& itemTints() { return world.tints; }

  bool saveTint(uint64_t tag, objects::ItemTint tint) {
    if (!world.ready() || world.switching || world.fault) return false;
    ObjectScope scope;
    auto next = world.tints;
    next[tag] = tint;
    auto bytes = objects::snapshot::pack(objects::snapshot::encode(
        world.packages, world.initial, world.data, world.variants.bindings(), next, world.grants, world.lists));
    if (bytes.empty() || !mods::ReserveObjects(bytes.size())) return false;
    world.tints.swap(next);
    mods::SaveObjects(bytes);
    return true;
  }

  bool writeDefinition(DefinitionTarget target, objects::Fields fields) {
    if (!definitionAvailable(target)) return false;
    ObjectScope scope;
    objects::Key key{objects::Kind::Ability, objects::rawcode::fromEngine(target.id).data()};
    objects::Overlay overlay{key, std::move(fields)};
    if (!overlay.fields.empty() && !objects::validAbilityOverlay(overlay, world.source, world.data)) return false;
    auto a = target.agent;
    auto tag = AgentIdentity(a);
    if (target.grant) {
      auto next = world.grants;
      objects::GrantSlot slot{tag, *target.grant};
      if (overlay.fields.empty()) next.erase(slot);
      else next[slot] = std::move(overlay);
      auto bytes = snapshot(world.data, world.variants.bindings(), next);
      if (bytes.empty() || !mods::ReserveObjects(bytes.size())) return false;
      world.grants.swap(next);
      mods::SaveObjects(bytes);
      return true;
    }
    objects::AbilityBinding saved{AgentIdentity(AbilityOwner(a)), std::move(overlay)};
    auto overrides = world.variants.bindings();
    if (saved.overlay.fields.empty()) overrides.erase(tag);
    else overrides[tag] = saved;
    auto bytes = snapshot(world.data, overrides, world.grants);
    if (bytes.empty() || !mods::ReserveObjects(bytes.size())) return false;
    if (!world.variants.assign(a, std::move(saved), world.source, world.data, world.map[key.kind])) return false;
    mods::SaveObjects(bytes);
    return true;
  }

  bool readGrantBase(uint32_t id, const std::function<void(const objects::Source&, objects::Database&)>& read) {
    if (abilityKind(id) != AbilityKind::Item) return false;
    read(world.source, world.data);
    return true;
  }

  // Reserve the new snapshot before detaching a live effect. The native
  // factory runs after this scope so it can retain its own private binding.
  static bool commitList(size_t item, const Grants& list, unsigned index, bool adding,
                         objects::Fields fields, const std::function<bool()>& apply) {
    ObjectScope scope;
    auto tag = AgentIdentity(item);
    auto grants = world.grants;
    auto lists = world.lists;
    if (!adding) objects::eraseGrant(grants, tag, index, list.count);
    else if (!fields.empty()) {
      auto id = objects::rawcode::fromEngine(list.ids[index]);
      objects::Overlay overlay{{objects::Kind::Ability, id.data()}, std::move(fields)};
      if (!objects::validAbilityOverlay(overlay, world.source, world.data)) return false;
      grants[{tag, index}] = std::move(overlay);
    }
    if (!g_build->inventory.declaredId) {
      auto& row = lists[tag];
      row = {itemType(item), {}};
      for (unsigned i = 0; i < list.count; ++i) {
        if (i) row.text += ',';
        row.text += objects::rawcode::fromEngine(list.ids[i]).data();
      }
      if (!row.valid()) return false;
    }
    auto bytes = objects::snapshot::pack(objects::snapshot::encode(
        world.packages, world.initial, world.data, world.variants.bindings(), world.tints, grants, lists));
    if (bytes.empty() || !mods::ReserveObjects(bytes.size()) || !apply()) return false;
    world.grants.swap(grants);
    world.lists.swap(lists);
    if (!adding) world.orders.try_emplace(tag, g_build->inventory.capacity).first->second.erase(index, list.count);
    mods::SaveObjects(bytes);
    return true;
  }

  std::optional<unsigned> addGrant(size_t item, uint32_t id, objects::Fields fields) {
    if (!item || abilityKind(id) != AbilityKind::Item) return {};
    auto list = Grants::declarations(item);
    if (list.count >= g_build->inventory.capacity || !Grants::slots(item)) return {};
    auto index = list.count++;
    list.ids[index] = id;
    if (!commitList(item, list, index, true, std::move(fields), [&] {
          return appendGrantLink(item, index, id);
        })) return {};
    // The declaration survives even when it cannot materialize now.
    equipGrant(item, index, id, false);
    return index;
  }

  bool changeGrant(size_t item, unsigned index, bool regrant) {
    if (!item || !world.ready() || world.switching || world.fault) return false;
    auto list = Grants::declarations(item);
    if (index >= list.count) return false;
    auto id = list.ids[index];
    if (regrant) {
      if (!carrier(item).unit || abilityKind(id) != AbilityKind::Item) return false;
      {
        ObjectScope scope;
        if (!detachGrant(item, index, id)) return false;
      }
      return equipGrant(item, index, id, true);
    }
    auto tail = --list.count;
    list.ids[index] = list.ids[tail];
    return commitList(item, list, index, false, {}, [&] {
      if (!detachGrant(item, index, id)) return false;
      eraseGrantLink(item, index, tail);
      return true;
    });
  }

  size_t constructGrant(size_t item, uint32_t id, const std::function<size_t(size_t)>& factory,
                        std::optional<unsigned> index) {
    if (world.grants.empty() || world.switching || world.fault) return 0;
    auto tag = AgentIdentity(item);
    auto first = world.grants.lower_bound({tag, 0});
    if (first == world.grants.end() || first->first.item != tag) return 0;
    if (!index) index = Grants::next(item, id);
    if (!index) return 0;
    auto it = world.grants.find({tag, *index});
    if (it == world.grants.end() || objects::rawcode::toEngine(it->second.key.id) != id) return 0;
    // A nested callback can change the rule for a later equip. Capture this one now.
    auto overlay = it->second;
    return world.variants.construct(overlay, world.source, world.data, world.map[objects::Kind::Ability],
                                    [&](size_t row) {
      auto a = factory(row);
      if (a && !writeDefinition({a, id}, overlay.fields)) {
        if (cachedDefinition(a) == row) bindDefinition(a, 0);
        log("could not retain granted ability definition");
      }
      return a;
    });
  }

  // An agent may have disappeared between the last edit and the game save.
  // Only reconnect a surviving identity on its original owner and ability chain.
  bool restoreVariants() {
    for (auto& [tag, list] : world.lists) {
      auto item = resolveIdentity(tag);
      if (item && (AgentClassId(item) != 'item' || itemType(item) != list.type)) return false;
    }
    auto& pending = world.variants.incoming();
    if (pending.empty() && world.pendingTints.empty() && world.pendingGrants.empty()) return true;
    for (auto& [slot, overlay] : world.pendingGrants) {
      auto item = resolveIdentity(slot.item);
      if (!item) continue;
      if (AgentClassId(item) != 'item' || slot.index >= g_build->inventory.capacity ||
          !objects::validAbilityOverlay(overlay, world.source, world.data)) return false;
      auto list = Grants::declarations(item);
      if (slot.index < list.count && list.ids[slot.index] == objects::rawcode::toEngine(overlay.key.id))
        world.grants.emplace(slot, std::move(overlay));
    }
    world.pendingGrants.clear();
    for (auto& [tag, tint] : world.pendingTints) {
      auto item = resolveIdentity(tag);
      if (item && (AgentClassId(item) != 'item' || itemType(item) != tint.type)) return false;
    }
    for (auto& [tag, saved] : pending) {
      auto a = resolveIdentity(tag);
      if (!a) continue;
      auto unit = resolveIdentity(saved.owner);
      if (!unit || AgentClassId(unit) != '+w3u') return false;
      bool found = false;
      VisitAbilities(unit, [&](size_t member) { found = member == a; return !found; });
      if (!found || AbilityId(a) != objects::rawcode::toEngine(saved.overlay.key.id) ||
          !definitionAvailable({a, AbilityId(a)}) ||
          !objects::validAbilityOverlay(saved.overlay, world.source, world.data)) return false;
    }
    ObjectScope scope;
    for (auto& [tag, saved] : pending) {
      auto a = resolveIdentity(tag);
      if (a && !world.variants.assign(a, std::move(saved), world.source, world.data,
                                      world.map[objects::Kind::Ability])) return false;
    }
    pending.clear();
    for (auto& [tag, tint] : world.pendingTints) {
      if (auto item = resolveIdentity(tag)) {
        world.tints.emplace(tag, tint);
        refreshAppearance(item);
      }
    }
    world.pendingTints.clear();
    return true;
  }

  void releaseVariants() {
    if (world.items.size() >= world.sweepAt) {
      std::erase_if(world.items, [](auto tag) { return !resolveIdentity(tag); });
      world.sweepAt = world.items.size() * 2 + 1024;
    }
    std::erase_if(world.orders, [](const auto& entry) { return !resolveIdentity(entry.first); });
    std::erase_if(world.lists, [](const auto& entry) { return !resolveIdentity(entry.first); });
    std::erase_if(world.grants, [](const auto& entry) { return !resolveIdentity(entry.first.item); });
    std::erase_if(world.tints, [](const auto& entry) { return !resolveIdentity(entry.first); });
    if (!world.variants.sweep()) world.fault = true;
  }

  bool accessObjects(bool write, const std::function<bool(const objects::Source&, objects::Database&)>& fn,
                     Receipt& receipt) {
    if (!world.ready() || world.fault || world.switching) return false;
    ObjectScope scope;
    if (!write) return fn(world.source, world.receipt ? world.draft : world.data);
    // Copy the published state once per batch. Later Lua calls roll back
    // their own writes on failure, preserving earlier edits and callbacks.
    if (!world.receipt) world.draft = world.data;
    if (!fn(world.source, world.draft)) {
      if (!world.receipt) world.draft.clear();
      return false;
    }
    if (!world.receipt)
      world.receipt = std::make_shared<std::optional<Publication>>();
    receipt = world.receipt;
    return true;
  }

  bool restoreObjects(std::string_view bytes) {
    if (!world.ready() || world.switching || world.fault) return false;
    ObjectScope scope;
    auto raw = objects::snapshot::unpack(bytes);
    if (!raw) return false;
    auto rows = objects::snapshot::decode(world.packages, *raw, &world.variants.incoming(),
                                          &world.pendingTints, &world.pendingGrants, &world.lists);
    if (!rows || (g_build->inventory.declaredId && !world.lists.empty())) return false;
    auto next = world.references.prepare(world.source, world.data, world.data, *rows);
    if (commit(std::move(next)) != Publication::Applied) return false;
    log(std::format("object restore {} bytes, {} encoded", raw->size(), bytes.size()));
    return true;
  }

  static Publication applyDraft() {
    // Reserve inert slots before touching the native records. A rejection
    // must leave the last published snapshot intact, including on first use.
    auto next = world.references.prepare(world.source, world.data, std::move(world.draft));
    auto lists = world.lists;
    preserveGrants(next, lists);
    auto bytes = objects::snapshot::pack(objects::snapshot::encode(
        world.packages, world.initial, next.edits, world.variants.bindings(), world.tints, world.grants, lists));
    if (bytes.empty() || !mods::ReserveObjects(bytes.size())) return Publication::Rejected;
    auto result = commit(std::move(next));
    if (result == Publication::Applied) {
      world.lists.swap(lists);
      mods::SaveObjects(bytes);
    }
    return result;
  }

  void flushObjects() {
    if (world.switching) return;
    releaseVariants();
    if (!world.receipt) return;
    if (world.fault) {
      *world.receipt = Publication::Fault;
      world.receipt.reset();
      return;
    }
    ObjectScope scope;
    auto receipt = std::move(world.receipt);
    auto result = applyDraft();
    *receipt = result;
    if (result != Publication::Applied)
      log(result == Publication::Fault ? "publication fault" : "publication rejected");
  }
} // namespace classic

classic::Publication classic::publish(const packages::Plan& plan, const objects::Database& runtime) {
  if (world.fault) return Publication::Fault;
  if (world.receipt || world.switching || !world.ready())
    return Publication::Rejected;
  ObjectScope scope;
  objects::Database stage;
  std::string error;
  if (!objects::evaluate(plan, stage, error, &world.source)) {
    log(error);
    return Publication::Rejected;
  }
  auto next = world.references.prepare(world.source, world.data, std::move(stage), runtime);
  auto lists = world.lists;
  preserveGrants(next, lists);
  auto result = commit(std::move(next));
  if (result == Publication::Applied) world.lists.swap(lists);
  return result;
}
