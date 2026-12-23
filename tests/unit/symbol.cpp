// No game assets required. Exercise production FindSymbol on synthetic tables:
// legacy node IDs, indexed slot IDs, holes, bounds and per-VM binding.
#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/jass/vm.h"
#include "engine/classic/memory.h"

#include <array>
#include <cassert>
#include <initializer_list>
#include <iostream>

namespace {

constexpr size_t PointerAlign = alignof(size_t);

struct Entry {
  const char* key{};
  uint32_t value{};
  bool present = true;
};

Entry nullSlot() {
  return {nullptr, 0, false};
}

Entry emptyNode() {
  return {};
}

struct Arena {
  alignas(16) std::array<std::byte, 8192> bytes{};
  size_t used{};

  size_t address() const {
    return reinterpret_cast<size_t>(bytes.data());
  }

  size_t alloc(size_t size, size_t alignment = PointerAlign) {
    used = (used + alignment - 1) & ~(alignment - 1);
    assert(used + size <= bytes.size());
    const auto result = address() + used;
    used += size;
    return result;
  }

  template <class T>
  void write(size_t at, T value) {
    MemWrite<T>(at, value);
  }
};

struct VmParts {
  size_t vm{};
  size_t wrapper{};
  size_t table{};
  size_t nodes{};
  size_t sizeOffset{};
  size_t nodesOffset{};
};

struct Fixture {
  Arena arena;
  GameBuild build{};

  explicit Fixture(bool indexed) {
    build.vmSymbols = sizeof(size_t);
    if (indexed) {
      build.jass.symbolTable = 2 * sizeof(size_t);
      build.jass.symbolCount = 0;
      build.jass.symbolNodes = sizeof(size_t);
      build.jass.symbolKey = 5 * sizeof(size_t);
      build.jass.indexedSymbols = true;
    } else {
      // The supported reverse_table builds are Win32-only.
      assert(sizeof(size_t) == 4);
      build.jass.symbolTable = 8;
      build.jass.symbolCount = 4;
      build.jass.symbolNodes = 8;
      build.jass.symbolKey = 0x14;
      build.jass.symbolValue = 0x18;
    }
    g_build = &build;
    g_engineBase = 0;
  }

  VmParts addVm(std::initializer_list<Entry> entries) {
    VmParts parts;
    parts.vm = arena.alloc(build.vmSymbols + sizeof(size_t));
    parts.wrapper = arena.alloc(3 * sizeof(size_t));
    parts.table = arena.alloc(8 * sizeof(size_t));
    parts.sizeOffset = build.jass.symbolCount;
    parts.nodesOffset = build.jass.symbolNodes;
    parts.nodes = arena.alloc(entries.size() * sizeof(size_t));

    arena.write<size_t>(parts.vm + build.vmSymbols, parts.wrapper);
    arena.write<size_t>(parts.wrapper + build.jass.symbolTable, parts.table);
    arena.write<uint32_t>(parts.table + parts.sizeOffset, entries.size());
    if constexpr (sizeof(size_t) == 8) {
      if (build.jass.indexedSymbols) {
        assert(parts.sizeOffset + 2 * sizeof(uint32_t) <= parts.nodesOffset);
        arena.write<uint32_t>(parts.table + parts.sizeOffset + sizeof(uint32_t), 0xdeadbeef);
      }
    }
    arena.write<size_t>(parts.table + parts.nodesOffset, parts.nodes);

    size_t index = 0;
    for (const auto& entry : entries) {
      size_t node = 0;
      if (entry.present) {
        node = arena.alloc(7 * sizeof(size_t));
        if (entry.key) arena.write<const char*>(node + build.jass.symbolKey, entry.key);
        if (!build.jass.indexedSymbols)
          arena.write<uint32_t>(node + build.jass.symbolValue, entry.value);
      }
      arena.write<size_t>(parts.nodes + index * sizeof(size_t), node);
      ++index;
    }
    return parts;
  }
};

void testLegacyTable() {
  assert(sizeof(size_t) == 4);
  Fixture fixture(false);
  const auto parts = fixture.addVm({
      nullSlot(),
      {"IsUnitType", 73},
      emptyNode(),
      {"Outside", 9},
  });

  assert(FindSymbol(parts.vm, "IsUnitType") == 73);
  assert(FindSymbol(parts.vm, "Outside") == 9);
  assert(FindSymbol(parts.vm, "isunittype") == 0);
  assert(FindSymbol(parts.vm, "missing") == 0);

  fixture.arena.write<uint32_t>(parts.table + parts.sizeOffset, 3);
  assert(FindSymbol(parts.vm, "IsUnitType") == 73);
  assert(FindSymbol(parts.vm, "Outside") == 0);
  fixture.arena.write<uint32_t>(parts.table + parts.sizeOffset, 0);
  assert(FindSymbol(parts.vm, "IsUnitType") == 0);
  fixture.arena.write<uint32_t>(parts.table + parts.sizeOffset, 4);

  fixture.arena.write<size_t>(parts.table + parts.nodesOffset, 0);
  assert(FindSymbol(parts.vm, "IsUnitType") == 0);
  fixture.arena.write<size_t>(parts.table + parts.nodesOffset, parts.nodes);

  fixture.arena.write<size_t>(parts.vm + fixture.build.vmSymbols, 0);
  assert(FindSymbol(parts.vm, "IsUnitType") == 0);
  assert(FindSymbol(0, "IsUnitType") == 0);
  assert(FindSymbol(parts.vm, nullptr) == 0);
}

void testIndexedTable() {
  Fixture fixture(true);
  const auto parts = fixture.addVm({
      {"IsUnitType", 999},
      nullSlot(),
      emptyNode(),
      {"IsUnitType", 123},
      {"Outside", 5},
  });

  assert(FindSymbol(parts.vm, "IsUnitType") == 3);
  assert(FindSymbol(parts.vm, "Outside") == 4);
  assert(FindSymbol(parts.vm, "isunittype") == 0);

  fixture.arena.write<size_t>(parts.table + parts.nodesOffset, 0);
  assert(FindSymbol(parts.vm, "IsUnitType") == 0);
  fixture.arena.write<size_t>(parts.table + parts.nodesOffset, parts.nodes);

  fixture.arena.write<uint32_t>(parts.table + parts.sizeOffset, 4);
  assert(FindSymbol(parts.vm, "IsUnitType") == 3);
  assert(FindSymbol(parts.vm, "Outside") == 0);
  fixture.arena.write<uint32_t>(parts.table + parts.sizeOffset, 3);
  assert(FindSymbol(parts.vm, "IsUnitType") == 0);
}

void testVmBoundTable(bool indexed) {
  Fixture fixture(indexed);
  const auto first = fixture.addVm({nullSlot(), {"IsUnitType", 11}});
  const auto second = fixture.addVm({nullSlot(), nullSlot(), nullSlot(), {"IsUnitType", 37}});

  assert(FindSymbol(first.vm, "IsUnitType") == (indexed ? 1 : 11));
  assert(FindSymbol(second.vm, "IsUnitType") == (indexed ? 3 : 37));

  fixture.arena.write<size_t>(first.wrapper + fixture.build.jass.symbolTable, 0);
  assert(FindSymbol(first.vm, "IsUnitType") == 0);
  assert(FindSymbol(second.vm, "IsUnitType") == (indexed ? 3 : 37));
}

}

int main() {
  if constexpr (sizeof(size_t) == 4) testLegacyTable();
  testIndexedTable();
  testVmBoundTable(true);
  if constexpr (sizeof(size_t) == 4) testVmBoundTable(false);
  std::cout << "symbol lookup OK\n";
}
