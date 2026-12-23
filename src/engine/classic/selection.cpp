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
    constexpr size_t firstSlot = 125;
    constexpr size_t countSlot = 126;

    constexpr size_t groupFirstSlot = 129;
    constexpr size_t groupCountSlot = 130;
    constexpr size_t activeSlot = 131;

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
      return RefersTo(site, b.manager) && MemRead<size_t>(site - 4) == g_engineBase + b.game;
    }

    size_t LocalPlayer(const SelectionLayout& b, size_t manager) {
      const auto h = CallFn<HPlayer>("GetLocalPlayer");
      if (!h) return 0;
      const auto fn = g_engineBase + b.resolvePlayer;
      if (b.playerApi == PlayerApi::Manager)
        return reinterpret_cast<size_t(__thiscall*)(size_t, HPlayer)>(fn)(manager, h);
      if (b.playerApi == PlayerApi::Stack)
        return reinterpret_cast<size_t(__cdecl*)(HPlayer)>(fn)(h);
      return reinterpret_cast<size_t(__fastcall*)(HPlayer)>(fn)(h);
    }

    HUnit Handle(const SelectionLayout& b, size_t manager, size_t unit) {
      const auto fn = g_engineBase + b.toHandle;
      const uint32_t handle = b.manager
        ? reinterpret_cast<uint32_t(__thiscall*)(size_t, size_t, int)>(fn)(manager, unit, 0)
        : reinterpret_cast<uint32_t(__cdecl*)(size_t, bool)>(fn)(unit, true);
      return reinterpret_cast<HUnit>(static_cast<size_t>(handle));
    }
  }

  bool ReadSelection(Selection& out, SelectionQuery query) {
    out = {};
    const auto& b = g_build->selection;
    if (!BindingsMatch(b)) return false;
    size_t manager = 0;
    if (b.manager) {
      const auto game = MemRead(g_engineBase + b.game);
      if (!game) return false;
      manager = reinterpret_cast<size_t(__thiscall*)(size_t)>(g_engineBase + b.manager)(game);
      if (!manager) return false;
    }
    const auto player = LocalPlayer(b, manager);
    const auto selection = player ? MemRead(player + b.selection) : 0;
    if (!selection) return true;
    const auto count = MemRead<uint32_t>(selection + countSlot * sizeof(size_t));
    if (!count) return true;
    if (count > out.units.size()) return false;

    out.count = count;
    if (query == SelectionQuery::Count) return true;
    const auto focus = MemRead(selection + focusSlot * sizeof(size_t));
    std::array<size_t, 12> members{};
    auto node = MemRead(selection + firstSlot * sizeof(size_t));
    for (unsigned i = 0; i < count; ++i) {
      if (static_cast<intptr_t>(node) <= 0) return false;
      const auto unit = MemRead(node + 2 * sizeof(size_t));
      if (!unit) return false;
      if (query == SelectionQuery::Subgroups) {
        members[i] = unit;
      } else if (query == SelectionQuery::Units || unit == focus) {
        const auto h = Handle(b, manager, unit);
        if (!h) return false;
        if (unit == focus) out.primary = h;
        if (query == SelectionQuery::Primary) return true;
        out.units[i] = h;
      }
      node = MemRead(node + sizeof(size_t));
    }
    if (query != SelectionQuery::Subgroups) return true;

    // The Tab cursor points at the embedded list, past the node links.
    // Match every borrowed pointer against the flat selection exactly once
    // before passing it to the handle resolver.
    const auto groups = MemRead<uint32_t>(selection + groupCountSlot * sizeof(size_t));
    if (!groups || groups > count) return false;
    const auto active = MemRead(selection + activeSlot * sizeof(size_t));
    auto group = MemRead(selection + groupFirstSlot * sizeof(size_t));
    unsigned used = 0;
    for (unsigned i = 0; i < groups; ++i) {
      if (static_cast<intptr_t>(group) <= 0) return false;
      const auto list = group + 2 * sizeof(size_t);
      const auto n = MemRead<uint32_t>(list + 4 * sizeof(size_t));
      if (!n || n > count - used) return false;
      node = MemRead(list + 3 * sizeof(size_t));
      for (unsigned j = 0; j < n; ++j) {
        if (static_cast<intptr_t>(node) <= 0) return false;
        const auto unit = MemRead(node + 2 * sizeof(size_t));
        const auto end = members.begin() + count;
        const auto found = std::find(members.begin(), end, unit);
        if (!unit || found == end) return false;
        *found = 0;
        const auto h = Handle(b, manager, unit);
        if (!h) return false;
        out.units[used++] = h;
        node = MemRead(node + sizeof(size_t));
      }
      if (active == list) out.active = i + 1;
      out.ends[i] = used;
      group = MemRead(group + sizeof(size_t));
    }
    out.groups = groups;
    return used == count;
  }
}
