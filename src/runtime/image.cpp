#include "pch.h"
#include "runtime/image.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <limits>

namespace {

using NtCreateSectionFn = LONG(NTAPI*)(
    PHANDLE, ULONG, PVOID, PLARGE_INTEGER, ULONG, ULONG, HANDLE);
using NtMapViewOfSectionFn = LONG(NTAPI*)(
    HANDLE, HANDLE, PVOID*, ULONG_PTR, SIZE_T, PLARGE_INTEGER, PSIZE_T,
    ULONG, ULONG, ULONG);

constexpr ULONG kSecCommit = 0x08000000;
constexpr ULONG kSecNoChange = 0x00400000;
constexpr SIZE_T kJumpSize = 5;

#if defined(_WIN64)
constexpr SIZE_T kOriginalSize = 8;
constexpr SIZE_T kPatchOffset = 3;
#else
constexpr SIZE_T kOriginalSize = 5;
constexpr SIZE_T kPatchOffset = 0;
#endif

enum class State : uint32_t { Idle, Armed, Ready, Failed };

struct EntryHook {
  BYTE* target{};
  BYTE original[kOriginalSize]{};
  BYTE* trampoline{};
  bool installed{};
};

std::atomic<State> g_state{State::Idle};
std::atomic<HANDLE> g_section{};
uintptr_t g_imageBase{};
ULONG g_imageSize{};
EntryHook g_createHook{};
EntryHook g_mapHook{};

bool PatchBytes(BYTE* target, const BYTE* bytes, SIZE_T length) noexcept {
  DWORD oldProtect = 0;
  if (!VirtualProtect(target, length, PAGE_EXECUTE_READWRITE, &oldProtect))
    return false;
  memcpy(target, bytes, length);
  FlushInstructionCache(GetCurrentProcess(), target, length);
  DWORD ignored = 0;
  const BOOL restored = VirtualProtect(target, length, oldProtect, &ignored);
  return restored && memcmp(target, bytes, length) == 0;
}

#if defined(_WIN64)
BYTE* TryAllocateNear(uintptr_t center, bool upward) noexcept {
  constexpr uintptr_t kGranularity = 0x10000;
  constexpr uintptr_t kMaxDistance = 0x7fff0000;
  const uintptr_t lower =
      center > kMaxDistance ? center - kMaxDistance : 0;
  const uintptr_t upper =
      center < std::numeric_limits<uintptr_t>::max() - kMaxDistance
          ? center + kMaxDistance
          : std::numeric_limits<uintptr_t>::max();
  const uintptr_t mask = kGranularity - 1;
  uintptr_t cursor = upward ? (center + mask) & ~mask : center & ~mask;

  while (upward ? cursor < upper : cursor > lower) {
    MEMORY_BASIC_INFORMATION info{};
    const SIZE_T queried = VirtualQuery(
        reinterpret_cast<const void*>(cursor), &info, sizeof(info));
    if (queried != sizeof(info)) {
      cursor = upward ? cursor + kGranularity : cursor - kGranularity;
      continue;
    }

    if (info.State == MEM_FREE) {
      BYTE* memory = reinterpret_cast<BYTE*>(VirtualAlloc(
          reinterpret_cast<void*>(cursor), 0x1000,
          MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
      if (memory) {
        const uintptr_t found = reinterpret_cast<uintptr_t>(memory);
        const uintptr_t distance =
            found > center ? found - center : center - found;
        if (distance <= kMaxDistance) return memory;
        VirtualFree(memory, 0, MEM_RELEASE);
      }
      cursor = upward ? cursor + kGranularity : cursor - kGranularity;
      continue;
    }

    const uintptr_t regionBase =
        reinterpret_cast<uintptr_t>(info.BaseAddress);
    const uintptr_t regionEnd = regionBase + info.RegionSize;
    if (upward) {
      uintptr_t next = (regionEnd + mask) & ~mask;
      if (next <= cursor) next = cursor + kGranularity;
      cursor = next;
    } else {
      const uintptr_t block = regionBase & ~mask;
      cursor = block > kGranularity ? block - kGranularity : lower;
    }
  }
  return nullptr;
}

BYTE* AllocateNear(uintptr_t center) noexcept {
  BYTE* memory = TryAllocateNear(center, true);
  if (!memory) memory = TryAllocateNear(center, false);
  return memory;
}

bool FitsRelative32(int64_t displacement) noexcept {
  return displacement >= std::numeric_limits<int32_t>::min() &&
         displacement <= std::numeric_limits<int32_t>::max();
}
#endif

bool InstallEntryHook(EntryHook& hook, const char* name,
                      void* replacement) noexcept {
  HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  if (!ntdll) return false;
  auto* target = reinterpret_cast<BYTE*>(GetProcAddress(ntdll, name));
  if (!target) return false;

  BYTE* trampoline{};

#if defined(_WIN64)
  if (target[0] != 0x4c || target[1] != 0x8b || target[2] != 0xd1 ||
      target[3] != 0xb8)
    return false;

  BYTE* code = AllocateNear(reinterpret_cast<uintptr_t>(target));
  if (!code) return false;

  const uintptr_t destination = reinterpret_cast<uintptr_t>(replacement);
  BYTE* relay = code;
  relay[0] = 0xff;
  relay[1] = 0x25;
  const DWORD zero = 0;
  memcpy(relay + 2, &zero, sizeof(zero));
  memcpy(relay + 6, &destination, sizeof(destination));

  trampoline = code + 32;
  memcpy(hook.original, target, kOriginalSize);
  memcpy(trampoline, hook.original, kOriginalSize);
  trampoline[kOriginalSize] = 0xe9;
  const int64_t back =
      static_cast<int64_t>(reinterpret_cast<uintptr_t>(
          target + kOriginalSize)) -
      static_cast<int64_t>(reinterpret_cast<uintptr_t>(
          trampoline + kOriginalSize + kJumpSize));
  if (!FitsRelative32(back)) {
    VirtualFree(code, 0, MEM_RELEASE);
    return false;
  }
  const int32_t back32 = static_cast<int32_t>(back);
  memcpy(trampoline + kOriginalSize + 1, &back32, sizeof(back32));

  const int64_t relayDelta =
      static_cast<int64_t>(reinterpret_cast<uintptr_t>(relay)) -
      static_cast<int64_t>(reinterpret_cast<uintptr_t>(
          target + kPatchOffset + kJumpSize));
  if (!FitsRelative32(relayDelta)) {
    VirtualFree(code, 0, MEM_RELEASE);
    return false;
  }

  BYTE jump[kJumpSize]{0xe9};
  const int32_t jump32 = static_cast<int32_t>(relayDelta);
  memcpy(jump + 1, &jump32, sizeof(jump32));
  FlushInstructionCache(GetCurrentProcess(), code, 64);
#else
  if (target[0] != 0xb8) return false;

  trampoline = reinterpret_cast<BYTE*>(
      VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE,
                   PAGE_EXECUTE_READWRITE));
  if (!trampoline) return false;

  memcpy(hook.original, target, kOriginalSize);
  memcpy(trampoline, hook.original, kOriginalSize);
  trampoline[kOriginalSize] = 0xe9;
  const DWORD returnOffset = static_cast<DWORD>(
      reinterpret_cast<uintptr_t>(target + kOriginalSize) -
      reinterpret_cast<uintptr_t>(
          trampoline + kOriginalSize + kJumpSize));
  memcpy(trampoline + kOriginalSize + 1, &returnOffset,
         sizeof(returnOffset));

  BYTE jump[kJumpSize]{0xe9};
  const DWORD displacement = static_cast<DWORD>(
      reinterpret_cast<uintptr_t>(replacement) -
      reinterpret_cast<uintptr_t>(
          target + kPatchOffset + kJumpSize));
  memcpy(jump + 1, &displacement, sizeof(displacement));
#endif

  hook.target = target;
  hook.trampoline = trampoline;
  if (!PatchBytes(target + kPatchOffset, jump, sizeof(jump))) {
#if defined(_WIN64)
    VirtualFree(code, 0, MEM_RELEASE);
#else
    VirtualFree(trampoline, 0, MEM_RELEASE);
#endif
    hook = {};
    return false;
  }
  hook.installed = true;
  return true;
}

bool RestoreEntryHook(EntryHook& hook) noexcept {
  if (!hook.installed) return true;
  const bool restored = PatchBytes(
      hook.target + kPatchOffset, hook.original + kPatchOffset, kJumpSize);
  if (restored) hook.installed = false;
  return restored;
}

LONG NTAPI NtCreateSectionDetour(
    PHANDLE section, ULONG access, PVOID attributes,
    PLARGE_INTEGER maximumSize, ULONG pageProtection, ULONG allocationType,
    HANDLE fileHandle) noexcept {
  const ULONGLONG size =
      maximumSize ? static_cast<ULONGLONG>(maximumSize->QuadPart) : 0;
  const bool targetRequest =
      section && fileHandle == nullptr && maximumSize &&
      size == static_cast<ULONGLONG>(g_imageSize) &&
      (allocationType & kSecCommit) != 0 &&
      (allocationType & kSecNoChange) != 0;
  const ULONG effectiveAttributes =
      targetRequest ? (allocationType & ~kSecNoChange) : allocationType;

  const auto create = reinterpret_cast<NtCreateSectionFn>(
      g_createHook.trampoline);
  const LONG status = create(
      section, access, attributes, maximumSize, pageProtection,
      effectiveAttributes, fileHandle);

  if (targetRequest) {
    if (status >= 0 && section && *section)
      g_section.store(*section, std::memory_order_release);
    else {
      g_state.store(State::Failed, std::memory_order_release);
      RestoreEntryHook(g_mapHook);
    }
    if (!RestoreEntryHook(g_createHook))
      g_state.store(State::Failed, std::memory_order_release);
  }
  return status;
}

LONG NTAPI NtMapViewOfSectionDetour(
    HANDLE section, HANDLE process, PVOID* baseAddress,
    ULONG_PTR zeroBits, SIZE_T commitSize,
    PLARGE_INTEGER sectionOffset, PSIZE_T viewSize,
    ULONG inheritDisposition, ULONG allocationType,
    ULONG win32Protect) noexcept {
  const HANDLE targetSection = g_section.load(std::memory_order_acquire);
  const ULONG protection = win32Protect & 0xff;
  const bool executes =
      protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
      protection == PAGE_EXECUTE_READWRITE ||
      protection == PAGE_EXECUTE_WRITECOPY;
  const bool targetRequest =
      targetSection && section == targetSection &&
      process == GetCurrentProcess() &&
      (sectionOffset == nullptr || sectionOffset->QuadPart == 0) &&
      baseAddress && *baseAddress &&
      reinterpret_cast<uintptr_t>(*baseAddress) == g_imageBase &&
      executes;
  const ULONG effectiveProtect =
      targetRequest ? PAGE_EXECUTE_READWRITE : win32Protect;

  const auto map = reinterpret_cast<NtMapViewOfSectionFn>(
      g_mapHook.trampoline);
  const LONG status = map(
      section, process, baseAddress, zeroBits, commitSize,
      sectionOffset, viewSize, inheritDisposition, allocationType,
      effectiveProtect);

  if (targetRequest) {
    const bool ready =
        status >= 0 && baseAddress && *baseAddress &&
        reinterpret_cast<uintptr_t>(*baseAddress) == g_imageBase;
    const bool restored = RestoreEntryHook(g_mapHook);
    g_state.store(ready && restored ? State::Ready : State::Failed,
                  std::memory_order_release);
  }
  return status;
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
  if (!g_imageBase || !g_imageSize) {
    g_state.store(State::Failed, std::memory_order_release);
    return false;
  }

  if (!InstallEntryHook(
          g_createHook, "NtCreateSection",
          reinterpret_cast<void*>(NtCreateSectionDetour))) {
    g_state.store(State::Failed, std::memory_order_release);
    return false;
  }
  if (!InstallEntryHook(
          g_mapHook, "NtMapViewOfSection",
          reinterpret_cast<void*>(NtMapViewOfSectionDetour))) {
    RestoreEntryHook(g_createHook);
    g_state.store(State::Failed, std::memory_order_release);
    return false;
  }
  return true;
}

bool ExecutableImageReady() noexcept {
  return g_state.load(std::memory_order_acquire) == State::Ready;
}

void AbandonExecutableImage() noexcept {
  const State current = g_state.load(std::memory_order_acquire);
  if (current != State::Armed && current != State::Failed) return;
  const bool mapRestored = RestoreEntryHook(g_mapHook);
  const bool createRestored = RestoreEntryHook(g_createHook);
  if (current == State::Armed || !mapRestored || !createRestored)
    g_state.store(State::Failed, std::memory_order_release);
}
