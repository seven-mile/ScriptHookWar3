#pragma once
#include "engine/classic/build.h"
#include "objects/snapshot.h"

namespace classic {
  bool attachAppearance(size_t base, const GameBuild& build);
  const objects::ItemTints& itemTints();
  bool saveTint(uint64_t tag, objects::ItemTint tint);
  uint32_t itemType(size_t item);
  void refreshAppearance(size_t widget);

  struct Attachment {
    std::array<uint32_t, GameBuild::AttachmentLayout::capacity> tags{};
    unsigned count{};
    bool parse(std::string_view point);
    bool available(size_t host) const;
    size_t create(size_t host, const char* path) const;
  };
  std::string_view attachmentKind(size_t agent);
  size_t effectTarget(size_t effect);
  bool reattach(size_t effect);

  // A synchronous borrow. Never cache a Sprite in a Lua view.
  struct Appearance {
    size_t widget;
    static constexpr unsigned rgb = 0xffffff, alpha = 0xff000000;
    size_t sprite() const;
    const char* model() const;
    void model(const char* path) const;
    float scale() const;
    void scale(float value) const;
    using Vector = std::array<float, 3>;
    Vector position() const;
    bool follow() const;
    bool position(const Vector&) const;
    Vector rotation() const;
    bool rotation(const Vector&) const;
    float rate() const;
    void rate(size_t handle, float value) const;
    float effectiveRate() const;

    struct Sequence {
      const char* name;
      unsigned milliseconds;
    };
    unsigned count() const;
    Sequence describe(unsigned index) const;
    void play(unsigned index, bool queue) const;

    unsigned base() const;
    unsigned effective() const;
    bool set(unsigned value, unsigned mask) const;
  };
}
