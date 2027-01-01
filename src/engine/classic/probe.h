#pragma once
#include "engine/classic/build.h"
#include "engine/classic/memory.h"
#include <cstring>

namespace classic::catalog {
  struct Probe {
    size_t base;
    const GameBuild& b;
    bool readableCode(size_t offset, size_t bytes) const {
      if (offset >= b.imageSize || bytes > b.imageSize - offset) return false;
      const auto address = base + offset;
      MEMORY_BASIC_INFORMATION page{};
      if (!VirtualQuery(reinterpret_cast<void*>(address), &page, sizeof(page)) ||
          page.AllocationBase != reinterpret_cast<void*>(base) || page.State != MEM_COMMIT ||
          (page.Protect & PAGE_GUARD) ||
          !(page.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
        return false;
      return bytes <= page.RegionSize && address - reinterpret_cast<size_t>(page.BaseAddress) <= page.RegionSize - bytes;
    }
    bool matches(size_t offset, std::string_view bytes) const {
      return readableCode(offset, bytes.size()) &&
        !memcmp(reinterpret_cast<const void*>(base + offset), bytes.data(), bytes.size());
    }
    bool calls(size_t site, size_t target) const {
      if (!readableCode(site, 5) || !readableCode(target, 1) || MemRead<BYTE>(base + site) != 0xe8)
        return false;
      int32_t displacement;
      memcpy(&displacement, reinterpret_cast<const void*>(base + site + 1), sizeof(displacement));
      return site + 5 + displacement == target;
    }
  };
}
