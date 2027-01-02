#include "pch.h"
#include "host/code_pages.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <type_traits>

#ifdef _M_X64

namespace {

constexpr SIZE_T kPageSize = 0x1000;
constexpr SIZE_T kMaxSections = 16;
constexpr ULONG64 kExecuteFault = 8;

using ExceptionSlotFn = void(NTAPI*)(PEXCEPTION_RECORD, PCONTEXT);
using NtContinueFn = LONG(NTAPI*)(PCONTEXT, BOOLEAN);

struct Section {
  uintptr_t base, end;
};

struct DeferredCodePages {
  // Initialized once in EnableDeferredCodePages() before engine probes run.
  PVOID volatile* slot{};
  NtContinueFn ntContinue{};
  Section sections[kMaxSections]{};
  SIZE_T sectionCount{};

  // Synchronizes temporary exception-slot swaps across cold-page calls.
  SRWLOCK lock = SRWLOCK_INIT;
  // Monotonically holds the loader's handler so concurrent exceptions that
  // entered ExceptionBridge just before slot restore still forward safely.
  std::atomic<PVOID> original{};
  // Exact (thread, page) gate for the active TouchPage() read. touchPage is
  // written before releasing touchTid and read only on the matching thread.
  std::atomic<DWORD> touchTid{};
  uintptr_t touchPage{};
};

static_assert(std::is_trivially_destructible_v<DeferredCodePages>);

DeferredCodePages g_pages;

bool QueryReadable(uintptr_t page, bool& readable) noexcept {
  MEMORY_BASIC_INFORMATION mbi{};
  if (!VirtualQuery(reinterpret_cast<LPCVOID>(page), &mbi, sizeof(mbi)) ||
      mbi.State != MEM_COMMIT || (mbi.Protect & PAGE_GUARD))
    return false;
  constexpr DWORD kReadable =
      PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
      PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
  readable = (mbi.Protect & kReadable) != 0;
  return true;
}

bool IsExecutablePage(uintptr_t page) noexcept {
  for (SIZE_T i = 0; i < g_pages.sectionCount; ++i) {
    if (page + kPageSize > g_pages.sections[i].base &&
        page < g_pages.sections[i].end)
      return true;
  }
  return false;
}

bool ReadExecutableSections(uintptr_t base) noexcept {
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE ||
      dos->e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)))
    return false;
  const auto* nt =
      reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE ||
      nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
      !nt->OptionalHeader.SizeOfImage || !nt->FileHeader.NumberOfSections)
    return false;

  const SIZE_T imageSize = nt->OptionalHeader.SizeOfImage;
  const auto* table = IMAGE_FIRST_SECTION(nt);
  const uintptr_t tableEnd = reinterpret_cast<uintptr_t>(
      table + nt->FileHeader.NumberOfSections);
  if (reinterpret_cast<uintptr_t>(table) < base || tableEnd > base + imageSize)
    return false;

  SIZE_T count = 0;
  for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
    const auto& s = table[i];
    if (!(s.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
    if (s.VirtualAddress >= imageSize) return false;
    SIZE_T size = s.Misc.VirtualSize ? s.Misc.VirtualSize : s.SizeOfRawData;
    size = (std::min)(size, imageSize - s.VirtualAddress);
    if (!size) continue;
    if (count == kMaxSections) return false;
    g_pages.sections[count++] = {base + s.VirtualAddress,
                                 base + s.VirtualAddress + size};
  }
  g_pages.sectionCount = count;
  return count != 0;
}

PVOID volatile* LocateExceptionSlot(HMODULE ntdll) noexcept {
  const auto dispatcher = reinterpret_cast<uintptr_t>(
      GetProcAddress(ntdll, "KiUserExceptionDispatcher"));
  if (!dispatcher) return nullptr;

  // Bounded scan of KiUserExceptionDispatcher's entry for its RIP-relative
  // load of the user-mode exception pre-handler pointer slot.
  const auto* code = reinterpret_cast<const BYTE*>(dispatcher);
  for (SIZE_T i = 0; i + 7 <= 40; ++i) {
    if (code[i] != 0x48 || code[i + 1] != 0x8b || (code[i + 2] & 0xc7) != 0x05)
      continue;
    int32_t disp = 0;
    memcpy(&disp, code + i + 3, sizeof(disp));
    const uintptr_t candidate =
        dispatcher + i + 7 + static_cast<uintptr_t>(static_cast<intptr_t>(disp));
    MEMORY_BASIC_INFORMATION mbi{};
    if (!candidate || (candidate % sizeof(PVOID)) != 0 ||
        !VirtualQuery(reinterpret_cast<LPCVOID>(candidate), &mbi, sizeof(mbi)) ||
        mbi.State != MEM_COMMIT || mbi.AllocationBase != ntdll ||
        candidate - reinterpret_cast<uintptr_t>(mbi.BaseAddress) >
            mbi.RegionSize - sizeof(PVOID))
      continue;
    return reinterpret_cast<PVOID volatile*>(candidate);
  }
  return nullptr;
}

bool SwapSlot(PVOID expected, PVOID replacement) noexcept {
  if (ReadPointerAcquire(g_pages.slot) != expected) return false;
  DWORD oldProtect = 0;
  auto* target = const_cast<PVOID*>(g_pages.slot);
  if (!VirtualProtect(target, sizeof(PVOID), PAGE_READWRITE, &oldProtect))
    return false;
  const PVOID prev =
      InterlockedCompareExchangePointer(g_pages.slot, replacement, expected);
  DWORD ignored = 0;
  const bool restored =
      VirtualProtect(target, sizeof(PVOID), oldProtect, &ignored) != FALSE;
  return prev == expected && restored;
}

bool InspectRange(uintptr_t first, uintptr_t last, bool& hasCold) noexcept {
  hasCold = false;
  for (uintptr_t page = first;; page += kPageSize) {
    if (IsExecutablePage(page)) {
      bool readable = false;
      if (!QueryReadable(page, readable)) return false;
      if (!readable) hasCold = true;
    }
    if (page == last) break;
  }
  return true;
}

bool TouchPage(uintptr_t page) noexcept {
  __try {
    (void)*reinterpret_cast<volatile BYTE*>(page);
    return true;
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return false;
  }
}

void NTAPI ExceptionBridge(PEXCEPTION_RECORD record,
                           PCONTEXT context) noexcept {
  const auto original = reinterpret_cast<ExceptionSlotFn>(
      g_pages.original.load(std::memory_order_acquire));
  if (!original || original == &ExceptionBridge) return;
  if (!record || !context ||
      record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
      record->NumberParameters < 2 ||
      record->ExceptionInformation[0] != 0 ||
      GetCurrentThreadId() !=
          g_pages.touchTid.load(std::memory_order_acquire) ||
      static_cast<uintptr_t>(record->ExceptionInformation[1]) !=
          g_pages.touchPage) {
    original(record, context);
    return;
  }

  g_pages.touchTid.store(0, std::memory_order_relaxed);
  EXCEPTION_RECORD prep = *record;
  prep.ExceptionInformation[0] = kExecuteFault;
  original(&prep, context);

  bool readable = false;
  if (QueryReadable(g_pages.touchPage, readable) && readable &&
      g_pages.ntContinue(context, FALSE) == 0)
    return;
  original(record, context);
}

struct ExclusiveLock {
  SRWLOCK& lock;
  explicit ExclusiveLock(SRWLOCK& l) noexcept : lock(l) {
    AcquireSRWLockExclusive(&lock);
  }
  ~ExclusiveLock() noexcept { ReleaseSRWLockExclusive(&lock); }
};

struct SlotGuard {
  PVOID original;
  bool active;
  explicit SlotGuard(PVOID orig) noexcept
      : original(orig),
        active(SwapSlot(orig, reinterpret_cast<PVOID>(&ExceptionBridge))) {}
  ~SlotGuard() noexcept {
    if (active) SwapSlot(reinterpret_cast<PVOID>(&ExceptionBridge), original);
  }
};

}  // namespace

#endif

namespace host {

bool EnableDeferredCodePages() noexcept {
#ifdef _M_X64
  if (g_pages.slot) return true;
  const HMODULE image = GetModuleHandleW(nullptr);
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  if (!image || !ntdll ||
      !ReadExecutableSections(reinterpret_cast<uintptr_t>(image)))
    return false;
  g_pages.ntContinue =
      reinterpret_cast<NtContinueFn>(GetProcAddress(ntdll, "NtContinue"));
  if (!g_pages.ntContinue) return false;
  g_pages.slot = LocateExceptionSlot(ntdll);
  return g_pages.slot != nullptr;
#else
  return false;
#endif
}

bool MaterializeCode(const void* address, std::size_t size) noexcept {
#ifdef _M_X64
  if (!g_pages.slot) return true;
  if (!address || !size) return false;
  const uintptr_t start = reinterpret_cast<uintptr_t>(address);
  if (size - 1 > UINTPTR_MAX - start) return false;

  const uintptr_t first = start & ~(kPageSize - 1);
  const uintptr_t last = (start + size - 1) & ~(kPageSize - 1);
  bool hasCold = false;
  if (!InspectRange(first, last, hasCold)) return false;
  if (!hasCold) return true;

  ExclusiveLock guard(g_pages.lock);
  if (!InspectRange(first, last, hasCold)) return false;
  if (!hasCold) return true;

  const PVOID original = ReadPointerAcquire(g_pages.slot);
  if (!original || original == reinterpret_cast<PVOID>(&ExceptionBridge))
    return false;
  g_pages.original.store(original, std::memory_order_release);

  SlotGuard bridge(original);
  if (!bridge.active) return false;

  for (uintptr_t page = first;; page += kPageSize) {
    if (IsExecutablePage(page)) {
      bool readable = false;
      if (!QueryReadable(page, readable)) return false;
      if (!readable) {
        g_pages.touchPage = page;
        g_pages.touchTid.store(GetCurrentThreadId(), std::memory_order_release);
        const bool touched = TouchPage(page);
        g_pages.touchTid.store(0, std::memory_order_relaxed);
        if (!touched || !QueryReadable(page, readable) || !readable)
          return false;
      }
    }
    if (page == last) break;
  }
  return true;
#else
  (void)address;
  (void)size;
  return true;
#endif
}

}  // namespace host
