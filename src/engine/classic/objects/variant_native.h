#pragma once
#include "objects/source.h"
#include <functional>

struct GameBuild;
namespace classic {
  bool attachVariants(size_t base, const GameBuild& build);
  bool attachAbilityFactory(size_t base, const GameBuild& build);
  bool ensurePublicAbility(uint32_t id);
  bool nativeOverride(size_t ability);
  size_t cachedDefinition(size_t ability);
  void bindDefinition(size_t ability, size_t record);

  // A native pool node linked into a private, self-referencing bucket.
  // Stable storage is required even while the node has no borrowers.
  struct VariantRecord {
    size_t bucket[3]{sizeof(size_t)}, row{}, shared{};
    int id{};
    VariantRecord() = default;
    VariantRecord(const VariantRecord&) = delete;
    bool release();
    bool rebuild(int key);
  };

  size_t withPublicSource(const std::function<size_t()>& run);
  size_t withVariantSource(const std::function<size_t()>& run);
  bool prepareVariant(const objects::Source&, const objects::Database&,
                    const std::string& map);
}
