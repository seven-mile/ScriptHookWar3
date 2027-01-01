#include "pch.h"
#include "runtime/startup.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>

#ifdef _M_X64

extern "C" std::uintptr_t CompleteStartupWorkItem() noexcept {
  return 0;
}

namespace {

constexpr std::size_t kAnchorCount = 3;
constexpr std::size_t kMaximumWorkItems = 64;
constexpr std::size_t kMaximumRecordSize = 4096;
constexpr DWORD kLoaderRetryMs = 10;
constexpr DWORD kScanRetryMs = 10;
constexpr SIZE_T kScanChunkSize = 0x10000;
constexpr ULONGLONG kDiscoveryLimitMs = 10000;
constexpr ULONGLONG kDrainLimitMs = 5000;

struct QueueView {
  std::uintptr_t begin{};
  std::uintptr_t end{};
  std::uintptr_t capacity{};
  std::uint32_t count{};
};

std::atomic<const runtime::RuntimeBuild*> g_build{};
std::atomic<bool> g_prepareStarted{false};

bool ReadPe64Identity(HMODULE module, std::uintptr_t* base,
                      ULONG* timestamp, ULONG* imageSize) noexcept {
  if (!module || !base || !timestamp || !imageSize) return false;
  const auto address = reinterpret_cast<std::uintptr_t>(module);
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(address);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 ||
      dos->e_lfanew >= 0x1000)
    return false;
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
      address + static_cast<std::uintptr_t>(dos->e_lfanew));
  if (nt->Signature != IMAGE_NT_SIGNATURE ||
      nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
      nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
    return false;
  *base = address;
  *timestamp = nt->FileHeader.TimeDateStamp;
  *imageSize = nt->OptionalHeader.SizeOfImage;
  return true;
}

bool ReadPointer(std::uintptr_t address, std::uintptr_t* value) noexcept {
  if (!address || !value) return false;
  SIZE_T copied = 0;
  return ReadProcessMemory(GetCurrentProcess(),
                           reinterpret_cast<LPCVOID>(address), value,
                           sizeof(*value), &copied) != FALSE &&
         copied == sizeof(*value);
}

bool IsWritableRange(std::uintptr_t address, SIZE_T size) noexcept {
  if (!address || !size) return false;
  std::uintptr_t cursor = address;
  SIZE_T remaining = size;
  while (remaining) {
    MEMORY_BASIC_INFORMATION region{};
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(cursor), &region,
                      sizeof(region)) ||
        region.State != MEM_COMMIT || region.Type != MEM_PRIVATE ||
        (region.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0)
      return false;
    const DWORD protect = region.Protect & 0xFF;
    if (protect != PAGE_READWRITE && protect != PAGE_WRITECOPY &&
        protect != PAGE_EXECUTE_READWRITE &&
        protect != PAGE_EXECUTE_WRITECOPY)
      return false;
    const std::uintptr_t regionBase =
        reinterpret_cast<std::uintptr_t>(region.BaseAddress);
    const std::uintptr_t regionEnd =
        regionBase + static_cast<std::uintptr_t>(region.RegionSize);
    if (cursor < regionBase || cursor >= regionEnd) return false;
    const SIZE_T available = static_cast<SIZE_T>(regionEnd - cursor);
    const SIZE_T step = remaining < available ? remaining : available;
    cursor += step;
    remaining -= step;
  }
  return true;
}

bool MatchLoader(const runtime::RuntimeBuild& build,
                 std::uintptr_t* base) noexcept {
  if (!base) return false;
  const HMODULE module = GetModuleHandleW(build.loader.module);
  std::uintptr_t address = 0;
  ULONG timestamp = 0;
  ULONG imageSize = 0;
  if (!ReadPe64Identity(module, &address, &timestamp, &imageSize) ||
      timestamp != build.loader.timestamp ||
      imageSize != build.loader.imageSize)
    return false;
  *base = address;
  return true;
}

bool ValidateTemplate(std::uintptr_t candidate, std::uintptr_t loaderBase,
                      const runtime::RuntimeBuild& build,
                      std::uintptr_t* context) noexcept {
  if (!candidate || (candidate & 7) || !context) return false;
  const auto& abi = build.startup;
  if (!abi.recordCount || abi.recordCount > kMaximumWorkItems ||
      abi.recordSize < sizeof(std::uintptr_t) * 3 ||
      abi.recordSize > kMaximumRecordSize)
    return false;
  const std::uintptr_t loaderEnd =
      loaderBase + static_cast<std::uintptr_t>(build.loader.imageSize);
  std::uintptr_t commonContext = 0;
  for (std::uint32_t index = 0; index < abi.recordCount; ++index) {
    const std::uintptr_t record =
        candidate + static_cast<std::uintptr_t>(index) * abi.recordSize;
    std::uintptr_t callback = 0;
    std::uintptr_t argument = 0;
    std::uintptr_t itemContext = 0;
    if (!ReadPointer(record, &callback) ||
        !ReadPointer(record + sizeof(std::uintptr_t), &argument) ||
        !ReadPointer(record + 2 * sizeof(std::uintptr_t), &itemContext))
      return false;
    if (index < kAnchorCount &&
        callback !=
            loaderBase + static_cast<std::uintptr_t>(abi.anchors[index]))
      return false;
    if (callback < loaderBase || callback >= loaderEnd || argument)
      return false;
    if (index == 0) {
      commonContext = itemContext;
    } else if (itemContext != commonContext) {
      return false;
    }
  }
  if (!commonContext || (commonContext & 7)) return false;
  *context = commonContext;
  return true;
}

bool ScanForTemplate(std::uintptr_t loaderBase,
                     const runtime::RuntimeBuild& build,
                     std::uintptr_t* context) noexcept {
  if (!context) return false;
  const std::uintptr_t firstCallback =
      loaderBase +
      static_cast<std::uintptr_t>(build.startup.anchors[0]);
  SYSTEM_INFO info{};
  GetSystemInfo(&info);
  std::uintptr_t cursor = reinterpret_cast<std::uintptr_t>(
      info.lpMinimumApplicationAddress);
  const std::uintptr_t maximum = reinterpret_cast<std::uintptr_t>(
      info.lpMaximumApplicationAddress);
  cursor = (cursor + 7) & ~std::uintptr_t{7};
  std::array<BYTE, kScanChunkSize> buffer{};
  while (cursor < maximum) {
    MEMORY_BASIC_INFORMATION region{};
    const SIZE_T queried =
        VirtualQuery(reinterpret_cast<LPCVOID>(cursor), &region,
                     sizeof(region));
    if (!queried || !region.RegionSize) {
      cursor += 0x1000;
      continue;
    }
    const std::uintptr_t regionBase =
        reinterpret_cast<std::uintptr_t>(region.BaseAddress);
    const std::uintptr_t regionEnd =
        regionBase + static_cast<std::uintptr_t>(region.RegionSize);
    const DWORD protect = region.Protect & 0xFF;
    const bool eligible =
        region.State == MEM_COMMIT && region.Type == MEM_PRIVATE &&
        (region.Protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0 &&
        (protect == PAGE_READWRITE || protect == PAGE_WRITECOPY ||
         protect == PAGE_EXECUTE_READWRITE ||
         protect == PAGE_EXECUTE_WRITECOPY);
    if (eligible) {
      for (std::uintptr_t chunk = regionBase; chunk < regionEnd;
           chunk += kScanChunkSize) {
        const SIZE_T remaining =
            static_cast<SIZE_T>(regionEnd - chunk);
        const SIZE_T wanted =
            remaining < kScanChunkSize ? remaining : kScanChunkSize;
        SIZE_T copied = 0;
        if (!ReadProcessMemory(GetCurrentProcess(),
                               reinterpret_cast<LPCVOID>(chunk),
                               buffer.data(), wanted, &copied) ||
            copied < sizeof(std::uintptr_t))
          continue;
        for (SIZE_T offset = 0;
             offset + sizeof(std::uintptr_t) <= copied; offset += 8) {
          std::uintptr_t value = 0;
          memcpy(&value, buffer.data() + offset, sizeof(value));
          if (value != firstCallback) continue;
          if (ValidateTemplate(chunk + offset, loaderBase, build, context))
            return true;
        }
      }
    }
    if (regionEnd <= cursor) break;
    cursor = (regionEnd + 7) & ~std::uintptr_t{7};
  }
  return false;
}

bool ReadQueueView(std::uintptr_t context,
                   const runtime::RuntimeBuild& build,
                   QueueView* view) noexcept {
  if (!context || !view) return false;
  const auto& abi = build.startup;
  std::uintptr_t begin = 0;
  std::uintptr_t end = 0;
  std::uintptr_t capacity = 0;
  if (!ReadPointer(context + abi.queueBeginOffset, &begin) ||
      !ReadPointer(context + abi.queueEndOffset, &end) ||
      !ReadPointer(context + abi.queueCapacityOffset, &capacity))
    return false;
  if (!begin && !end && !capacity) {
    *view = {};
    return true;
  }
  if (!begin || begin > end || end > capacity) return false;
  const std::uintptr_t countBytes = end - begin;
  const std::uintptr_t capacityBytes = capacity - begin;
  if (countBytes % abi.recordSize || capacityBytes % abi.recordSize)
    return false;
  const std::uintptr_t count = countBytes / abi.recordSize;
  if (count > 4096 || capacityBytes > kScanChunkSize) return false;
  view->begin = begin;
  view->end = end;
  view->capacity = capacity;
  view->count = static_cast<std::uint32_t>(count);
  return true;
}

bool ValidateActiveQueue(std::uintptr_t begin, std::uintptr_t context,
                         std::uintptr_t loaderBase,
                         const runtime::RuntimeBuild& build) noexcept {
  const auto& abi = build.startup;
  const std::uintptr_t loaderEnd =
      loaderBase + static_cast<std::uintptr_t>(build.loader.imageSize);
  for (std::uint32_t index = 0; index < abi.recordCount; ++index) {
    const std::uintptr_t record =
        begin + static_cast<std::uintptr_t>(index) * abi.recordSize;
    std::uintptr_t callback = 0;
    std::uintptr_t argument = 0;
    std::uintptr_t itemContext = 0;
    if (!ReadPointer(record, &callback) ||
        !ReadPointer(record + sizeof(std::uintptr_t), &argument) ||
        !ReadPointer(record + 2 * sizeof(std::uintptr_t), &itemContext))
      return false;
    if (callback < loaderBase || callback >= loaderEnd || argument ||
        itemContext != context)
      return false;
  }
  return true;
}

void RestoreCompletedQueue(
    std::uintptr_t begin, const runtime::RuntimeBuild& build,
    const std::array<std::uintptr_t, kMaximumWorkItems>& originals) noexcept;

bool PatchActiveQueue(std::uintptr_t begin, std::uintptr_t context,
                      std::uintptr_t loaderBase,
                      const runtime::RuntimeBuild& build,
                      std::array<std::uintptr_t, kMaximumWorkItems>* originals)
    noexcept {
  if (!originals ||
      !ValidateActiveQueue(begin, context, loaderBase, build))
    return false;
  const auto& abi = build.startup;
  const SIZE_T tableSize =
      static_cast<SIZE_T>(abi.recordCount) * abi.recordSize;
  if (!IsWritableRange(begin, tableSize)) return false;
  const std::uintptr_t completion =
      reinterpret_cast<std::uintptr_t>(&CompleteStartupWorkItem);
  for (std::uint32_t index = 0; index < abi.recordCount; ++index) {
    const std::uintptr_t record =
        begin + static_cast<std::uintptr_t>(index) * abi.recordSize;
    std::uintptr_t original = 0;
    if (!ReadPointer(record, &original)) return false;
    (*originals)[index] = original;
    const LONG64 previous = InterlockedExchange64(
        reinterpret_cast<volatile LONG64*>(reinterpret_cast<LPVOID>(record)),
        static_cast<LONG64>(completion));
    if (static_cast<std::uintptr_t>(previous) != original) {
      RestoreCompletedQueue(begin, build, *originals);
      return false;
    }
  }
  return true;
}

void RestoreCompletedQueue(std::uintptr_t begin,
                           const runtime::RuntimeBuild& build,
                           const std::array<std::uintptr_t,
                                            kMaximumWorkItems>& originals)
    noexcept {
  const auto& abi = build.startup;
  const SIZE_T tableSize =
      static_cast<SIZE_T>(abi.recordCount) * abi.recordSize;
  if (!IsWritableRange(begin, tableSize)) return;
  const std::uintptr_t completion =
      reinterpret_cast<std::uintptr_t>(&CompleteStartupWorkItem);
  for (std::uint32_t index = 0; index < abi.recordCount; ++index) {
    const std::uintptr_t record =
        begin + static_cast<std::uintptr_t>(index) * abi.recordSize;
    InterlockedCompareExchange64(
        reinterpret_cast<volatile LONG64*>(reinterpret_cast<LPVOID>(record)),
        static_cast<LONG64>(originals[index]),
        static_cast<LONG64>(completion));
  }
}

DWORD WINAPI StartupWorker(void*) {
  const runtime::RuntimeBuild* build = g_build.load(std::memory_order_acquire);
  if (!build) return 0;
  const ULONGLONG started = GetTickCount64();
  std::uintptr_t loaderBase = 0;
  while (GetTickCount64() - started < kDiscoveryLimitMs) {
    if (MatchLoader(*build, &loaderBase)) break;
    Sleep(kLoaderRetryMs);
  }
  if (!loaderBase) return 0;

  std::uintptr_t context = 0;
  while (GetTickCount64() - started < kDiscoveryLimitMs) {
    if (ScanForTemplate(loaderBase, *build, &context)) break;
    Sleep(kScanRetryMs);
  }
  if (!context) return 0;

  QueueView view{};
  std::array<std::uintptr_t, kMaximumWorkItems> originals{};
  std::uintptr_t patchedQueue = 0;
  while (GetTickCount64() - started < kDiscoveryLimitMs) {
    if (ReadQueueView(context, *build, &view) &&
        view.count == build->startup.recordCount &&
        PatchActiveQueue(view.begin, context, loaderBase, *build,
                         &originals)) {
      patchedQueue = view.begin;
      break;
    }
    Sleep(1);
  }
  if (!patchedQueue) return 0;

  const ULONGLONG patched = GetTickCount64();
  while (GetTickCount64() - patched < kDrainLimitMs) {
    if (ReadQueueView(context, *build, &view) && view.count == 0) {
      Sleep(50);
      RestoreCompletedQueue(patchedQueue, *build, originals);
      return 0;
    }
    Sleep(1);
  }
  return 0;
}

}  // namespace

#endif

bool PrepareStartupEnvironment(const runtime::RuntimeBuild& build) noexcept {
#ifdef _M_X64
  bool expected = false;
  if (!g_prepareStarted.compare_exchange_strong(
          expected, true, std::memory_order_acq_rel))
    return true;

  g_build.store(&build, std::memory_order_release);
  const HANDLE worker =
      CreateThread(nullptr, 0, StartupWorker, nullptr, 0, nullptr);
  if (!worker) {
    g_build.store(nullptr, std::memory_order_release);
    g_prepareStarted.store(false, std::memory_order_release);
    return false;
  }
  SetThreadPriority(worker, THREAD_PRIORITY_ABOVE_NORMAL);
  CloseHandle(worker);
  return true;
#else
  (void)build;
  return false;
#endif
}
