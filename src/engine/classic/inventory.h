#pragma once
#include "engine/classic/ability.h"
#include "engine/classic/builds.inc"
#include <array>

namespace classic {
  struct Inventory {
    size_t unit{}, ability{};
    int capacity{};

    static Inventory borrow(size_t handle) {
      auto u = BorrowAgent(handle);
      auto a = InventorySlot(u);
      if (!a || AbilityOwner(a) != u) return {};
      return {handle, a, CallFn<int>("UnitInventorySize", handle)};
    }

    static const char* install(size_t handle, uint32_t id, int level) {
      auto u = BorrowAgent(handle);
      if (!u) return "invalid_unit";
      if (InventorySlot(u)) return "already_present";
      const auto levels = inventoryLevels(id);
      if (!levels) return "unknown_type";
      if (!*levels) return "wrong_class";
      if (level < 1 || level > *levels) return "invalid_level";

      size_t match;
      if (!UniqueAbility(u, id, match) || match) return "already_present";
      const auto identity = AgentIdentity(u);
      if (!CallFn<bool>("UnitAddAbility", handle, id)) return "not_applied";
      // Native calls can reenter. Never compensate a failure by removing an ID.
      u = BorrowAgent(handle);
      auto a = InventorySlot(u);
      if (!a || AgentIdentity(u) != identity || AbilityOwner(a) != u || AbilityId(a) != id ||
          AgentClassId(a) != 'AInv' || !UniqueAbility(u, id, match) || match != a) return "not_applied";
      if (AbilityLevel(a) != level && SetAbilityLevel(a, level) != level) return "not_applied";
      return nullptr;
    }

    size_t item(int slot) const {
      if (slot < 1 || slot > capacity) return 0;
      return CallFn<size_t>("UnitItemInSlot", unit, slot - 1);
    }
  };

  struct Carriage {
    size_t unit{};
    int slot{};
  };

  inline Carriage carrier(size_t item) {
    uint64_t tag;
    std::memcpy(&tag, reinterpret_cast<const void*>(item + g_build->inventory.carrier), sizeof tag);
    auto u = resolveIdentity(tag);
    if (!u || AgentIdentity(u) != tag || AgentClassId(u) != '+w3u') return {};
    const auto inv = Inventory::borrow(AgentToHandle(u));
    for (int i = 1; i <= inv.capacity; ++i) {
      const auto h = inv.item(i);
      if (h && BorrowAgent(h) == item) return {inv.unit, i};
    }
    return {};
  }

  // Never compact a removed ability out of the declaration list.
  struct Grants {
    std::array<uint32_t, catalog::maxGrantCount> ids{};
    unsigned count{};

    static size_t slots(size_t item) {
      const auto& l = g_build->inventory;
      auto base = item + l.grants;
      return MemRead<unsigned>(base) == l.capacity ? base + l.first : 0;
    }

    static Grants read(size_t handle) {
      Grants result;
      const auto& l = g_build->inventory;
      auto item = BorrowAgent(handle);
      auto base = item ? slots(item) : 0;
      if (!base || l.capacity > result.ids.size()) return {};
      // Newer clients keep a per-item list, including runtime additions.
      if (l.declaredId) {
        auto n = MemRead<unsigned>(base + l.capacity * l.stride);
        if (n > l.capacity) return {};
        for (unsigned i = 0; i < n; ++i)
          result.ids[i] = MemRead<unsigned>(base + i * l.stride + l.declaredId);
        result.count = n;
        return result;
      }
      auto text = itemAbilities(CallFn<unsigned>("GetItemTypeId", handle));
      std::string_view list(text);
      while (!list.empty() && result.count < l.capacity) {
        auto token = list.substr(0, list.find(','));
        if (token.size() != objects::rawcode::width) break;
        result.ids[result.count++] = objects::rawcode::toEngine(token);
        if (token.size() == list.size()) break;
        list.remove_prefix(token.size() + 1);
      }
      return result;
    }

    static uint64_t link(size_t base, unsigned index) {
      uint64_t tag;
      std::memcpy(&tag, reinterpret_cast<const void*>(base + index * g_build->inventory.stride), sizeof tag);
      return tag;
    }

    static size_t attached(size_t item, unsigned index, uint32_t id) {
      auto owner = carrier(item);
      auto base = slots(item);
      if (!owner.unit || !base) return 0;
      auto tag = link(base, index);
      size_t match = 0;
      VisitAbilities(BorrowAgent(owner.unit), [&](size_t a) {
        if (AgentIdentity(a) == tag && AbilityId(a) == id) match = a;
        return !match;
      });
      return match;
    }
  };

  struct GrantSource {
    size_t item{};
    unsigned index{};
  };

  inline GrantSource sourceOf(size_t ability) {
    auto u = AttachedUnit(ability);
    if (!u) return {};
    const auto inv = Inventory::borrow(AgentToHandle(u));
    const auto tag = AgentIdentity(ability);
    for (int i = 1; i <= inv.capacity; ++i) {
      auto h = inv.item(i);
      auto item = h ? BorrowAgent(h) : 0;
      auto base = item ? Grants::slots(item) : 0;
      if (!base) continue;
      for (unsigned j = 0; j < g_build->inventory.capacity; ++j) {
        if (Grants::link(base, j) != tag) continue;
        auto list = Grants::read(h);
        if (j < list.count && list.ids[j] == AbilityId(ability) && carrier(item).unit == inv.unit)
          return {h, j};
      }
    }
    return {};
  }
}
