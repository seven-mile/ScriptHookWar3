#include "pch.h"
#include "runtime/startup.h"

#include <winternl.h>

#include <atomic>
#include <cstdint>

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

volatile LONG g_internalCallDepth{};
volatile LONG64 g_originalSlotHandler{};
uintptr_t g_slotAddress{};
uintptr_t g_slotPage{};
uintptr_t g_protectReturnPoint{};
NtProtectVirtualMemoryFn g_ntProtectRaw{};
PVOID g_veh{};
std::atomic<uintptr_t> g_loaderBase{};
std::atomic<const runtime::RuntimeBuild*> g_build{};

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

uintptr_t VerifiedLoaderBase() noexcept {
  const uintptr_t cached = g_loaderBase.load(std::memory_order_acquire);
  if (cached) return cached;
  const runtime::RuntimeBuild* build =
      g_build.load(std::memory_order_acquire);
  if (!build) return 0;

  uintptr_t base = 0;
  ULONG timestamp = 0;
  ULONG imageSize = 0;
  if (!ReadPe64Identity(GetModuleHandleW(build->loader.module), &base,
                        &timestamp, &imageSize) ||
      timestamp != build->loader.timestamp ||
      imageSize != build->loader.imageSize)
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

  const runtime::RuntimeBuild* build =
      g_build.load(std::memory_order_acquire);
  const uintptr_t loader = VerifiedLoaderBase();
  if (build && loader && record->ExceptionCode == EXCEPTION_BREAKPOINT &&
      static_cast<uintptr_t>(context->Rip) ==
          loader + build->startup.checkpointRva) {
    const runtime::StartupAbi& abi = build->startup;
    context->Rsp =
        static_cast<uintptr_t>(context->Rbp) +
        static_cast<uintptr_t>(abi.readyFrameOffset);
    context->Rip = loader + abi.readyContinuationRva;
    record->ExceptionAddress =
        reinterpret_cast<PVOID>(static_cast<uintptr_t>(context->Rip));
    context->EFlags =
        (context->EFlags & ~static_cast<DWORD>(abi.flagClearMask)) |
        abi.acceptedFlags;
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

bool PrepareStartupEnvironment(const runtime::RuntimeBuild& build) noexcept {
#ifdef _M_X64
  g_build.store(&build, std::memory_order_release);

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
    g_build.store(nullptr, std::memory_order_release);
    return false;
  }
  g_protectReturnPoint = protectReturnPoint;

  g_veh = AddVectoredExceptionHandler(1, StartupExceptionHandler);
  if (!g_veh) {
    g_build.store(nullptr, std::memory_order_release);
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
    g_build.store(nullptr, std::memory_order_release);
    return false;
  }

  VerifiedLoaderBase();
  return true;
#else
  (void)build;
  return false;
#endif
}
