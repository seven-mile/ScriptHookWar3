#include "pch.h"
#include "engine/classic/appearance.h"
#include "engine/classic/jass/agent.h"
#include "engine/classic/memory.h"
#include "engine/classic/objects/publication_native.h"
#include <detours/detours.h>

namespace classic {
  namespace {
    using Ptr = size_t;
    constexpr auto word = sizeof(Ptr);
    enum Slot { SetScale = 9, SetRGB = 12, SetAlpha, Scale = 17, Alpha = 19, RGB };
    template<class F> F method(Ptr object, unsigned slot) {
      return reinterpret_cast<F>(MemRead(MemRead(object) + slot * word));
    }
    using Refresh = void(__thiscall*)(Ptr);
    Refresh original;

    const objects::ItemTint* lookup(Ptr item) {
      const auto& tints = itemTints();
      if (tints.empty()) return nullptr;
      auto it = tints.find(AgentIdentity(item));
      return it != tints.end() && it->second.type == itemType(item) ? &it->second : nullptr;
    }

    unsigned itemBase(Ptr item, const objects::ItemTint* tint) {
      if (tint && tint->mask == UINT32_MAX) return tint->argb;
      auto row = publication::find(objects::Kind::Item, itemType(item));
      auto value = row ? MemRead<unsigned>(row + g_build->appearance.itemTint) : UINT32_MAX;
      return tint ? (value & ~tint->mask) | tint->argb : value;
    }

    // CItem slot 65 samples the actual widget position, even if the Sprite
    // has a visual offset. The map sample includes local visibility.
    unsigned environment(Ptr item) {
      auto& abi = g_build->appearance;
      auto pos = method<Ptr(__thiscall*)(Ptr)>(item, abi.modelSlot + 12)(item);
      float xyz[3];
      reinterpret_cast<float*(__thiscall*)(Ptr, float*)>(g_engineBase + abi.position)(pos, xyz);
      unsigned sample;
      auto fn = g_engineBase + abi.environment;
      if (abi.fastSample)
        reinterpret_cast<unsigned*(__fastcall*)(unsigned*, float*)>(fn)(&sample, xyz);
      else
        reinterpret_cast<unsigned*(__cdecl*)(unsigned*, float*)>(fn)(&sample, xyz);
      return sample;
    }

    // The type lookup is inlined on newer builds. Substitute only the
    // overridden item's input, never a shared type row or a peer's Sprite.
    void __fastcall refreshItem(Ptr item) {
      auto tint = lookup(item);
      if (!tint) return original(item);
      Appearance a{item};
      auto s = a.sprite();
      if (!s) return;
      unsigned base = itemBase(item, tint), sample = environment(item), value = 0;
      for (unsigned shift = 0; shift < 32; shift += 8)
        value |= (((base >> shift) & 255) * ((sample >> shift) & 255) / 255) << shift;
      if (a.effective() == value) return;
      method<void(__thiscall*)(Ptr, unsigned*)>(s, SetRGB)(s, &value);
      method<void(__thiscall*)(Ptr, unsigned)>(s, SetAlpha)(s, value >> 24);
    }
  }

  bool attachAppearance(Ptr base, const GameBuild& build) {
    original = reinterpret_cast<Refresh>(base + build.appearance.itemRefresh);
    return DetourAttach(reinterpret_cast<PVOID*>(&original), reinterpret_cast<PVOID>(refreshItem)) == NO_ERROR;
  }

  uint32_t itemType(Ptr item) { return MemRead<uint32_t>(item + g_build->appearance.itemType); }

  void refreshAppearance(Ptr widget) {
    if (Appearance{widget}.sprite())
      method<Refresh>(widget, g_build->appearance.modelSlot + 11)(widget);
  }

  Ptr Appearance::sprite() const { return widget ? MemRead(widget + GameBuild::AppearanceLayout::sprite) : 0; }

  const char* Appearance::model() const {
    auto path = MemRead(sprite() + g_build->appearance.pathWord * word);
    return path ? MemRead<const char*>(path + 7 * word) : nullptr;
  }

  void Appearance::model(const char* path) const {
    method<void(__thiscall*)(Ptr, const char*, int)>(widget, g_build->appearance.modelSlot)(widget, path, 1);
    refreshAppearance(widget);
  }

  float Appearance::scale() const {
    auto s = sprite();
    return method<float(__thiscall*)(Ptr)>(s, Scale)(s);
  }

  void Appearance::scale(float value) const {
    auto s = sprite();
    method<void(__thiscall*)(Ptr, float)>(s, SetScale)(s, value);
  }

  unsigned Appearance::base() const {
    if (AgentClassId(widget) == 0x6974656d) return itemBase(widget, lookup(widget));
    return MemRead<unsigned>(widget + g_build->appearance.unitTint);
  }

  unsigned Appearance::effective() const {
    auto s = sprite();
    unsigned value = 0;
    method<unsigned*(__thiscall*)(Ptr, unsigned*)>(s, RGB)(s, &value);
    unsigned opacity = method<unsigned char(__thiscall*)(Ptr)>(s, Alpha)(s);
    return (value & rgb) | (opacity << 24);
  }

  bool Appearance::set(unsigned value, unsigned mask) const {
    if (AgentClassId(widget) == 0x6974656d) {
      objects::ItemTint next{itemType(widget), 0, mask};
      if (auto old = lookup(widget)) next.mask |= old->mask;
      next.argb = ((base() & ~mask) | value) & next.mask;
      if (!saveTint(AgentIdentity(widget), next)) return false;
    } else {
      MemWrite<unsigned>(widget + g_build->appearance.unitTint, (base() & ~mask) | value);
    }
    refreshAppearance(widget);
    return true;
  }
}
