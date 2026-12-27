#include "pch.h"
#include "engine/classic/jass/symbols.h"
#include "engine/classic/jass/callback_session.h"
#include "engine/classic/jass/string.h"
#include <bit>

namespace classic {
  namespace {
    constexpr size_t W = sizeof(size_t);
    constexpr size_t typeOffset = 6 * W;
    constexpr size_t payload = typeOffset + 2 * sizeof(uint32_t);
    enum Kind : uint32_t {
      Nothing = 0, Code = 3, Integer, Real, String, Handle, Boolean,
      IntegerArray, RealArray, StringArray, HandleArray, BooleanArray
    };

    const char* typeName(uint32_t kind) {
      switch (kind) {
      case Nothing: return "nothing";
      case Code: return "code";
      case Integer: return "integer";
      case Real: return "real";
      case String: return "string";
      case Handle: return "handle";
      case Boolean: return "boolean";
      default: return "unknown";
      }
    }

    bool isArray(uint32_t kind) { return kind >= IntegerArray && kind <= BooleanArray; }
    uint32_t element(uint32_t kind) { return isArray(kind) ? kind - IntegerArray + Integer : kind; }
    ScriptSymbols globals{ScriptSymbols::Table::Globals}, functions{ScriptSymbols::Table::Functions};
  }

  void ScriptSymbols::clear() {
    entries.clear();
    owner = table = 0;
  }

  bool ScriptSymbols::bind(size_t vm) {
    // Both directories are relative to the code table on all supported builds.
    auto distance = source == Table::Globals ? 11 * W : W;
    auto current = MemRead(vm + g_build->vmCode - distance);
    if (!current || MemRead<uint32_t>(current + W) != 3 * W) return false;
    if (owner == vm && table == current) return true;

    clear();
    // Intrusive lists terminate in a tagged link. A repeated node/name
    // indicates an inconsistent table. Never publish a partial directory.
    for (auto node = MemRead(current + 3 * W); node && !(node & 1); node = MemRead(node + 4 * W)) {
      auto name = MemRead<const char*>(node + 5 * W);
      if (!name || !*name || !entries.emplace(name, node).second) {
        clear();
        return false;
      }
    }
    owner = vm;
    table = current;
    return true;
  }

  const ScriptSymbols* scriptGlobals() {
    const auto vm = SelectedScriptVM();
    return vm && globals.bind(vm) ? &globals : nullptr;
  }

  const ScriptSymbols* scriptFunctions() {
    const auto vm = SelectedScriptVM();
    return vm && functions.bind(vm) ? &functions : nullptr;
  }

  void resetScriptSymbols() {
    globals.clear();
    functions.clear();
  }

  const char* ScriptSignature::parameter(size_t i) const { return typeName(parameters[i]); }

  std::optional<ScriptSignature> ScriptSymbols::signature(std::string_view name) const {
    auto it = entries.find(name);
    if (it == entries.end()) return {};
    if (source != Table::Functions) return {};
    // PC follows the declaration. Each instruction occupies two 32-bit
    // words on both architectures. Parameters are already in source order.
    auto pc = MemRead<const uint32_t*>(it->second + 6 * W);
    auto result = MemRead<uint32_t>(it->second + 7 * W);
    if (!pc || result > UINT8_MAX || pc[-2] != (0x03000000 | result << 16)) return {};
    ScriptSignature signature{typeName(result)};
    if ((*pc >> 24) == 0x08) {
      signature.count = static_cast<uint8_t>(*pc >> 8);
      if (!signature.count) return {};
      for (int i = 0; i < signature.count; ++i, pc += 2) {
        if ((*pc >> 24) != 0x08 || static_cast<uint8_t>(*pc >> 8) != signature.count - i) return {};
        signature.parameters[i] = static_cast<uint8_t>(*pc >> 16);
      }
    }
    return signature;
  }

  std::string_view ScriptSymbols::next(std::optional<std::string_view> previous) const {
    auto it = previous ? entries.upper_bound(*previous) : entries.begin();
    return it == entries.end() ? std::string_view{} : it->first;
  }

  ScriptType ScriptSymbols::type(std::string_view name) const {
    auto it = entries.find(name);
    if (it == entries.end() || source != Table::Globals) return {"unknown", false};
    auto kind = MemRead<uint32_t>(it->second + typeOffset);
    return {typeName(element(kind)), isArray(kind)};
  }

  ScriptValue ScriptSymbols::read(std::string_view name, std::optional<uint32_t> index) const {
    auto it = entries.find(name);
    if (it == entries.end()) return {};
    if (source != Table::Globals) return {};
    auto node = it->second;
    auto kind = MemRead<uint32_t>(node + typeOffset);
    if (kind != MemRead<uint32_t>(node + typeOffset + 4) || isArray(kind) != index.has_value())
      return {};
    auto scalar = element(kind);
    if (scalar != Integer && scalar != Real && scalar != String && scalar != Boolean) return {};

    auto address = node + payload;
    if (index) {
      // The array can materialize or grow between reads, even in one handler.
      auto array = MemRead(address);
      if (!array) return {};
      auto count = array + g_build->jass.arrayCount;
      if (*index >= MemRead<uint32_t>(count)) return {};
      auto values = MemRead(count + W);
      if (!values) return {};
      address = values + sizeof(uint32_t) * *index;
    }
    auto bits = MemRead<uint32_t>(address);
    switch (scalar) {
    case Integer: return std::bit_cast<int32_t>(bits);
    case Real: return std::bit_cast<float>(bits);
    case String: return ReadJassString(owner, bits);
    case Boolean: return bits != 0;
    default: return {};
    }
  }
}
