#pragma once
#include "engine/classic/build.h"
#include "objects/snapshot.h"

namespace classic {
  bool attachAppearance(size_t base, const GameBuild& build);
  const objects::ItemTints& itemTints();
  bool saveTint(uint64_t tag, objects::ItemTint tint);
  uint32_t itemType(size_t item);
  void refreshAppearance(size_t widget);

  // A synchronous borrow. Never cache a Sprite in a Lua view.
  struct Appearance {
    size_t widget;
    static constexpr unsigned rgb = 0xffffff, alpha = 0xff000000;
    size_t sprite() const;
    const char* model() const;
    void model(const char* path) const;
    float scale() const;
    void scale(float value) const;
    unsigned base() const;
    unsigned effective() const;
    bool set(unsigned value, unsigned mask) const;
  };
}
