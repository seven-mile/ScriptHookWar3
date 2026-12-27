#include "pch.h"
#include "engine/classic/adapter.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/objects/assets.h"
#include <detours/detours.h>
#include <intrin.h>

namespace {
  struct File { const char* path; const char* source; };
  struct EngineFile { const char* path; const char* source; size_t flags{}, extra{}; };

  // Only the map's ordinary JASS batch participates. Other compiler clients
  // include AI scripts and map validation, and 1.31 also supports Lua maps.
  size_t mapReturn;
  template<class T, class Compile>
  size_t compose(void* caller, const T* input, Compile compile) {
    if (size_t(caller) != mapReturn || !input || !input[0].path || !input[1].path ||
        !input[2].path || !input[2].source || input[3].path ||
        _stricmp(input[1].path, "Blizzard.j"))
      return compile(input);

    auto plan = classic::loadingPlan();
    if (!plan) return compile(input);
    std::vector<T> files;
    for (const auto& package : *plan) {
      if (package.jass.empty()) continue;
      if (files.empty()) files.assign(input, input + 3);
      for (const auto& file : package.jass)
        files.push_back({file.path.c_str(), file.bytes.c_str()});
    }
    if (files.empty()) return compile(input);
    files.push_back({});
    // The engine consumes the borrowed array synchronously. Never retry a
    // failed compile without mods, which would change the program's symbols.
    auto program = compile(files.data());
    SessionTrace(program ? "JASS sources compiled" : "JASS source compilation failed");
    return program;
  }

#ifdef _M_X64
  using Engine = size_t(*)(void*, const EngineFile*, size_t, size_t, size_t);
  Engine engine;
  size_t OnEngine(void* self, const EngineFile* files, size_t error, size_t context, size_t options) {
#else
  using Fast3 = size_t(__fastcall*)(const File*, size_t, size_t);
  using Fast4 = size_t(__fastcall*)(const File*, size_t, size_t, size_t);
  using Cdecl = size_t(__cdecl*)(const File*, size_t, size_t, size_t);
  using Engine = size_t(__thiscall*)(void*, const EngineFile*, size_t, size_t, size_t);
  Fast3 fast3;
  Fast4 fast4;
  Cdecl stack;
  Engine engine;
  size_t __fastcall OnFast3(const File* files, size_t error, size_t context) {
    return compose(_ReturnAddress(), files, [&](auto f) { return fast3(f, error, context); });
  }
  size_t __fastcall OnFast4(const File* files, size_t error, size_t context, size_t options) {
    return compose(_ReturnAddress(), files, [&](auto f) { return fast4(f, error, context, options); });
  }
  size_t __cdecl OnStack(const File* files, size_t error, size_t context, size_t options) {
    return compose(_ReturnAddress(), files, [&](auto f) { return stack(f, error, context, options); });
  }
  size_t __fastcall OnEngine(void* self, void*, const EngineFile* files, size_t error, size_t context, size_t options) {
#endif
    return compose(_ReturnAddress(), files, [&](auto f) { return engine(self, f, error, context, options); });
  }
}

bool AttachScriptCompiler(size_t base, const GameBuild& build) {
  auto [entry, call, abi] = build.compiler;
  mapReturn = base + call + 5;
  if (MemRead<BYTE>(base + call) != 0xe8 || MemReadOffsetPtr<size_t>(base + call + 1) != base + entry) {
    SessionTrace("JASS compiler mismatch");
    return false;
  }
  auto attach = [=](auto& original, auto hook) {
    using Fn = std::remove_reference_t<decltype(original)>;
    original = reinterpret_cast<Fn>(base + entry);
    return DetourAttach(reinterpret_cast<void**>(&original), reinterpret_cast<void*>(hook)) == NO_ERROR;
  };
  switch (abi) {
#ifndef _M_X64
  case ScriptABI::Fast3: return attach(fast3, OnFast3);
  case ScriptABI::Fast4: return attach(fast4, OnFast4);
  case ScriptABI::Cdecl: return attach(stack, OnStack);
#endif
  case ScriptABI::Engine: return attach(engine, OnEngine);
  default: return false;
  }
}
