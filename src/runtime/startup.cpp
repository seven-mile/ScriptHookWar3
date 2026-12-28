#include "pch.h"
#include "runtime/startup.h"

#include <winternl.h>

#include <atomic>
#include <cstdint>

namespace {

constexpr LONG kIdle = 0;
constexpr LONG kPreparing = 1;
constexpr LONG kActive = 2;
constexpr LONG kInactive = 3;
constexpr LONG kFailed = 4;

volatile LONG g_state = kIdle;

}  // namespace

#ifdef _M_X64

extern "C" void ShwStartupInstrumentationCallbackStub();

namespace {

using NtProtectVirtualMemoryFn =
    LONG(NTAPI*)(HANDLE, PVOID*, PSIZE_T, ULONG, PULONG);
using NtSetInformationProcessFn =
    LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG);
using ProcessInstrumentationCallback =
    void(NTAPI*)(PEXCEPTION_RECORD, PCONTEXT);

struct InstrumentationInfo {
  ULONG version;
  ULONG reserved;
  PVOID callback;
};

// Warcraft III 3.0.1.24371 x86_64 and the loader distributed with it.
constexpr ULONG kMainTimestamp = 0x6ad67f77;
constexpr ULONG kMainImageSize = 0x0e1ee000;
constexpr ULONG kLoaderTimestamp = 0x6a7e7497;
constexpr ULONG kLoaderImageSize = 0x02620000;

// The loader chooses its startup continuation at this exception checkpoint.
// The accepted continuation is the state observed on its normal startup path
// for the build above: stack frame offset and the flags restored by that path.
// The clear mask only removes condition, direction, and overflow state; callers
// retain unrelated processor flags supplied by the dispatch path.
constexpr ULONG kStartupCheckpointRva = 0xaaba40;
constexpr ULONG kReadyContinuationRva = 0xaad4b6;
constexpr ULONG64 kReadyStackOffset = 0x458;
constexpr ULONG kReadyFlagClearMask = 0x8d5;
constexpr ULONG kReadyFlags = 0x246;

volatile LONG g_internalCallDepth{};
volatile LONG64 g_originalSlotHandler{};
uintptr_t g_slotAddress{};
uintptr_t g_slotPage{};
uintptr_t g_protectReturnPoint{};
NtProtectVirtualMemoryFn g_ntProtectRaw{};
PVOID g_veh{};
std::atomic<uintptr_t> g_loaderBase{};

bool ReadPe64Identity(HMODULE module, uintptr_t* base, ULONG* timestamp,
                      ULONG* imageSize) noexcept {
  if (!module || !base || !timestamp || !imageSize) return false;
  const auto address = reinterpret_cast<uintptr_t>(module);
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(address);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 ||
      dos->e_lfanew >= 0x1000)
    return false;
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
      address + static_cast<uintptr_t>(dos->e_lfanew));
  if (nt->Signature != IMAGE_NT_SIGNATURE ||
      nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
      nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
    return false;
  *base = address;
  *timestamp = nt->FileHeader.TimeDateStamp;
  *imageSize = nt->OptionalHeader.SizeOfImage;
  return true;
}

bool IsSupportedMainImage() noexcept {
  uintptr_t base = 0;
  ULONG timestamp = 0;
  ULONG imageSize = 0;
  return ReadPe64Identity(GetModuleHandleW(nullptr), &base, &timestamp,
                          &imageSize) &&
         timestamp == kMainTimestamp && imageSize == kMainImageSize;
}

uintptr_t VerifiedLoaderBase() noexcept {
  const uintptr_t cached = g_loaderBase.load(std::memory_order_acquire);
  if (cached) return cached;

  uintptr_t base = 0;
  ULONG timestamp = 0;
  ULONG imageSize = 0;
  if (!ReadPe64Identity(GetModuleHandleW(L"war3_loader.dll"), &base,
                        &timestamp, &imageSize) ||
      timestamp != kLoaderTimestamp || imageSize != kLoaderImageSize)
    return 0;

  uintptr_t expected = 0;
  if (!g_loaderBase.compare_exchange_strong(
          expected, base, std::memory_order_acq_rel)) {
    return expected;
  }
  return base;
}

bool LocateExceptionDispatchSlot() noexcept {
  const auto dispatcher = reinterpret_cast<const BYTE*>(
      GetProcAddress(GetModuleHandleW(L"ntdll.dll"),
                     "KiUserExceptionDispatcher"));
  if (!dispatcher || dispatcher[0] != 0xfc || dispatcher[1] != 0x48 ||
      dispatcher[2] != 0x8b || dispatcher[3] != 0x05)
    return false;

  LONG displacement{};
  memcpy(&displacement, dispatcher + 4, sizeof(displacement));
  g_slotAddress =
      reinterpret_cast<uintptr_t>(dispatcher + 8 + displacement);
  g_slotPage = g_slotAddress & ~static_cast<uintptr_t>(0xfff);
  return g_slotAddress != 0;
}

uintptr_t LocateProtectReturnPoint(
    NtProtectVirtualMemoryFn protect) noexcept {
  const auto bytes = reinterpret_cast<const BYTE*>(protect);
  for (size_t offset = 0; offset + 1 < 32; ++offset) {
    if (bytes[offset] == 0x0f && bytes[offset + 1] == 0x05)
      return reinterpret_cast<uintptr_t>(bytes + offset + 2);
  }
  return 0;
}

LONG SetSlotPageProtection(ULONG protection, ULONG* oldProtection) noexcept {
  if (!g_ntProtectRaw || !g_slotPage) return static_cast<LONG>(0xC0000002);
  uintptr_t base = g_slotPage;
  SIZE_T size = 0x1000;
  ULONG old = 0;
  InterlockedIncrement(&g_internalCallDepth);
  const LONG status =
      g_ntProtectRaw(GetCurrentProcess(),
                     reinterpret_cast<PVOID*>(&base), &size,
                     protection, &old);
  InterlockedDecrement(&g_internalCallDepth);
  if (oldProtection) *oldProtection = old;
  return status;
}

void NTAPI StartupDispatchBridge(PEXCEPTION_RECORD record,
                                 PCONTEXT context) noexcept;

LONG CALLBACK StartupExceptionHandler(PEXCEPTION_POINTERS pointers) noexcept {
  if (!pointers || !pointers->ExceptionRecord ||
      !pointers->ContextRecord)
    return EXCEPTION_CONTINUE_SEARCH;
  const EXCEPTION_RECORD* record = pointers->ExceptionRecord;
  CONTEXT* context = pointers->ContextRecord;

  if (record->ExceptionCode != STATUS_ACCESS_VIOLATION ||
      record->NumberParameters < 2 ||
      record->ExceptionInformation[0] != 1 ||
      record->ExceptionInformation[1] != g_slotAddress)
    return EXCEPTION_CONTINUE_SEARCH;

  ULONG oldProtection = 0;
  if (SetSlotPageProtection(PAGE_READWRITE, &oldProtection) < 0)
    return EXCEPTION_CONTINUE_SEARCH;

  BYTE instruction[3]{};
  memcpy(instruction, reinterpret_cast<const void*>(context->Rip),
         sizeof(instruction));
  const bool writesSlot =
      static_cast<uintptr_t>(context->Rsi) == g_slotAddress &&
      instruction[0] == 0x48 && instruction[1] == 0x89 &&
      instruction[2] == 0x3e;
  if (!writesSlot) return EXCEPTION_CONTINUE_EXECUTION;

  const uintptr_t intended = static_cast<uintptr_t>(context->Rdi);
  if (!intended) {
    InterlockedExchange64(&g_originalSlotHandler, 0);
  } else if (intended !=
             reinterpret_cast<uintptr_t>(&StartupDispatchBridge)) {
    InterlockedExchange64(&g_originalSlotHandler,
                          static_cast<LONG64>(intended));
    *reinterpret_cast<volatile uintptr_t*>(g_slotAddress) =
        reinterpret_cast<uintptr_t>(&StartupDispatchBridge);
    context->Rip += sizeof(instruction);
  }
  return EXCEPTION_CONTINUE_EXECUTION;
}

void NTAPI StartupDispatchBridge(PEXCEPTION_RECORD record,
                                 PCONTEXT context) noexcept {
  if (!record || !context) return;

  const uintptr_t loader = VerifiedLoaderBase();
  if (loader && record->ExceptionCode == EXCEPTION_BREAKPOINT &&
      static_cast<uintptr_t>(context->Rip) ==
          loader + kStartupCheckpointRva) {
    context->Rsp =
        static_cast<uintptr_t>(context->Rbp) + kReadyStackOffset;
    context->Rip = loader + kReadyContinuationRva;
    record->ExceptionAddress =
        reinterpret_cast<PVOID>(static_cast<uintptr_t>(context->Rip));
    context->EFlags =
        (context->EFlags & ~static_cast<DWORD>(kReadyFlagClearMask)) |
        kReadyFlags;
  }

  const auto original = reinterpret_cast<ProcessInstrumentationCallback>(
      InterlockedCompareExchange64(&g_originalSlotHandler, 0, 0));
  if (original &&
      original != reinterpret_cast<ProcessInstrumentationCallback>(
                      &StartupDispatchBridge)) {
    original(record, context);
  }
}

}  // namespace

extern "C" void ShwStartupInstrumentationCallbackCapture(
    const ULONG64* registers, const ULONG64* stack) noexcept {
  if (!registers || !stack ||
      InterlockedCompareExchange(&g_internalCallDepth, 0, 0) > 0)
    return;

  // Instrumentation callbacks receive the syscall return image separately
  // from the caller stack. The loader's protection change is recognizable by
  // its return site and the slot address/page still present in its arguments.
  if (registers[9] != g_protectReturnPoint) return;

  bool hasSlotAddress = false;
  bool hasSlotPage = false;
  for (size_t index = 0; index < 16; ++index) {
    if (stack[index] == g_slotAddress) hasSlotAddress = true;
    if (stack[index] == g_slotPage) hasSlotPage = true;
  }
  if (!hasSlotAddress || !hasSlotPage ||
      InterlockedCompareExchange64(&g_originalSlotHandler, 0, 0) != 0)
    return;

  SetSlotPageProtection(PAGE_READONLY, nullptr);
}

#endif

bool PrepareStartupEnvironment() noexcept {
#ifdef _M_X64
  const LONG prior =
      InterlockedCompareExchange(&g_state, kPreparing, kIdle);
  if (prior != kIdle) return prior == kActive;

  if (!IsSupportedMainImage()) {
    InterlockedExchange(&g_state, kInactive);
    return false;
  }

  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  g_ntProtectRaw = reinterpret_cast<NtProtectVirtualMemoryFn>(
      GetProcAddress(ntdll, "NtProtectVirtualMemory"));
  const auto setProcessInformation =
      reinterpret_cast<NtSetInformationProcessFn>(
          GetProcAddress(ntdll, "NtSetInformationProcess"));
  const uintptr_t protectReturnPoint =
      g_ntProtectRaw ? LocateProtectReturnPoint(g_ntProtectRaw) : 0;
  if (!setProcessInformation || !protectReturnPoint ||
      !LocateExceptionDispatchSlot()) {
    InterlockedExchange(&g_state, kFailed);
    return false;
  }
  g_protectReturnPoint = protectReturnPoint;

  g_veh = AddVectoredExceptionHandler(1, StartupExceptionHandler);
  if (!g_veh) {
    InterlockedExchange(&g_state, kFailed);
    return false;
  }

  InstrumentationInfo info{
      0, 0,
      reinterpret_cast<PVOID>(&ShwStartupInstrumentationCallbackStub)};
  const LONG status =
      setProcessInformation(GetCurrentProcess(), 40, &info, sizeof(info));
  if (status < 0) {
    RemoveVectoredExceptionHandler(g_veh);
    g_veh = nullptr;
    InterlockedExchange(&g_state, kFailed);
    return false;
  }

  VerifiedLoaderBase();
  InterlockedExchange(&g_state, kActive);
  return true;
#else
  InterlockedExchange(&g_state, kInactive);
  return false;
#endif
}

bool StartupEnvironmentActive() noexcept {
  return InterlockedCompareExchange(&g_state, 0, 0) == kActive;
}
