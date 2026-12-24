#include "pch.h"
#include "engine/classic/selection.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include "engine/classic/jass/call.h"

namespace classic {
  namespace {
    // Both layouts use the same pointer-sized slots. The local UI's
    // subgroup focus and its selected list are distinct from the synchronized
    // selection. The focus can survive ClearSelection.
    constexpr size_t focusSlot = 118; // +0x1d8 on Win32
    constexpr size_t itemSlot = 121;
    constexpr size_t firstSlot = 125;
    constexpr size_t countSlot = 126;

    constexpr size_t groupFirstSlot = 129;
    constexpr size_t groupCountSlot = 130;
    constexpr size_t activeSlot = 131;

    // Intrusive nodes have two links followed by the payload. A group
    // embeds a list as its payload, with its own head and member count.
    constexpr size_t nextOffset = sizeof(size_t);
    constexpr size_t payloadOffset = 2 * sizeof(size_t);
    constexpr size_t listHeadOffset = 3 * sizeof(size_t);
    constexpr size_t listCountOffset = 4 * sizeof(size_t);

    bool RefersTo(size_t site, size_t rva) {
      const auto op = MemRead<BYTE>(site);
      return (op == 0xe8 || op == 0xe9) &&
             MemReadOffsetPtr<size_t>(site + 1) == g_engineBase + rva;
    }

    bool BindingsMatch(const SelectionLayout& b) {
      // Check the registered native bodies once the VM is ready. We never
      // call FirstOfGroup or allocate a group to read the local selection.
      const auto test = GetNativeFuncNode("IsUnitSelected");
      const auto first = GetNativeFuncNode("FirstOfGroup");
      if (!test || !first) return false;
      const auto player = reinterpret_cast<size_t>(test.address());
      const auto group = reinterpret_cast<size_t>(first.address());
      if (!RefersTo(player + b.playerCall, b.resolvePlayer) ||
          !RefersTo(group + b.handleCall, b.toHandle)) return false;
      if (!b.manager) return true;
      const auto site = group + b.managerCall;
      return RefersTo(site, b.manager) && MemRead<size_t>(site - sizeof(uint32_t)) == g_engineBase + b.game;
    }

    size_t Manager(const SelectionLayout& b) {
      const auto game = MemRead(g_engineBase + b.game);
      return game ? reinterpret_cast<size_t(__thiscall*)(size_t)>(g_engineBase + b.manager)(game) : 0;
    }

    size_t Resolve(const SelectionLayout& b, size_t manager, size_t resolver, size_t handle) {
      const auto fn = g_engineBase + resolver;
      if (b.api == ResolverApi::Manager)
        return manager ? reinterpret_cast<size_t(__thiscall*)(size_t, size_t)>(fn)(manager, handle) : 0;
      if (b.api == ResolverApi::Stack)
        return reinterpret_cast<size_t(__cdecl*)(size_t)>(fn)(handle);
      return reinterpret_cast<size_t(__fastcall*)(size_t)>(fn)(handle);
    }

    template<class T> T Handle(const SelectionLayout& b, size_t manager, size_t object) {
      const auto fn = g_engineBase + b.toHandle;
      const uint32_t handle = b.manager
        ? reinterpret_cast<uint32_t(__thiscall*)(size_t, size_t, int)>(fn)(manager, object, 0)
        : reinterpret_cast<uint32_t(__cdecl*)(size_t, bool)>(fn)(object, true);
      return reinterpret_cast<T>(static_cast<size_t>(handle));
    }
  }

  uint64_t WidgetTag(size_t handle) {
    const auto& b = g_build->selection;
    const auto life = GetNativeFuncNode("GetWidgetLife");
    if (!life || !RefersTo(reinterpret_cast<size_t>(life.address()) + b.widgetCall, b.resolveWidget)) return 0;
    const auto manager = b.api == ResolverApi::Manager ? Manager(b) : 0;
    const auto object = Resolve(b, manager, b.resolveWidget, handle);
    // The agent table validates both a slot and a generation. A JASS
    // handle alone can already refer to a different item on the next tick.
    return object ? MemRead<uint64_t>(object + b.tag) : 0;
  }

  bool ReadSelection(Selection& out, SelectionQuery query) {
    out = {};
    const auto& b = g_build->selection;
    if (!BindingsMatch(b)) return false;
    const auto manager = b.manager ? Manager(b) : 0;
    if (b.manager && !manager) return false;
    const auto local = CallFn<HPlayer>("GetLocalPlayer");
    const auto player = local ? Resolve(b, manager, b.resolvePlayer, reinterpret_cast<size_t>(local)) : 0;
    const auto selection = player ? MemRead(player + b.selection) : 0;
    if (!selection) return true;
    const auto count = MemRead<uint32_t>(selection + countSlot * sizeof(size_t));
    if (!count) {
      if (query == SelectionQuery::Units) return true;
      const auto item = MemRead(selection + itemSlot * sizeof(size_t));
      if (item) out.item = Handle<HItem>(b, manager, item);
      return !item || out.item;
    }
    if (count > out.units.size()) return false;

    out.count = count;
    const auto focus = MemRead(selection + focusSlot * sizeof(size_t));
    std::array<size_t, Selection::capacity> members{};
    auto node = MemRead(selection + firstSlot * sizeof(size_t));
    for (unsigned i = 0; i < count; ++i) {
      if (static_cast<intptr_t>(node) <= 0) return false;
      const auto unit = MemRead(node + payloadOffset);
      if (!unit) return false;
      members[i] = unit;
      if (query != SelectionQuery::Focus || unit == focus) {
        const auto h = Handle<HUnit>(b, manager, unit);
        if (!h) return false;
        if (unit == focus) out.primary = h;
        if (query == SelectionQuery::Focus) return true;
        out.units[i] = h;
      }
      node = MemRead(node + nextOffset);
    }
    if (query != SelectionQuery::Snapshot) return true;

    // The Tab cursor points at the embedded list, past the node links.
    // Match every borrowed pointer against the flat selection exactly once
    // and reuse its already resolved handle.
    const auto groups = MemRead<uint32_t>(selection + groupCountSlot * sizeof(size_t));
    if (!groups || groups > count) return false;
    const auto active = MemRead(selection + activeSlot * sizeof(size_t));
    auto group = MemRead(selection + groupFirstSlot * sizeof(size_t));
    unsigned used = 0;
    for (unsigned i = 0; i < groups; ++i) {
      if (static_cast<intptr_t>(group) <= 0) return false;
      const auto list = group + payloadOffset;
      const auto n = MemRead<uint32_t>(list + listCountOffset);
      if (!n || n > count - used) return false;
      node = MemRead(list + listHeadOffset);
      for (unsigned j = 0; j < n; ++j) {
        if (static_cast<intptr_t>(node) <= 0) return false;
        const auto unit = MemRead(node + payloadOffset);
        const auto end = members.begin() + count;
        const auto found = std::find(members.begin(), end, unit);
        if (!unit || found == end) return false;
        *found = 0;
        out.grouped[used++] = out.units[found - members.begin()];
        node = MemRead(node + nextOffset);
      }
      if (active == list) out.active = i + 1;
      out.ends[i] = used;
      group = MemRead(group + nextOffset);
    }
    out.groups = groups;
    return used == count;
  }
}
