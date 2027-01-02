#include "pch.h"
#include "engine/classic/adapter.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/objects/assets.h"
#include "engine/classic/jass/symbols.h"
#include "engine/classic/detour.h"
#include "engine/classic/jass/vm.h"
#include "lua/compile.h"
#include <algorithm>
#include <detours/detours.h>
#include <deque>
#include <list>

namespace {
  using packages::Declaration;
  using packages::Declarations;
  enum class Token : uint32_t { Function = 6, Native = 9, Type = 10, Global = 42, Constant = 43 };

  // Only the global declaration table. Interned identifiers, local variables
  // and references in the parser are not evidence of a declaration.
  bool declarations(size_t table, Declarations& out) {
    constexpr size_t word = sizeof(size_t);
    if (MemRead<uint32_t>(table + word) != 3 * word) return false;
    for (auto node = MemRead<size_t>(table + 3 * word); node && !(node & 1);
         node = MemRead<size_t>(node + 4 * word)) {
      auto name = MemRead<const char*>(node + 5 * word);
      auto binding = MemRead<size_t>(node + 6 * word);
      if (!name) continue;
      if (!binding) {
        if (std::string_view(name) == "handle") out.emplace(name, Declaration::Type);
        continue;
      }
      switch (MemRead<Token>(binding + word)) {
      case Token::Function: out.emplace(name, Declaration::Function); break;
      case Token::Native: out.emplace(name, Declaration::Native); break;
      case Token::Type: out.emplace(name, Declaration::Type); break;
      case Token::Global: out.emplace(name, Declaration::Global); break;
      case Token::Constant: out.emplace(name, Declaration::Constant); break;
      }
    }
    return true;
  }

  struct File { const char* path; const char* source; };
  struct Batch {
    std::vector<packages::Asset> assets;
    std::vector<File> files;

    explicit Batch(std::vector<packages::Asset> sources) : assets(std::move(sources)) {
      for (auto& a : assets) files.push_back({a.path.c_str(), a.bytes.c_str()});
      files.push_back({});
    }
  };

  // The game owns its original list. Each compiler invocation borrows
  // separate, stable continuations until Session discovery or reset.
  struct Pass {
    size_t context;
    packages::Compilation compilation;
    std::deque<Batch> batches;
    std::string receipt;
  };
  std::list<Pass> passes;
  uint64_t serial{};

  bool extend(size_t context) {
    const auto& layout = g_build->scriptReader;
    auto& cursor = *reinterpret_cast<const File**>(context + layout.cursor);
    if (!cursor || cursor->source) return false;
    auto pass = std::ranges::find_if(passes, [&](const Pass& p) {
      return p.context == context && !p.batches.empty() && cursor == &p.batches.back().files.back();
    });
    if (pass == passes.end()) {
      auto path = MemRead<const char*>(context + layout.path);
      if (!path || (_stricmp(path, "war3map.j") && _stricmp(path, "scripts\\war3map.j"))) return false;
    } else if (!pass->receipt.empty()) return false;

    auto plan = classic::loadingPlan();
    if (!plan || std::ranges::none_of(*plan, [](auto& p) { return !p.compile.empty(); })) return false;
    Declarations symbols;
    if (!declarations(context + layout.globals, symbols)) return false;
    if (pass == passes.end()) {
      auto defined = [&](const char* key) {
        auto it = symbols.find(key);
        return it != symbols.end() && it->second == Declaration::Function;
      };
      if (!defined("config") || !defined("main")) return false;
      pass = passes.emplace(passes.end(), context);
    }
    auto& compilation = pass->compilation;
    auto files = compilation.next(*plan, symbols);
    for (auto& msg : compilation.diagnostics) SessionTrace(msg.c_str());
    compilation.diagnostics.clear();
    if (files.empty()) {
      if (compilation.included.empty()) return false;
      // Multiple passes may finish. Only the one installed in the active VM
      // admits its packages, including libraries without an initializer.
      do {
        pass->receipt = "SHW3Compiled" + std::to_string(++serial);
      } while (symbols.contains(pass->receipt));
      files.push_back({"SHW3\\receipt.j", "function " + pass->receipt +
                       " takes nothing returns nothing\nendfunction\n"});
    }
    cursor = pass->batches.emplace_back(std::move(files)).files.data();
    return true;
  }

#ifndef _M_X64
  int (__thiscall* nextSource)(size_t);
  int __fastcall OnNextSource(size_t context, void*) {
    auto end = nextSource(context);
    return end && extend(context) ? nextSource(context) : end;
  }
#endif
  int (__cdecl* nextBuffer)(size_t);
  int __cdecl OnNextBuffer(size_t scanner) {
    constexpr int endOfInput = 1;
    auto result = nextBuffer(scanner);
    if (result == endOfInput) extend(MemRead<size_t>(scanner));
    return result;
  }
}

bool AttachScriptCompiler(size_t base, const GameBuild& build) {
  auto address = base + build.scriptReader.entry;
  if (MemRead<uint32_t>(address) != build.scriptReader.prefix) return false;
  auto attach = [address](auto& original, auto hook) {
    original = reinterpret_cast<std::remove_reference_t<decltype(original)>>(address);
    return classic::AttachDetour(reinterpret_cast<void**>(&original), reinterpret_cast<void*>(hook)) == NO_ERROR;
  };
#ifndef _M_X64
  if (build.scriptReader.abi == ScriptReaderAbi::NextSource) return attach(nextSource, OnNextSource);
#endif
  return build.scriptReader.abi == ScriptReaderAbi::NextBuffer && attach(nextBuffer, OnNextBuffer);
}

std::map<std::string, std::string> classic::takeCompiledScripts() {
  decltype(passes) completed;
  completed.swap(passes);
  if (completed.empty()) return {};
  auto vm = scriptFunctions();
  if (!vm) return {};
  for (auto& pass : completed) {
    if (!pass.receipt.empty() && vm->contains(pass.receipt))
      return std::move(pass.compilation.included);
  }
  return {};
}

void classic::resetCompiledScripts() { passes.clear(); }
