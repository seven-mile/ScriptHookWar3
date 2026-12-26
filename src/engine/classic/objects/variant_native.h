#pragma once
#include "objects/source.h"

struct GameBuild;
namespace classic {
  bool attachVariants(size_t base, const GameBuild& build);
  bool nativeOverride(size_t ability);
  size_t cachedDefinition(size_t ability);
  void bindDefinition(size_t ability, size_t record);
  size_t resolveIdentity(uint64_t tag);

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

  bool buildVariant(VariantRecord&, int key, const objects::Source&, const objects::Database&,
                    const std::string& map);
}
