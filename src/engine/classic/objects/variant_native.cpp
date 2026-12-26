#include "pch.h"
#include "engine/classic/objects/variant_native.h"
#include "engine/classic/objects/publication_native.h"
#include "engine/classic/ability.h"
#include <detours/detours.h>

namespace classic {
  namespace {
    using Ptr = size_t;
    using Insert = Ptr(__thiscall*)(Ptr, Ptr, Ptr, Ptr);
    Insert insert;
    thread_local VariantRecord* building;
    constexpr auto kind = objects::Kind::Ability;
    constexpr auto word = sizeof(Ptr);

    Ptr table() { return g_engineBase + g_build->definitions->tables[kind]; }

    // Only the initial allocation of this builder belongs to us. Nested
    // lookups after allocation must keep using the public table.
#ifdef _M_X64
    Ptr allocate(Ptr db, Ptr hash, Ptr a, Ptr b) {
#else
    Ptr __fastcall allocate(Ptr db, Ptr, Ptr hash, Ptr a, Ptr b) {
#endif
      if (!building || db != table()) return insert(db, hash, a, b);
      auto& record = *building;
      building = nullptr;
      auto create = reinterpret_cast<Insert>(MemRead(MemRead(db) + word));
      return record.row = create(db, Ptr(record.bucket), a, b);
    }

    Ptr sentinel(Ptr head) { return g_build->variant.taggedEnd ? head | 1 : ~head; }
  }

  bool attachVariants(size_t base, const GameBuild& build) {
    if (!build.definitions || !build.variant.insert) return true;
    insert = reinterpret_cast<Insert>(base + build.variant.insert);
    return DetourAttach(reinterpret_cast<PVOID*>(&insert), reinterpret_cast<PVOID>(allocate)) == NO_ERROR;
  }

  Ptr resolveIdentity(uint64_t tag) {
    if (tag == UINT64_MAX) return 0;
    using Resolve = Ptr(__thiscall*)(Ptr);
    auto a = reinterpret_cast<Resolve>(g_engineBase + g_build->ability.resolveLink)(Ptr(&tag));
    return a && AgentIdentity(a) == tag ? a : 0;
  }

  constexpr auto cache = GameBuild::VariantLayout::cached;
  bool nativeOverride(Ptr a) {
    return g_build->variant.nativeCopy && MemRead(a + cache + word);
  }
  Ptr cachedDefinition(Ptr a) { return MemRead(a + cache); }
  void bindDefinition(Ptr a, Ptr row) { MemWrite<Ptr>(a + cache, row); }

  bool VariantRecord::release() {
    if (!row) return true;
    auto db = table();
    using Release = void(__thiscall*)(Ptr, Ptr);
    reinterpret_cast<Release>(MemRead(MemRead(db)))(db, row);
    row = 0;
    auto head = Ptr(bucket + 1);
    return bucket[1] == head && bucket[2] == sentinel(head) && publication::find(kind, id) == shared;
  }

  bool VariantRecord::rebuild(int key) {
    auto previous = row;
    if (building || !release()) return false;
    id = key;
    shared = publication::find(kind, id);
    if (!shared) return false;
    bucket[1] = Ptr(bucket + 1);
    bucket[2] = sentinel(bucket[1]);
    const auto& abi = g_build->variant;
    auto entry = g_engineBase + abi.build;
    building = this;
    auto result = abi.stackId ? reinterpret_cast<Ptr(__cdecl*)(int)>(entry)(id)
                              : reinterpret_cast<Ptr(__fastcall*)(int)>(entry)(id);
    building = nullptr;
    auto profile = g_build->publication->abilityProfileWord * word;
    auto keyOffset = (PublicationLayout::definitionLinkWord + 4) * word;
    return result && result == row && row == bucket[2] && row != shared &&
           (!previous || previous == row) && publication::find(kind, id) == shared &&
           MemRead<int>(row + keyOffset) == id && MemRead(row + profile) == MemRead(shared + profile);
  }
}
