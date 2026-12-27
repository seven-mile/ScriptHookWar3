#pragma once
#include "objects/overlay.h"
#include "packages/plan.h"
#include <functional>
#include <memory>

struct GameBuild;
namespace classic {
  void objectSessionEnd();
  size_t openSheet(const char* path);
  bool buildFile(const objects::Source&, const objects::Database&, objects::Kind,
                 const std::string& baseline, std::string& bytes, void* file);
  bool activateSource(const objects::Source&, const objects::Database&, const objects::ByKind<std::string>& map);
  void restoreSource();
  enum class Publication { Rejected, Applied, Fault };
  using Receipt = std::shared_ptr<std::optional<Publication>>;
  // Session edits in one frame share a logical draft and a publication result.
  // A failing writer must leave the draft unchanged.
  bool accessObjects(bool write, const std::function<bool(const objects::Source&, objects::Database&)>& fn,
                     Receipt& receipt);
  std::string itemAbilities(size_t item);
  const char* privateGrantList(size_t item);
  void trackItem(size_t item);
  uint64_t grantToken(uint64_t tag, unsigned index);
  std::optional<unsigned> grantIndex(uint64_t tag, uint64_t token);
  void removedGrant(uint64_t tag, unsigned index, unsigned tail);
  bool attachGrants(size_t base, const GameBuild& build);
  enum class AbilityKind { Unsupported, Ordinary, Inventory, Item };
  AbilityKind abilityKind(uint32_t id);
  bool publishedUpgrade(const std::string& id);
  bool publishedUnit(const std::string& id);
  void flushObjects();
  void releaseVariants();
  bool restoreVariants();
  struct DefinitionTarget {
    size_t agent;
    uint32_t id;
    std::optional<unsigned> grant{};
  };
  bool definitionAvailable(DefinitionTarget);
  size_t constructGrant(size_t item, uint32_t id, const std::function<size_t(size_t)>& factory,
                        std::optional<unsigned> index);
  bool appendGrantLink(size_t item, unsigned index, uint32_t id);
  void eraseGrantLink(size_t item, unsigned index, unsigned tail);
  bool detachGrant(size_t item, unsigned index, uint32_t id);
  bool equipGrant(size_t item, unsigned index, uint32_t id, bool explicitGrant);
  size_t createGrant(size_t unit, uint32_t id, size_t item, unsigned slot, unsigned index);
  std::optional<unsigned> addGrant(size_t item, uint32_t id, objects::Fields fields);
  bool changeGrant(size_t item, unsigned index, bool regrant);
  bool readGrantBase(uint32_t id, const std::function<void(const objects::Source&, objects::Database&)>& read);
  // Read against the published source. Private writes never join a public draft.
  bool readDefinition(DefinitionTarget, const std::function<void(const objects::Source&,
                      objects::Database&, const objects::Fields&)>& read);
  bool writeDefinition(DefinitionTarget, objects::Fields fields);
  bool restoreObjects(std::string_view bytes);
  // Game thread, outside Lua callbacks. Reevaluate against this World's baseline.
  Publication publish(const packages::Plan& plan, const objects::Database& runtime = {});
  Publication publishRecords(const objects::Source&, const objects::Candidate&,
                             const objects::ByKind<std::string>& map);
}
