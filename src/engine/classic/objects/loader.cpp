#include "pch.h"
#include "engine/classic/adapter.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "lua/object_data.h"
#include "objects/map_wire.h"
#include "engine/classic/objects/objects.h"
#include "engine/classic/objects/assets.h"
#include <bit>
#include <detours/detours.h>
#include <filesystem>

const objects::Source::Backend& GameSource();
bool AttachMapLayers(size_t, const GameBuild&);

namespace {
  using objects::wire::Records;
  using objects::wire::encode;
  using objects::wire::Merge;
  std::filesystem::path directory;

  struct DataWorld {
    objects::Database data;
    bool switching = false;
    bool fault = false;
#ifdef SHW3_TEST_PUBLICATION
    int request = 0;
#endif
    packages::Plan packages;
    objects::Source source;
    objects::ByKind<std::string> map;
    objects::ByKind<bool> loaded;
    bool evaluated = false, failed = false;
    bool ready() const {
      if (failed) return false;
      for (const auto& spec : objects::families)
        if (!loaded[spec.kind]) return false;
      return true;
    }
  };
  DataWorld world;
  bool dataMode = false;
  void log(std::string msg) {
    SessionTrace(msg.c_str());
    OutputDebugStringA(("SHW3 objects " + msg + "\n").c_str());
  }
  bool evaluate() {
    std::string error;
    try {
      auto plan = packages::discover(directory);
      if (!objects::evaluate(plan, world.data, error, &world.source)) {
        log("rejected " + error);
        return false;
      }
      world.packages = std::move(plan);
      return true;
    } catch (const std::exception& e) {
      log(std::string("rejected ") + e.what());
      return false;
    }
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
  bool baseline() {
    auto started = GetTickCount64();
    if (!world.source.load(mounted, &GameSource())) {
      log("missing or malformed source table");
      return false;
    }
    for (const auto& spec : objects::families) {
      auto& bytes = world.map[spec.kind];
      bytes = mounted(std::string("war3map") + spec.extension);
      if (bytes.empty()) {
        constexpr uint32_t empty[] = {2, 0, 0};
        bytes.assign(reinterpret_cast<const char*>(empty), sizeof(empty));
      }
      if (!Merge(bytes, {}, spec.kind, nullptr, &world.source.map))
        return false;
    }
    log(std::format("source {} {} {} {}ms", world.source.ids[objects::Kind::Unit].size(),
                    world.source.ids[objects::Kind::Ability].size(), world.source.map.size(),
                    GetTickCount64() - started));
    return true;
  }
  struct Context {
    void* self;
    const Records& records;
    objects::Kind kind;
    bool called;
  };

  int __fastcall Combine(Stream* input, int mode, void* arg) {
    auto& ctx = *static_cast<Context*>(arg);
    ctx.called = true;
    if (mode || !input || input->vtable != streamVtable || input->start || input->cursor ||
        input->length > 16 * 1024 * 1024)
      return parse(input, mode, ctx.self);
    std::string bytes(input->data, input->length);
    if (world.map[ctx.kind] != bytes) {
      world.failed = true;
      log("map source mismatch");
      return parse(input, mode, ctx.self);
    }
    if (!Merge(bytes, ctx.records, ctx.kind, nullptr, nullptr, true)) {
      world.failed = true;
      OutputDebugStringA("ScriptHookWar3: object collision or unsupported map, "
                         "keeping original\n");
      return parse(input, mode, ctx.self);
    }
    if (bytes.size() > UINT32_MAX) return parse(input, mode, ctx.self);
    Stream merged{streamVtable, bytes.data(), 0, UINT32_MAX, static_cast<uint32_t>(bytes.size()), 0};
    auto result = parse(&merged, 0, ctx.self);
    world.loaded[ctx.kind] = !g_build->objects.byteResult() || result != 0;
    log(std::format("parsed {} {} bytes result {}", objects::family(ctx.kind).name,
                    bytes.size(), result));
    return result;
  }

#ifdef _M_X64
  int OnLoad(void* self, const char* path) {
#else
  int __fastcall OnLoad(void* self, void*, const char* path) {
#endif
    const auto vtable = MemRead(self);
    const objects::Family* spec = nullptr;
    for (const auto& candidate : objects::families)
      if (fileVtables[candidate.kind] == vtable) {
        spec = &candidate;
        break;
      }
    if (!spec || !path || _stricmp(path, "war3map"))
      return original(self, path);
    SessionTrace((std::string("war3map") + spec->extension).c_str());
    if (!world.evaluated) {
      world.evaluated = true;
      if (!baseline() || !evaluate() || !mount())
        world.failed = true;
      log("initial " + std::to_string(world.data.size()));
    }
    if (world.failed)
      return original(self, path);
    auto records = encode(world.source, world.data, spec->kind);
    Context ctx{self, records, spec->kind, false};
    const int result = readObject(path, spec->extension, Combine, &ctx, 0);
    if (ctx.called || result)
      return result;
    constexpr uint32_t empty[] = {2, 0, 0};
    Stream input{
        streamVtable, reinterpret_cast<const char*>(empty), 0, UINT32_MAX, sizeof(empty), 0};
    return Combine(&input, 0, &ctx);
  }
} // namespace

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
  dataMode = objects::hasSources(directory);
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
  if (!AttachMapLayers(base, build))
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
  return DetourAttach(reinterpret_cast<PVOID*>(&original), reinterpret_cast<PVOID>(OnLoad)) ==
         NO_ERROR;
}

const packages::Plan& classic::sessionPlan() {
  static const packages::Plan empty;
  return !world.ready() ? empty : world.packages;
}
void classic::objectSessionEnd() {
  if (!dataMode)
    return;
  restoreSource();
  unmountAssets();
  world = {};
}

bool classic::updateSource(objects::Database stage, const objects::Database& runtime,
                           objects::Changes& out) {
  if (!g_build->view || world.fault || world.switching || !world.ready())
    return false;
  world.switching = true;
  struct Leave { ~Leave() { world.switching = false; } } leave;
  auto candidate = objects::prepare(world.source, world.data, std::move(stage), runtime);
  if (candidate.changes.requiresRegistration())
    return false;
  if (!candidate.changes.modified.empty() &&
      !activateSource(world.source, candidate.edits, world.map))
    return false;
  world.data.swap(candidate.edits);
  out = std::move(candidate.changes);
  return true;
}

bool classic::parseSource(const std::string& bytes, void* file) {
  if (bytes.size() > UINT32_MAX) return false;
  Stream s{streamVtable, bytes.data(), 0, UINT32_MAX, static_cast<uint32_t>(bytes.size()), 0};
  const auto result = parse(&s, 0, file);
  return (!g_build->objects.byteResult() || result) && s.cursor == s.length;
}

#ifdef SHW3_TEST_SOURCE
#include "../../../../tests/clients/source_view.inc"
#endif

classic::Publication classic::publish(objects::Database stage, const objects::Database& runtime) {
  if (world.fault) return Publication::Fault;
  if (!g_build->view || !g_build->definitions || !g_build->publication)
    return Publication::Rejected;
  if (world.switching || !world.ready())
    return Publication::Rejected;
  world.switching = true;
  struct Leave { ~Leave() { world.switching = false; } } leave;
  auto next = objects::prepare(world.source, world.data, std::move(stage), runtime);
  if (next.changes.requiresRegistration())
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
  if (!next.changes.modified.empty()) {
    world.fault = true;
    auto result = publishRecords(world.source, next, world.map);
    world.fault = result == Publication::Fault;
    if (result != Publication::Applied) return result;
  }
  world.data.swap(next.edits);
  return Publication::Applied;
}

#ifdef SHW3_TEST_PUBLICATION
bool classic::requestPublication(bool boost) {
  if (world.packages.empty() || world.packages.back().id != "golden" ||
      !world.packages.back().scripts[1].starts_with("local boost = false"))
    return false;
  world.request = boost ? 1 : -1;
  return true;
}
void classic::testPublication() {
  if (!world.request) return;
  auto plan = world.packages;
  if (std::exchange(world.request, 0) == 1)
    plan.back().scripts[1].replace(14, 5, "true");
  objects::Database next;
  std::string error;
  if (!objects::evaluate(plan, next, error, &world.source) ||
      publish(std::move(next)) != Publication::Applied)
    log("publication failed " + error);
  else log("published");
}
#endif
