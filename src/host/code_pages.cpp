#include "pch.h"
#include "host/code_pages.h"
#include "host/materialize_code.h"

#include <atomic>
#include <cstdint>
#include <cstring>

#ifdef _M_X64

namespace {

constexpr SIZE_T kPageSize = 0x1000;
constexpr SIZE_T kMaxExecutableSections = 32;
constexpr SIZE_T kSeparateCodeAccess = 8;

struct ExecutableSection {
  uintptr_t base{};
  SIZE_T size{};
};

using ExceptionSlotFn = void(NTAPI*)(PEXCEPTION_RECORD, PCONTEXT);
using NtContinueFn = LONG(NTAPI*)(PCONTEXT, BOOLEAN);

enum class RangeState {
  Ready,
  Cold,
  Invalid,
};

SRWLOCK g_lock = SRWLOCK_INIT;
std::atomic<bool> g_enabled{false};
std::atomic<bool> g_geometryReady{false};
const host::HostBuild* g_build{};

uintptr_t g_exceptionSlot{};
NtContinueFn g_ntContinue{};
ExecutableSection g_executableSections[kMaxExecutableSections]{};
SIZE_T g_executableSectionCount{};

std::atomic<PVOID> g_originalHandler{};
std::atomic<DWORD> g_expectedThread{};
std::atomic<uintptr_t> g_expectedPage{};

void NTAPI ExceptionBridge(PEXCEPTION_RECORD record,
                           PCONTEXT context) noexcept;
const PVOID kExceptionBridge =
    reinterpret_cast<PVOID>(&ExceptionBridge);

bool QueryProtection(uintptr_t address, DWORD* protection) noexcept {
  MEMORY_BASIC_INFORMATION information{};
  if (!VirtualQuery(reinterpret_cast<LPCVOID>(address), &information,
                    sizeof(information)))
    return false;
  if (protection) *protection = information.Protect;
  return true;
}

bool IsReadableProtection(DWORD protection) noexcept {
  return (protection &
          (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
           PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
           PAGE_EXECUTE_WRITECOPY)) != 0;
}

bool ContainsAddress(uintptr_t base, SIZE_T size, uintptr_t address) noexcept {
  return base && size && address >= base && address - base < size;
}

bool ReadExecutableSections(uintptr_t base) noexcept {
  IMAGE_DOS_HEADER dos{};
  memcpy(&dos, reinterpret_cast<const void*>(base), sizeof(dos));
  if (dos.e_magic != IMAGE_DOS_SIGNATURE ||
      dos.e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)))
    return false;

  IMAGE_NT_HEADERS64 nt{};
  memcpy(&nt, reinterpret_cast<const void*>(base + dos.e_lfanew),
         sizeof(nt));
  if (nt.Signature != IMAGE_NT_SIGNATURE ||
      nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
      !nt.OptionalHeader.SizeOfImage ||
      !nt.FileHeader.NumberOfSections)
    return false;

  const SIZE_T mappedSize = nt.OptionalHeader.SizeOfImage;
  const uintptr_t table =
      base + dos.e_lfanew +
      FIELD_OFFSET(IMAGE_NT_HEADERS64, OptionalHeader) +
      nt.FileHeader.SizeOfOptionalHeader;
  const SIZE_T tableSize =
      static_cast<SIZE_T>(nt.FileHeader.NumberOfSections) *
      sizeof(IMAGE_SECTION_HEADER);
  if (table < base || table - base >= mappedSize ||
      tableSize > mappedSize - (table - base))
    return false;

  SIZE_T count = 0;
  for (WORD index = 0; index < nt.FileHeader.NumberOfSections; ++index) {
    IMAGE_SECTION_HEADER section{};
    memcpy(&section,
           reinterpret_cast<const void*>(
               table + index * sizeof(IMAGE_SECTION_HEADER)),
           sizeof(section));
    if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
    SIZE_T size = section.Misc.VirtualSize
                      ? section.Misc.VirtualSize
                      : section.SizeOfRawData;
    if (section.VirtualAddress >= mappedSize) return false;
    size = (std::min)(size, mappedSize - section.VirtualAddress);
    if (!size) continue;
    if (count == kMaxExecutableSections) return false;
    g_executableSections[count++] = {
        base + section.VirtualAddress,
        size,
    };
  }
  g_executableSectionCount = count;
  return count != 0;
}

bool LocateExceptionSlot(uintptr_t ntdll, uintptr_t* slot) noexcept {
  const auto dispatcher = reinterpret_cast<uintptr_t>(
      GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                     "KiUserExceptionDispatcher"));
  if (!dispatcher || !slot) return false;

  BYTE code[40]{};
  memcpy(code, reinterpret_cast<const void*>(dispatcher), sizeof(code));
  for (SIZE_T index = 0; index + 7 <= sizeof(code); ++index) {
    if (code[index] != 0x48 || code[index + 1] != 0x8b ||
        (code[index + 2] & 0xc7) != 0x05)
      continue;
    int32_t displacement = 0;
    memcpy(&displacement, &code[index + 3], sizeof(displacement));
    const uintptr_t candidate =
        dispatcher + index + 7 +
        static_cast<uintptr_t>(static_cast<intptr_t>(displacement));
    MEMORY_BASIC_INFORMATION information{};
    if (!candidate || candidate % sizeof(PVOID) ||
        !VirtualQuery(reinterpret_cast<LPCVOID>(candidate), &information,
                      sizeof(information)) ||
        information.AllocationBase != reinterpret_cast<PVOID>(ntdll) ||
        candidate - reinterpret_cast<uintptr_t>(information.BaseAddress) >
            information.RegionSize - sizeof(PVOID))
      continue;
    *slot = candidate;
    return true;
  }
  return false;
}

bool InitializeGeometry() noexcept {
  if (g_geometryReady.load(std::memory_order_acquire)) return true;
  if (!g_build) return false;
  const HMODULE image = GetModuleHandleW(nullptr);
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  if (!image || !ntdll || client::identify(image) != g_build->host ||
      !ReadExecutableSections(reinterpret_cast<uintptr_t>(image)))
    return false;

  g_ntContinue = reinterpret_cast<NtContinueFn>(
      GetProcAddress(ntdll, "NtContinue"));
  if (!g_ntContinue ||
      !LocateExceptionSlot(reinterpret_cast<uintptr_t>(ntdll),
                           &g_exceptionSlot))
    return false;
  g_geometryReady.store(true, std::memory_order_release);
  return true;
}

bool IsExecutablePage(uintptr_t page) noexcept {
  for (SIZE_T index = 0; index < g_executableSectionCount; ++index) {
    if (ContainsAddress(g_executableSections[index].base,
                        g_executableSections[index].size, page))
      return true;
  }
  return false;
}

RangeState InspectRange(const void* address, SIZE_T size) noexcept {
  if (!address || !size) return RangeState::Invalid;
  const uintptr_t firstAddress = reinterpret_cast<uintptr_t>(address);
  if (size - 1 > UINTPTR_MAX - firstAddress) return RangeState::Invalid;
  const uintptr_t first =
      firstAddress & ~(static_cast<uintptr_t>(kPageSize) - 1);
  const uintptr_t last =
      (firstAddress + size - 1) & ~(static_cast<uintptr_t>(kPageSize) - 1);
  RangeState state = RangeState::Ready;
  for (uintptr_t page = first;; page += kPageSize) {
    if (IsExecutablePage(page)) {
      DWORD protection = 0;
      if (!QueryProtection(page, &protection) || (protection & PAGE_GUARD))
        return RangeState::Invalid;
      if (!IsReadableProtection(protection)) state = RangeState::Cold;
    }
    if (page == last) break;
  }
  return state;
}

bool ReplaceExceptionSlot(PVOID expected, PVOID replacement) noexcept {
  DWORD oldProtection = 0;
  const auto slot = reinterpret_cast<LPVOID>(g_exceptionSlot);
  if (!VirtualProtect(slot, sizeof(PVOID), PAGE_READWRITE, &oldProtection))
    return false;
  const PVOID previous = InterlockedCompareExchangePointer(
      reinterpret_cast<PVOID volatile*>(slot), replacement, expected);
  DWORD ignored = 0;
  const bool restored = VirtualProtect(
      slot, sizeof(PVOID), oldProtection, &ignored) != FALSE;
  return previous == expected && restored;
}

bool TouchPage(uintptr_t page) noexcept {
  bool touched = false;
  __try {
    volatile BYTE byte = *reinterpret_cast<volatile BYTE*>(page);
    (void)byte;
    touched = true;
  } __except (EXCEPTION_EXECUTE_HANDLER) {
  }
  return touched;
}

bool MaterializeColdRange(const void* address, SIZE_T size) noexcept {
  if (!g_geometryReady.load(std::memory_order_acquire) &&
      !InitializeGeometry())
    return false;
  const RangeState range = InspectRange(address, size);
  if (range == RangeState::Ready) return true;
  if (range == RangeState::Invalid) return false;

  const PVOID original = ReadPointerAcquire(
      reinterpret_cast<PVOID const volatile*>(g_exceptionSlot));
  if (!original || original == kExceptionBridge) return false;
  g_originalHandler.store(original, std::memory_order_release);
  if (!ReplaceExceptionSlot(original, kExceptionBridge)) return false;

  const uintptr_t firstAddress = reinterpret_cast<uintptr_t>(address);
  const uintptr_t first =
      firstAddress & ~(static_cast<uintptr_t>(kPageSize) - 1);
  const uintptr_t last =
      (firstAddress + size - 1) & ~(static_cast<uintptr_t>(kPageSize) - 1);
  bool success = true;
  for (uintptr_t page = first;; page += kPageSize) {
    if (IsExecutablePage(page)) {
      DWORD protection = 0;
      if (!QueryProtection(page, &protection) || (protection & PAGE_GUARD)) {
        success = false;
        break;
      }
      if (!IsReadableProtection(protection)) {
        g_expectedPage.store(page, std::memory_order_relaxed);
        g_expectedThread.store(GetCurrentThreadId(),
                               std::memory_order_release);
        const bool touched = TouchPage(page);
        g_expectedThread.store(0, std::memory_order_release);
        if (!touched ||
            ReadPointerAcquire(reinterpret_cast<PVOID const volatile*>(
                g_exceptionSlot)) != kExceptionBridge ||
            !QueryProtection(page, &protection) ||
            (protection & PAGE_GUARD) ||
            !IsReadableProtection(protection)) {
          success = false;
          break;
        }
      }
    }
    if (page == last) break;
  }

  const PVOID current =
      ReadPointerAcquire(reinterpret_cast<PVOID const volatile*>(
          g_exceptionSlot));
  if (current == kExceptionBridge &&
      !ReplaceExceptionSlot(kExceptionBridge, original))
    success = false;
  return success;
}

void NTAPI ExceptionBridge(PEXCEPTION_RECORD record,
                           PCONTEXT context) noexcept {
  const auto original = reinterpret_cast<ExceptionSlotFn>(
      g_originalHandler.load(std::memory_order_acquire));
  if (!original || original == &ExceptionBridge) return;
  if (!record || !context ||
      record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
      record->NumberParameters < 2 ||
      record->ExceptionInformation[0] != 0 ||
      static_cast<uintptr_t>(record->ExceptionInformation[1]) !=
          g_expectedPage.load(std::memory_order_relaxed) ||
      GetCurrentThreadId() !=
          g_expectedThread.load(std::memory_order_acquire)) {
    original(record, context);
    return;
  }

  g_expectedThread.store(0, std::memory_order_release);
  EXCEPTION_RECORD preparation = *record;
  preparation.ExceptionInformation[0] = kSeparateCodeAccess;
  original(&preparation, context);

  DWORD protection = 0;
  if (QueryProtection(record->ExceptionInformation[1], &protection) &&
      !(protection & PAGE_GUARD) &&
      IsReadableProtection(protection) &&
      g_ntContinue(context, FALSE) == 0)
    return;
  original(record, context);
}

}  // namespace

#endif

namespace host {

void EnableDeferredCodePages(const HostBuild& build) noexcept {
#ifdef _M_X64
  g_build = &build;
  g_enabled.store(true, std::memory_order_release);
#else
  (void)build;
#endif
}

bool MaterializeCode(const void* address, std::size_t size) noexcept {
#ifdef _M_X64
  if (!g_enabled.load(std::memory_order_acquire)) return true;
  if (!address || !size) return false;
  if (g_geometryReady.load(std::memory_order_acquire)) {
    const RangeState range = InspectRange(address, size);
    if (range == RangeState::Ready) return true;
    if (range == RangeState::Invalid) return false;
  }

  AcquireSRWLockExclusive(&g_lock);
  const bool result = MaterializeColdRange(address, size);
  ReleaseSRWLockExclusive(&g_lock);
  return result;
#else
  (void)address;
  (void)size;
  return true;
#endif
}

}  // namespace host
