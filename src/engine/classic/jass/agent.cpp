#include "pch.h"
#include "engine/classic/jass/agent.h"
#include "engine/classic/jass/native_table.h"
#include "engine/classic/jass/call.h"

namespace classic {
  namespace {
    size_t Target(size_t site) {
      const auto op = MemRead<BYTE>(site);
      return op == 0xe8 || op == 0xe9 ? MemReadOffsetPtr<size_t>(site + 1) : 0;
    }

    // War3 class tags use the compiler's big-endian four-character literal order.
    static_assert('+w3u' == 0x2b773375);

    // The virtual class ID used by native checked casts is independent
    // of the unit/item rawcode and of the JASS return declaration.
    std::string_view WidgetKind(size_t object) {
      switch (AgentClassId(object)) {
      case '+w3u': return "unit";
      case 'item': return "item";
      case '+w3d': return "destructable";
      default: return "widget";
      }
    }
  }

  uint32_t AgentClassId(size_t object) {
    const auto classIdSlot = g_build->agents.classIdSlot;
    const auto fn = MemRead(MemRead(object) + classIdSlot * sizeof(size_t));
    return reinterpret_cast<uint32_t(__thiscall*)(size_t)>(fn)(object);
  }

  size_t resolveIdentity(uint64_t tag) {
    if (tag == UINT64_MAX) return 0;
    using Resolve = size_t(__thiscall*)(size_t);
    auto a = reinterpret_cast<Resolve>(g_engineBase + g_build->ability.resolveLink)(size_t(&tag));
    return a && AgentIdentity(a) == tag ? a : 0;
  }

  uint64_t AgentIdentity(size_t object) {
    uint64_t identity;
    std::memcpy(&identity, reinterpret_cast<const void*>(object + g_build->agents.tag), sizeof identity);
    return identity;
  }

  size_t AgentToHandle(size_t object) {
    if (!object) return 0;
    const auto fn = g_engineBase + g_build->handles.toHandle;
    if (!g_build->agents.manager)
      return reinterpret_cast<uint32_t(__cdecl*)(size_t, bool)>(fn)(object, true);
    const auto manager = AgentManager();
    return manager ? reinterpret_cast<uint32_t(__thiscall*)(size_t, size_t, int)>(fn)(manager, object, 0) : 0;
  }

  bool AgentBindingsMatch() {
    // A lazily materialized SaveAgentHandle helper is not a reliable
    // call-site witness. Check two distinct engine-owned players instead.
    if (g_build->agents.check == AgentLayout::Check::PlayerRoundTrip) {
      size_t previousObject = 0;
      uint64_t previousTag = UINT64_MAX; // Player 0 can legitimately have tag zero.
      for (int i : {0, 1}) {
        const auto h = CallFn<unsigned>("Player", i);
        const auto a = BorrowAgent(h);
        if (!a || a == previousObject || AgentClassId(a) != '+ply' ||
            AgentToHandle(a) != h || CallFn<int>("GetPlayerId", h) != i)
          return false;
        const auto tag = AgentIdentity(a);
        if (tag == UINT64_MAX || tag == previousTag) return false;
        previousObject = a;
        previousTag = tag;
      }
      return true;
    }
    const auto first = GetNativeFuncNode("FirstOfGroup");
    if (!first) return false;
    const auto group = reinterpret_cast<size_t>(first.address());
    const auto& h = g_build->handles;
    if (Target(group + h.handleCall) != g_engineBase + h.toHandle) return false;
    const auto& b = g_build->agents;
    if (b.manager) {
      const auto site = group + h.managerCall;
      if (Target(site) != g_engineBase + b.manager ||
          MemRead<size_t>(site - sizeof(uint32_t)) != g_engineBase + b.game) return false;
    }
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
    const auto object = BorrowAgent(handle);
    if (!object) return std::nullopt;
    return Agent{AgentIdentity(object), declared == "widget" ? WidgetKind(object) : declared};
  }
}
