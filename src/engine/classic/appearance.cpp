#include "pch.h"
#include "engine/classic/appearance.h"
#include "engine/classic/jass/agent.h"
#include "engine/classic/memory.h"
#include "engine/classic/jass/call.h"
#include "engine/classic/objects/publication_native.h"
#include <detours/detours.h>
#include <cmath>
#include <numbers>

namespace classic {
  namespace {
    using Ptr = size_t;
    using Layout = GameBuild::AppearanceLayout;
    constexpr auto word = sizeof(Ptr);
    enum Slot {
      SetRotation = 6, SetPosition, SetScale = 9, SetRate, SetRGB = 12, SetAlpha,
      Rotation, Position, Scale = 17, Rate, Alpha, RGB
    };
    using ReadVector = float*(__thiscall*)(Ptr, float*);
    using WriteVector = void(__thiscall*)(Ptr, const float*);
    constexpr float radians = std::numbers::pi_v<float> / 180;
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

  Ptr Appearance::sprite() const { return widget ? MemRead(widget + Layout::sprite) : 0; }

  const char* Appearance::model() const {
    auto path = MemRead(sprite() + g_build->appearance.pathWord * word);
    return path ? MemRead<const char*>(path + Layout::pathText) : nullptr;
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

  namespace {
    using Channel = GameBuild::AnimationLayout::Channel;

    // Unit setters disconnect a native controller. Only take over a static
    // channel or the ordinary CUnit binding we know how to recreate.
    bool canReplace(Ptr widget, Ptr s, const Channel& channel) {
      if (AgentClassId(widget) != '+w3u') return true;
      auto controller = s + channel.offset;
      auto fn = MemRead(controller + Channel::function);
      if (!fn) return true;
      return fn == g_engineBase + channel.callback && MemRead(controller + Channel::context) == widget &&
             MemRead<float>(controller + Channel::time) == 0 && MemRead(widget + g_build->movement.component);
    }

    void resume(Ptr widget, Ptr s, const Channel& channel, unsigned index) {
      if (MemRead(s + channel.offset + Channel::function)) return;
      auto fn = g_engineBase + channel.bind;
      auto callback = g_engineBase + channel.callback;
      if (g_build->animation.fast)
        reinterpret_cast<void(__fastcall*)(Ptr, unsigned, Ptr, Ptr, float)>(fn)(s, index, callback, widget, 0);
      else
        reinterpret_cast<void(__cdecl*)(Ptr, unsigned, Ptr, Ptr, float)>(fn)(s, index, callback, widget, 0);
    }
  }

  bool Appearance::follow() const {
    if (AgentClassId(widget) != '+w3u' || !MemRead(widget + g_build->movement.component)) return false;
    auto s = sprite();
    auto& abi = g_build->animation;
    if (!canReplace(widget, s, abi.position) || !canReplace(widget, s, abi.rotation)) return false;
    resume(widget, s, abi.position, abi.positionId);
    resume(widget, s, abi.rotation, abi.rotationId);
    return true;
  }

  Appearance::Vector Appearance::position() const {
    Vector xyz;
    auto s = sprite();
    method<ReadVector>(s, Position)(s, xyz.data());
    return xyz;
  }

  bool Appearance::position(const Vector& xyz) const {
    auto s = sprite();
    if (!canReplace(widget, s, g_build->animation.position)) return false;
    method<WriteVector>(s, SetPosition)(s, xyz.data());
    return true;
  }

  // The three consecutive triples are the model's local basis in world
  // coordinates. At vertical pitch choose the equivalent pose with roll 0.
  Appearance::Vector Appearance::rotation() const {
    float m[9];
    auto s = sprite();
    method<ReadVector>(s, Rotation)(s, m);
    auto horizontal = std::hypot(m[0], m[1]);
    bool vertical = horizontal < 1e-6f;
    auto yaw = vertical ? std::atan2(-m[3], m[4]) : std::atan2(m[1], m[0]);
    auto roll = vertical ? 0.f : std::atan2(m[5], m[8]);
    return {yaw / radians, std::atan2(m[2], horizontal) / radians, roll / radians};
  }

  bool Appearance::rotation(const Vector& angles) const {
    auto [yaw, pitch, roll] = angles;
    auto y = yaw * radians, p = pitch * radians, r = roll * radians;
    auto cy = std::cos(y), sy = std::sin(y);
    auto cp = std::cos(p), sp = std::sin(p);
    auto cr = std::cos(r), sr = std::sin(r);
    // Z(yaw) Y(-pitch) X(roll), positive pitch points up.
    float m[] = {cy*cp, sy*cp, sp,
                 -sy*cr - cy*sp*sr, cy*cr - sy*sp*sr, cp*sr,
                 sy*sr - cy*sp*cr, -cy*sr - sy*sp*cr, cp*cr};
    auto s = sprite();
    if (!canReplace(widget, s, g_build->animation.rotation)) return false;
    method<WriteVector>(s, SetRotation)(s, m);
    return true;
  }

  float Appearance::effectiveRate() const {
    auto s = sprite();
    return method<float(__thiscall*)(Ptr)>(s, Rate)(s);
  }

  float Appearance::rate() const {
    return AgentClassId(widget) == '+w3u' ?
        MemRead<float>(widget + g_build->animation.unitRate) : effectiveRate();
  }

  void Appearance::rate(size_t handle, float value) const {
    if (AgentClassId(widget) == '+w3u')
      return CallFn<void>("SetUnitTimeScale", handle, value);
    auto s = sprite();
    method<void(__thiscall*)(Ptr, float)>(s, SetRate)(s, value);
  }

  unsigned Appearance::count() const {
    auto model = MemRead(sprite() + Layout::model);
    if (!model) return 0;
    auto& abi = g_build->animation;
    auto f = g_engineBase + abi.count;
    return abi.fast ? reinterpret_cast<unsigned(__thiscall*)(Ptr)>(f)(model)
                    : reinterpret_cast<unsigned(__cdecl*)(Ptr)>(f)(model);
  }

  Appearance::Sequence Appearance::describe(unsigned index) const {
    auto model = MemRead(sprite() + Layout::model);
    if (!model) return {};
    struct Info {
      unsigned id;
      const char* name;
      unsigned milliseconds;
      unsigned extra[7];
    } info{};
    auto& abi = g_build->animation;
    auto f = g_engineBase + abi.describe;
    if (abi.fast) reinterpret_cast<int(__fastcall*)(Ptr, unsigned, Info*)>(f)(model, index, &info);
    else reinterpret_cast<int(__cdecl*)(Ptr, unsigned, Info*)>(f)(model, index, &info);
    // Classic sequence names occupy the last 80 bytes of an MDX SEQS row.
    if (!info.name || strnlen(info.name, 80) == 80) return {};
    return {info.name, info.milliseconds};
  }

  void Appearance::play(unsigned index, bool queue) const {
    auto& abi = g_build->animation;
    auto f = g_engineBase + abi.play;
    int flags = queue ? 2 : 0;
    if (abi.fast) reinterpret_cast<float(__fastcall*)(Ptr, unsigned, int)>(f)(sprite(), index, flags);
    else reinterpret_cast<float(__cdecl*)(Ptr, unsigned, int)>(f)(sprite(), index, flags);
  }

  unsigned Appearance::base() const {
    if (AgentClassId(widget) == 'item') return itemBase(widget, lookup(widget));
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
    if (AgentClassId(widget) == 'item') {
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
