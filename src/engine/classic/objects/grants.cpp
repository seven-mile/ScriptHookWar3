#include "pch.h"
#include "engine/classic/inventory.h"
#include "engine/classic/detour.h"
#include "engine/classic/objects/objects.h"
#include <detours/detours.h>

namespace classic {
  namespace {
    using Remove = bool(__thiscall*)(size_t, uint32_t);
    Remove removeAbility;

    // CItem removes the first matching declaration and copies the full
    // tail record into its place. Capture the index before links disappear.
#ifdef _M_X64
    bool remove(size_t item, uint32_t id) {
#else
    bool __fastcall remove(size_t item, size_t, uint32_t id) {
#endif
      auto tag = AgentIdentity(item);
      auto before = Grants::declarations(item);
      auto ok = removeAbility(item, id);
      // The native result also depends on its text lookup. Follow the
      // actual link array even when that secondary lookup failed.
      if (!before.count || resolveIdentity(tag) != item) return ok;
      auto after = Grants::declarations(item);
      if (after.count + 1 != before.count) return ok;
      for (unsigned i = 0; i < before.count; ++i) {
        if (before.ids[i] != id) continue;
        for (unsigned j = 0; j < after.count; ++j)
          if (after.ids[j] != before.ids[j == i ? after.count : j]) return ok;
        removedGrant(tag, i, after.count);
        break;
      }
      return ok;
    }
  }

#ifndef _M_X64
  namespace {
    using Create = size_t(__thiscall*)(size_t, size_t, size_t);
    using Load = size_t(__thiscall*)(size_t, size_t);
    using Text = const char*(__thiscall*)(size_t);
    Create create;
    Load load;
    Text text;
    void *wear, *resume;

    size_t __fastcall created(size_t item, size_t, size_t arg, size_t data) {
      auto result = create(item, arg, data);
      trackItem(item);
      return result;
    }

    size_t __fastcall loaded(size_t item, size_t, size_t stream) {
      auto result = load(item, stream);
      trackItem(item);
      return result;
    }

    const char* __fastcall declarations(size_t string, size_t item) {
      if (auto list = privateGrantList(item)) return list;
      return text(string);
    }

    // Replace just the text call in the wear loop. ECX is the public
    // string and EDI is CItem on all four legacy builds. The caller
    // continues to parse, allocate, link and apply each ability.
    __declspec(naked) void wearText() {
      __asm {
        mov edx, edi
        call declarations
        jmp dword ptr [resume]
      }
    }
  }
#endif

  namespace {
    void* record(size_t item, unsigned index) {
      return reinterpret_cast<void*>(Grants::slots(item) + index * g_build->inventory.stride);
    }

    void clearRecord(size_t item, unsigned index) {
      auto p = record(item, index);
      std::memset(p, 0, g_build->inventory.stride);
      std::memset(p, 0xff, sizeof(uint64_t));
    }

    void setCount(size_t item, unsigned count) {
      const auto& layout = g_build->inventory;
      if (layout.declaredId)
        MemWrite<unsigned>(Grants::slots(item) + layout.capacity * layout.stride, count);
    }
  }

  // 1.31 wears and serializes the counted records. Its separate Blz
  // text index cannot distinguish duplicate declarations.
  bool appendGrantLink(size_t item, unsigned index, uint32_t id) {
    auto tag = Grants::link(Grants::slots(item), index);
    if (tag != UINT64_MAX && resolveIdentity(tag)) return false;
    clearRecord(item, index);
    if (auto offset = g_build->inventory.declaredId)
      MemWrite<unsigned>(size_t(record(item, index)) + offset, id);
    setCount(item, index + 1);
    return true;
  }

  void eraseGrantLink(size_t item, unsigned index, unsigned tail) {
    if (index != tail) std::memcpy(record(item, index), record(item, tail), g_build->inventory.stride);
    clearRecord(item, tail);
    setCount(item, tail);
  }

  bool detachGrant(size_t item, unsigned index, uint32_t id) {
    auto tag = Grants::link(Grants::slots(item), index);
    if (tag != UINT64_MAX && resolveIdentity(tag)) {
      auto a = Grants::attached(item, index, id);
      if (!a) return false;
      using Detach = void(__thiscall*)(size_t, size_t);
      auto owner = carrier(item);
      Detach(g_engineBase + g_build->grantOps.detach)(BorrowAgent(owner.unit), a);
      if (Grants::attached(item, index, id)) return false;
    }
    std::memset(record(item, index), 0xff, sizeof tag);
    return true;
  }

  bool equipGrant(size_t item, unsigned index, uint32_t id, bool explicitGrant) {
    auto owner = carrier(item);
    if (!owner.unit) return false;
    auto unit = BorrowAgent(owner.unit);
    auto inv = InventorySlot(unit);
    if (!inv) return false;
    if (!explicitGrant) {
      using CanUse = float*(__thiscall*)(size_t, float*, int);
      float value{};
      auto read = CanUse(g_engineBase + g_build->grantOps.canUse);
      if (!*read(inv, &value, AbilityLevel(inv) - 1)) return false;
    }
    auto a = createGrant(unit, id, item, owner.slot - 1, index);
    return a && Grants::attached(item, index, id) == a;
  }

  bool attachGrants(size_t base, const GameBuild& build) {
    const auto& abi = build.inventory;
    if (abi.declaredId) {
      if (!abi.removeGrant) return false;
      removeAbility = Remove(base + abi.removeGrant);
      return classic::AttachDetour(reinterpret_cast<void**>(&removeAbility), PVOID(remove)) == NO_ERROR;
    }
#ifdef _M_X64
    return false;
#else
    if (!abi.createItem || !abi.loadItem || !abi.wearText) return false;
    auto call = base + abi.wearText;
    if (MemRead<BYTE>(call) != 0xe8 || MemRead<uint16_t>(call - 2) != 0xc88b ||
        MemRead<BYTE>(call + 5) != 0x33) return false;
    create = Create(base + abi.createItem);
    load = Load(base + abi.loadItem);
    wear = reinterpret_cast<void*>(call);
    resume = reinterpret_cast<void*>(call + 5);
    text = Text(call + 5 + MemRead<int>(call + 1));
    return classic::AttachDetour(reinterpret_cast<void**>(&create), PVOID(created)) == NO_ERROR &&
           classic::AttachDetour(reinterpret_cast<void**>(&load), PVOID(loaded)) == NO_ERROR &&
           classic::AttachDetour(&wear, PVOID(wearText)) == NO_ERROR;
#endif
  }
}
