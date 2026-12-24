#include "pch.h"
#include "runtime/image.h"

#include <detours/detours.h>
#include <winternl.h>

#include <atomic>
#include <cstdint>

namespace {

// The engine creates and maps its code view through ntdll's section API.
// Win32 file-mapping wrappers do not expose the native allocation attributes.
using NtCreateSectionFn = NTSTATUS(NTAPI*)(
    PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PLARGE_INTEGER, ULONG, ULONG,
    HANDLE);
using NtMapViewOfSectionFn = NTSTATUS(NTAPI*)(
    HANDLE, HANDLE, PVOID*, ULONG_PTR, SIZE_T, PLARGE_INTEGER, PSIZE_T,
    ULONG, ULONG, ULONG);

// SEC_NO_CHANGE is accepted by the native section API but is not declared in
// the public user-mode SDK headers.
constexpr ULONG kSectionNoChange = 0x00400000;
// Base page protection occupies the low byte; upper bits carry cache/guard modifiers.
constexpr ULONG kPageProtectionMask = 0xff;

enum class State : uint32_t { Idle, Armed, Ready, Failed };

std::atomic<State> g_state{State::Idle};
std::atomic<HANDLE> g_section{};
uintptr_t g_imageBase{};
ULONG g_imageSize{};
NtCreateSectionFn g_createSection{};
NtMapViewOfSectionFn g_mapView{};

bool IsExecutableProtection(ULONG protection) noexcept {
  const ULONG base = protection & kPageProtectionMask;
  return base == PAGE_EXECUTE || base == PAGE_EXECUTE_READ ||
         base == PAGE_EXECUTE_READWRITE ||
         base == PAGE_EXECUTE_WRITECOPY;
}

NTSTATUS NTAPI NtCreateSectionDetour(
    PHANDLE section, ACCESS_MASK access, POBJECT_ATTRIBUTES attributes,
    PLARGE_INTEGER maximumSize, ULONG pageProtection, ULONG allocationType,
    HANDLE fileHandle) noexcept {
  const ULONGLONG size =
      maximumSize ? static_cast<ULONGLONG>(maximumSize->QuadPart) : 0;
  const bool targetRequest =
      section && fileHandle == nullptr && maximumSize &&
      size == static_cast<ULONGLONG>(g_imageSize) &&
      (allocationType & SEC_COMMIT) != 0 &&
      (allocationType & kSectionNoChange) != 0;
  const ULONG effectiveAttributes =
      targetRequest ? (allocationType & ~kSectionNoChange) : allocationType;

  const NTSTATUS status = g_createSection(
      section, access, attributes, maximumSize, pageProtection,
      effectiveAttributes, fileHandle);

  if (targetRequest) {
    if (status >= 0 && section && *section)
      g_section.store(*section, std::memory_order_release);
    else
      g_state.store(State::Failed, std::memory_order_release);
  }
  return status;
}

NTSTATUS NTAPI NtMapViewOfSectionDetour(
    HANDLE section, HANDLE process, PVOID* baseAddress,
    ULONG_PTR zeroBits, SIZE_T commitSize,
    PLARGE_INTEGER sectionOffset, PSIZE_T viewSize,
    ULONG inheritDisposition, ULONG allocationType,
    ULONG win32Protect) noexcept {
  const HANDLE targetSection = g_section.load(std::memory_order_acquire);
  const bool targetRequest =
      targetSection && section == targetSection &&
      process == GetCurrentProcess() &&
      (sectionOffset == nullptr || sectionOffset->QuadPart == 0) &&
      baseAddress && *baseAddress &&
      reinterpret_cast<uintptr_t>(*baseAddress) == g_imageBase &&
      IsExecutableProtection(win32Protect);
  const ULONG effectiveProtect =
      targetRequest ? PAGE_EXECUTE_READWRITE : win32Protect;

  const NTSTATUS status = g_mapView(
      section, process, baseAddress, zeroBits, commitSize,
      sectionOffset, viewSize, inheritDisposition, allocationType,
      effectiveProtect);

  if (targetRequest) {
    const bool ready =
        g_state.load(std::memory_order_acquire) != State::Failed &&
        status >= 0 && baseAddress && *baseAddress &&
        reinterpret_cast<uintptr_t>(*baseAddress) == g_imageBase;
    g_state.store(ready ? State::Ready : State::Failed,
                  std::memory_order_release);
  }
  return status;
}

bool AttachLoaderHooks() noexcept {
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  if (!ntdll) return false;
  auto create = reinterpret_cast<NtCreateSectionFn>(
      GetProcAddress(ntdll, "NtCreateSection"));
  auto map = reinterpret_cast<NtMapViewOfSectionFn>(
      GetProcAddress(ntdll, "NtMapViewOfSection"));
  if (!create || !map) return false;

  if (DetourTransactionBegin() != NO_ERROR) return false;
  if (DetourUpdateThread(GetCurrentThread()) != NO_ERROR ||
      DetourAttach(reinterpret_cast<PVOID*>(&create),
                   reinterpret_cast<PVOID>(NtCreateSectionDetour)) != NO_ERROR ||
      DetourAttach(reinterpret_cast<PVOID*>(&map),
                   reinterpret_cast<PVOID>(NtMapViewOfSectionDetour)) != NO_ERROR) {
    DetourTransactionAbort();
    return false;
  }
  if (DetourTransactionCommit() != NO_ERROR) return false;

  g_createSection = create;
  g_mapView = map;
  return true;
}

bool DetachLoaderHooks() noexcept {
  if (!g_createSection && !g_mapView) return true;
  if (DetourTransactionBegin() != NO_ERROR) return false;
  LONG error = DetourUpdateThread(GetCurrentThread());
  if (error == NO_ERROR && g_createSection)
    error = DetourDetach(reinterpret_cast<PVOID*>(&g_createSection),
                         reinterpret_cast<PVOID>(NtCreateSectionDetour));
  if (error == NO_ERROR && g_mapView)
    error = DetourDetach(reinterpret_cast<PVOID*>(&g_mapView),
                         reinterpret_cast<PVOID>(NtMapViewOfSectionDetour));
  if (error != NO_ERROR) {
    DetourTransactionAbort();
    return false;
  }
  if (DetourTransactionCommit() != NO_ERROR) return false;

  g_createSection = nullptr;
  g_mapView = nullptr;
  return true;
}

}  // namespace

bool PrepareExecutableImage() noexcept {
  State expected = State::Idle;
  if (!g_state.compare_exchange_strong(
          expected, State::Armed, std::memory_order_acq_rel))
    return expected == State::Ready;

  g_imageBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
  if (g_imageBase) {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_imageBase);
    if (dos->e_magic == IMAGE_DOS_SIGNATURE && dos->e_lfanew > 0) {
      const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
          g_imageBase + static_cast<uintptr_t>(dos->e_lfanew));
      if (nt->Signature == IMAGE_NT_SIGNATURE &&
          nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR_MAGIC)
        g_imageSize = nt->OptionalHeader.SizeOfImage;
    }
  }
  if (!g_imageBase || !g_imageSize || !AttachLoaderHooks()) {
    g_state.store(State::Failed, std::memory_order_release);
    return false;
  }
  return true;
}

bool ExecutableImageReady() noexcept {
  return g_state.load(std::memory_order_acquire) == State::Ready;
}

bool FinishExecutableImage() noexcept {
  if (!ExecutableImageReady()) return false;
  if (!DetachLoaderHooks()) {
    g_state.store(State::Failed, std::memory_order_release);
    return false;
  }
  return true;
}

void AbandonExecutableImage() noexcept {
  DetachLoaderHooks();
  g_state.store(State::Failed, std::memory_order_release);
}
