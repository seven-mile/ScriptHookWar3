#include "pch.h"
#include "engine/classic/jass/agent.h"
#include "engine/classic/jass/native_table.h"

namespace classic {
  namespace {
    size_t Target(size_t site) {
      const auto op = MemRead<BYTE>(site);
      return op == 0xe8 || op == 0xe9 ? MemReadOffsetPtr<size_t>(site + 1) : 0;
    }

    // The virtual class ID used by native checked casts is independent
    // of the unit/item rawcode and of the JASS return declaration.
    std::string_view WidgetKind(size_t object) {
      constexpr size_t classIdSlot = 7;
      const auto fn = MemRead(MemRead(object) + classIdSlot * sizeof(size_t));
      switch (reinterpret_cast<uint32_t(__thiscall*)(size_t)>(fn)(object)) {
      case 0x2b773375: return "unit";         // +w3u
      case 0x6974656d: return "item";
      case 0x2b773364: return "destructable"; // +w3d
      default: return "widget";
      }
    }
  }

  bool AgentBindingsMatch() {
    const auto& b = g_build->agents;
    const auto native = GetNativeFuncNode(b.api == ResolverApi::Manager ? "GetWidgetLife" : "SaveAgentHandle");
    if (!native) return false;
    auto fn = reinterpret_cast<size_t>(native.address());
    if (b.helper) {
      fn = Target(fn + b.helperCall);
      if (fn != g_engineBase + b.helper) return false;
    }
    const auto target = Target(fn + b.call);
    if (b.castCall)
      return target && target == Target(g_engineBase + b.resolve + b.castCall);
    return target == g_engineBase + b.resolve;
  }

  size_t AgentManager() {
    const auto& b = g_build->agents;
    if (!b.manager) return 0;
    const auto game = MemRead(g_engineBase + b.game);
    return game ? reinterpret_cast<size_t(__thiscall*)(size_t)>(g_engineBase + b.manager)(game) : 0;
  }

  size_t BorrowAgent(size_t handle) {
    if (!handle) return 0;
    const auto& b = g_build->agents;
    const auto fn = g_engineBase + b.resolve;
    if (b.api == ResolverApi::Stack)
      return reinterpret_cast<size_t(__cdecl*)(size_t)>(fn)(handle);
    if (b.api == ResolverApi::Fastcall)
      return reinterpret_cast<size_t(__fastcall*)(size_t)>(fn)(handle);
    const auto manager = AgentManager();
    return manager ? reinterpret_cast<size_t(__thiscall*)(size_t, size_t)>(fn)(manager, handle) : 0;
  }

  std::optional<Agent> ResolveAgent(size_t handle, std::string_view declared) {
    const auto& b = g_build->agents;
    const auto object = BorrowAgent(handle);
    if (!object) return std::nullopt;
    uint64_t identity;
    std::memcpy(&identity, reinterpret_cast<const void*>(object + b.tag), sizeof identity);
    return Agent{identity, declared == "widget" ? WidgetKind(object) : declared};
  }
}
