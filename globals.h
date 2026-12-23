#pragma once
#include <string_view>

// Module-relative addresses, for both Game.dll and EXE clients.
struct JassLayout {
  size_t nativeName = 0x18; // pointer-sized slots for name, function, uint32 argc and prototype
  size_t pool = 0x2874;
  size_t poolCount = 4;
  bool byteBoolean{};
  size_t scriptInstance{}, scriptVtable{}, reverseKey{};
  bool indexedSymbols{};
};
struct UnitLayout {
  size_t typeNative, resolveCall, resolveUnit;
  size_t attack, attackVtable;
  // The older type native inlines the unit check around a manager lookup.
  size_t game{}, manager{};
};

enum class ReaderAbi { Fastcall, Stack, StackBool };
enum class SourceApi { Fastcall, Cdecl, SharedDb };
enum class AssetsApi { StormDll, StormExe, Casc };
struct SourceBindings {
  SourceApi api;
  size_t slkOpen, slkClose, slkVtable;
  size_t create, release, load, keys, sections, count, value, paths;
  // Engine consumers of each operation, in the same order (no vtable).
  size_t sites[10];
  size_t pathCountSite;
};
enum class WeaponAccess { Component, Blz };
struct ObjectLayout {
  size_t caller, load, unitVtable, callback, readFile, streamVtable, abilityVtable;
  ReaderAbi reader = ReaderAbi::Fastcall;
  AssetsApi assets = AssetsApi::StormDll;
  bool stackReader() const { return reader != ReaderAbi::Fastcall; }
  bool byteResult() const { return reader == ReaderAbi::StackBool; }
};

struct GameBuild {
  DWORD timestamp, imageSize;
  size_t getInstance, lookupNative, lookupCall;
  size_t update, clockCall, clockSetter, reset;
  size_t internCode, codeName, resolveCode;
  size_t internCall, writeCodeCall, readCodeCall;
  size_t vmCode, vmSymbols;
  size_t internString, stringSite; // VM member and its call or tail jump
  bool hasTables;
  UnitLayout units;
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
  WeaponAccess weapon = WeaponAccess::Component;
  unsigned weaponIndex{};
  const SourceBindings* source;
};

// Published together after the startup transaction. Only the host selects
// the image. Consumers use RVAs relative to that exact validated mapping.
inline size_t g_engineBase{};
inline const GameBuild* g_build{};
bool InstallSessionHooks(size_t base, const GameBuild& build);
bool StartAdapter(size_t base);

inline constexpr DWORD sessionTimestamp = sizeof(void*) == 8 ? 0x5cf873d1 : 0x5cf8737a;
inline constexpr DWORD sessionImageSize = sizeof(void*) == 8 ? 0x2647000 : 0x1f95000;
void SessionTrace(const char* message);
