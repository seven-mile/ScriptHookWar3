#pragma once
#include "client_image.h"
#include "objects/database.h"
#include <string_view>
#include <variant>
#include <optional>

// Byte offsets for the two symbol table ABIs. Table count and reverse value
// are uint32_t; table links, node arrays and names are pointer-width.
struct ReverseSymbols {
  size_t table{}, count{}, nodes{}, key{}, value{};
};
struct IndexedSymbols {
  size_t table{}, count{}, nodes{}, key{};
};

// Module-relative addresses, for both Game.dll and EXE clients.
struct JassLayout {
  size_t nativeName = 0x18; // pointer-sized slots for name, function, uint32 argc and prototype
  size_t pool = 0x2874;
  size_t poolCount = 4;
  size_t arrayCount = sizeof(size_t);
  bool byteBoolean{};
  size_t scriptInstance{}, scriptVtable{}, reverseKey{};
  size_t stackDepth = 5 * sizeof(size_t);
  std::variant<ReverseSymbols, IndexedSymbols> symbols{};
};
struct InventoryLayout {
  static constexpr unsigned maxGrantCount = 50; // Inline storage bound, checked against every build.
  unsigned component, carrier, grants, capacity, first, stride;
  unsigned declaredId; // Within each slot, zero for clients without per-item declarations.
  size_t createItem{}, loadItem{}, wearText{}, removeGrant{};
};

struct HeroLayout {
  unsigned component, strengthGrowth, agilityGrowth, intelligenceGrowth;
};

struct VitalLayout {
  unsigned life, mana;
  size_t addLife, addMana, addModifier, resolveProperty;
  bool fast;
  static constexpr size_t identity = 2 * sizeof(size_t);
  static constexpr size_t rate = sizeof(size_t) == 8 ? 0xd4 : 0x7c;
  static constexpr size_t references = sizeof(size_t);
};

struct MovementLayout {
  size_t component, vtable, baseSpeed, multiplier, flatBonus, addSpeed;
};
struct WeaponLayout {
  size_t dice, sides, base, bonus, cooldown, range, speed;
};
struct CombatLayout {
  size_t attack, attackVtable, armor, armorType;
  WeaponLayout weapon;
  size_t addDice, addBase, addBonus, addSpeed, factorCall, speedFactor, addArmor;
  static constexpr size_t flags = sizeof(size_t) == 8 ? 0x38 : 0x20;
};
enum class ReaderAbi { Fastcall, Stack, StackBool };
enum class SourceApi { Fastcall, Cdecl, SharedDb };
enum class EngineImage { Main, GameDll };
enum class Startup { Attach, MessageLoop, WorldFrame };
struct StormDll {};
struct StormArchive {
  size_t open, close, clearLayers;
  size_t openCall, closeCall, clearCalls[2], stackCleanup;
  size_t streamOperand;
};
struct CascFiles {
  size_t exists, read, alloc;
  size_t existsCall, readCall, allocCall, streamOperand;
};
enum class SheetAbi { Fastcall, Cdecl, CdeclPathOnly };
struct SourceBindings {
  SourceApi api;
  SheetAbi sheets;
  size_t slkOpen, slkClose, slkVtable;
  size_t create, release, load, keys, sections, count, value, paths;
  // Engine consumers of each operation, in the same order (no vtable).
  size_t sites[10];
  size_t pathCountSite;
  uint32_t profileCount;
  // Shared TXT ownership. Win32 calls the copy constructor, Win64 inlines retain.
  size_t copyDb{}, retainSite{};
};
// Family columns follow objects::families. Table and owner offsets are bytes.
// The item File and Reader are independent, but its Owner borrows UnitMetaData.
constexpr objects::Kind metadataKind(objects::Kind kind) {
  return kind == objects::Kind::Item ? objects::Kind::Unit : kind;
}
struct SourceViewLayout {
  size_t table;
  objects::ByKind<size_t> owner, readers, metadata, readerCtor, metadataCtor;
  size_t fileCtor, bind;
  int manager = 13;
  static constexpr size_t storage = sizeof(size_t) == 8 ? 0x308 : 0x248;
  struct Owner {
    size_t prefix[2], file, metadata;
  };
};
enum class ItemCall { Fastcall, EaxEsi, Cdecl };
struct ItemLayout {
  size_t init, row, drop, build, count;
  ItemCall call;
  size_t bindSlot;
  static constexpr size_t storage = 0x238; // largest ItemData database, Win64
  static constexpr size_t rowWords = 3;
};
// Upgrades have a Source like every other family. Their gameplay
// records materialize per player, outside the global Definition pools.
constexpr bool hasGlobalDefinition(objects::Kind kind) {
  return kind != objects::Kind::Upgrade;
}
enum class RuleAbi { FastcallInt, CdeclInt, CdeclBool };
struct DefinitionLayout {
  objects::ByKind<size_t> tables;
  size_t hash, init, bind, build, ability;
  size_t listsWord, destructorSlot;
  ItemLayout item;
  size_t acceptsVersion;
  RuleAbi ruleAbi;
  static constexpr size_t storage = 0xc28;
  static constexpr size_t maskWord = 9, bucketWords = 3, headWord = 2;
};
struct ProfilePools {
  size_t tables[2];
};
struct InlineProfiles {
  size_t maps[2], ctor[2], destroyAbility;
  size_t unitDestructorSlot = 1, initializeSlot = 0;
  static constexpr size_t headsWord = 1, keyWord = 1, payloadWord = 2;
};
enum class PublicationCall { Fastcall, Cdecl };
enum class PathAbi { Fastcall4, Cdecl4, Cdecl5 };
struct PublicationLayout {
  PublicationCall globals; // Display, keyed getters and unit builder.
  PathAbi pathAbi;
  std::variant<ProfilePools, InlineProfiles> profiles;
  size_t ui[2];
  size_t display, count, row, drop, key, countReturn, rowReturn;
  size_t path, pathReturn;
  size_t abilityProfileWord = 10;
  static constexpr size_t definitionLinkWord = 1, profileLinkWord = 2;
};
struct ObjectLayout {
  size_t caller, load, callback, readFile, streamVtable;
  objects::ByKind<size_t> files;
  ReaderAbi reader = ReaderAbi::Fastcall;
  std::variant<StormDll, StormArchive, CascFiles> assets{};
  bool stackReader() const { return reader != ReaderAbi::Fastcall; }
  bool byteResult() const { return reader == ReaderAbi::StackBool; }
};

enum class ResolverApi { Manager, Fastcall, Stack };
enum class ActivationAbi { Standard, ExtraFlag };
struct SpellLayout {
  // The remaining-time getter is shared by the CAbilitySpell family.
  size_t remaining, remainingSlot, startSlot;
  size_t durationSlot() const { return remainingSlot + 4; }
  size_t endSlot() const { return startSlot + 1; }
  size_t manaSlot() const { return startSlot + 12; }
};
struct QueueLayout {
  size_t ids, remaining, cancel;
};
struct AbilityLayout {
  size_t head, resolveLink, resolveOwner;
  size_t disable, enable, notifyOwner;
  static constexpr size_t notifyOwnerCall = sizeof(size_t) == 8 ? 9 : 3;
  ActivationAbi activation = ActivationAbi::Standard;
  static constexpr size_t next = sizeof(size_t) == 8 ? 0x40 : 0x24;
  static constexpr size_t owner = sizeof(size_t) == 8 ? 0x50 : 0x30;
  static constexpr size_t id = owner + sizeof(size_t);
  static constexpr size_t permanenceCount = id + 4;
  static constexpr size_t disableCount = permanenceCount + 4;
  static constexpr size_t hideCount = disableCount + 4;
  static constexpr size_t level = sizeof(size_t) == 8 ? 0x74 : 0x50;
};
struct HandleLayout {
  size_t handleCall, toHandle;
  size_t managerCall{};
};
struct AgentLayout {
  ResolverApi api;
  size_t resolve, tag;
  // Native -> optional helper -> resolver. The inline variant instead
  // shares a checked agent cast with the standalone resolver.
  size_t helperCall, helper, call;
  size_t castCall{};
  size_t manager{}, game{};
  unsigned classIdSlot = 7; // Agent vtable index returning the runtime class FourCC.
  enum class Check { NativeCalls, PlayerRoundTrip } check = Check::NativeCalls;
};

enum class ScriptReaderAbi { NextSource, NextBuffer };
struct GameBuild {
  EngineImage image;
  client::ImageId identity;
  size_t getInstance, lookupNative, lookupCall;
  size_t update;
  struct ClockCall { size_t site, setter; };
  struct FrameSlot { size_t rva; };
  std::variant<ClockCall, FrameSlot> frameAnchor;
  size_t reset;
  struct Graphics {
    enum class Callback { EndScene, Submit };
    enum class Backend { D3D8, D3D9 };
    size_t entry, device;
    Callback callback;
    Backend backend;
    std::string_view prefix; // Exact entry instruction bytes for this build, checked before attaching.
  } graphics;
  size_t internCode, codeName, resolveCode;
  size_t internCall, writeCodeCall, readCodeCall;
  size_t vmCode, vmSymbols;
  size_t internString, stringSite; // VM member and its call or tail jump
  struct {
    size_t entry;
    ScriptReaderAbi abi;
    size_t globals, path, cursor;
    uint32_t prefix;
  } scriptReader;
  bool hasTables;
  CombatLayout combat;
  MovementLayout movement;
  VitalLayout vitals;
  InventoryLayout inventory;
  struct {
    size_t detach, begin, end, canUse;
  } grantOps;
  HeroLayout hero;
  QueueLayout queue;
  AbilityLayout ability;
  SpellLayout spell;
  struct VariantLayout {
    size_t build, insert;
    bool stackId, taggedEnd, nativeCopy;
    static constexpr size_t cached = sizeof(size_t) == 8 ? 0x78 : 0x54;
  } variant;
  struct AbilityFactoryLayout {
    size_t create, definitionReturn;
  } abilityFactory;
  struct AppearanceLayout {
    size_t itemRefresh, position, environment;
    unsigned unitTint, itemType, itemTint, pathWord, modelSlot;
    bool fastSample;
    static constexpr unsigned sprite = sizeof(size_t) == 8 ? 0x48 : 0x28;
    static constexpr size_t model = 8 * sizeof(size_t), pathText = 7 * sizeof(size_t);
  } appearance;
  struct AnimationLayout {
    size_t count, describe, play;
    unsigned unitRate;
    struct Channel {
      unsigned offset;
      size_t callback, bind;
      // Relative to the controller, shared across builds. Only its base moves.
      static constexpr size_t function = 4 * sizeof(size_t), context = 5 * sizeof(size_t),
                              time = 6 * sizeof(size_t);
    } position, rotation;
    static constexpr unsigned positionId = 1, rotationId = 4;
    bool fast;
  } animation;
  struct AttachmentLayout {
    size_t resolve, create, rebind;
    bool fast;
    // Child Sprite fields, distinct from the saved CEffectImage labels below.
    static constexpr size_t parentSprite = 9 * sizeof(size_t), pointIndex = 10 * sizeof(size_t) + 6;
    static constexpr unsigned capacity = 10, tags = sizeof(size_t) == 8 ? 0x88 : 0x50;
    static constexpr unsigned target = tags + capacity * sizeof(uint32_t);
  } attachment;
  size_t changeType;
  size_t selection;
  size_t playerTechCount;
  HandleLayout handles;
  AgentLayout agents;
  struct Assembly {
    size_t entry, layer, firstCall, secondCall;
    // The native File factory dispatches on the low 32 bits of Owner word 1.
    // Values are shared by all Classic builds, independent of Kind ordinals.
    static constexpr ::objects::ByKind<unsigned> category{
        /* Unit */ 0, /* Ability */ 4, /* Item */ 1, /* Upgrade */ 6};
  } assembly;
  ObjectLayout objects;
  std::string_view framePrefix;
  size_t frameHandler;
  std::string_view lookupPrefix;
  std::string_view internPrefix;
  std::string_view namePrefix;
  std::string_view resolvePrefix;
  // Some compilers inline reverse lookup into the code-table writer.
  size_t reverseInsert{}, assignName{};
  size_t vmCount = 0x8c;
  bool stackGlobals{};
  JassLayout jass{};
  const SourceBindings* source;
  std::optional<SourceViewLayout> view;
  std::optional<DefinitionLayout> definitions;
  std::optional<PublicationLayout> publication;
  // The catalog checks that the component routes are present as a set.
  constexpr bool hasInstances() const { return ability.resolveLink != 0; }
  Startup startup = Startup::Attach;
  bool (*verifyExtra)(size_t, const GameBuild&) = nullptr;
};

// Published together after the startup transaction. Consumers use RVAs
// relative to the exact mapping selected by the adapter.
inline size_t g_engineBase{};
inline const GameBuild* g_build{};
bool InstallSessionHooks(size_t base, const GameBuild& build);
void StartSessionUI();
