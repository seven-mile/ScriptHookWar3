#include "pch.h"
#include "host/code_pages.h"

#include <detours/detours.h>
#include <intrin.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#ifdef _M_X64

namespace {

constexpr SIZE_T kPageSize = 0x1000;
constexpr SIZE_T kMaximumPendingWritePages = 8;

using ExceptionSlotFn = void(NTAPI*)(PEXCEPTION_RECORD, PCONTEXT);
using NtContinueFn = LONG(NTAPI*)(PCONTEXT, BOOLEAN);
using VirtualProtectFn = BOOL(WINAPI*)(LPVOID, SIZE_T, DWORD, PDWORD);
using VirtualProtectExFn =
    BOOL(WINAPI*)(HANDLE, LPVOID, SIZE_T, DWORD, PDWORD);

struct PendingWriteState {
  BOOL active;
  BOOL originalTrapFlag;
  DWORD pageCount;
  uintptr_t pages[kMaximumPendingWritePages];
  DWORD restoreProtection[kMaximumPendingWritePages];
};

std::atomic<const host::HostBuild*> g_build{};
std::atomic<bool> g_started{};
HANDLE g_stopEvent{};
HANDLE g_workerThread{};
DWORD g_pendingWriteTls = TLS_OUT_OF_INDEXES;
uintptr_t g_imageBase{};
SIZE_T g_imageSize{};
uintptr_t g_loaderBase{};
SIZE_T g_loaderSize{};
uintptr_t g_ntdllBase{};
SIZE_T g_ntdllSize{};
uintptr_t g_slotAddress{};
std::atomic<PVOID> g_originalSlot{};
NtContinueFn g_ntContinue{};
VirtualProtectFn g_realVirtualProtect{};
VirtualProtectExFn g_realVirtualProtectEx{};
std::atomic<bool> g_protectionBridgeInstalled{};
std::vector<std::pair<uintptr_t, SIZE_T>> g_executableSections;

bool SafeRead(const void* source, void* destination, SIZE_T size) noexcept {
  SIZE_T copied = 0;
  return ReadProcessMemory(GetCurrentProcess(), source, destination, size,
                           &copied) != FALSE &&
         copied == size;
}

bool QueryProtection(uintptr_t address, DWORD* protect) noexcept {
  MEMORY_BASIC_INFORMATION information{};
  if (!VirtualQuery(reinterpret_cast<LPCVOID>(address), &information,
                    sizeof(information)))
    return false;
  if (protect) *protect = information.Protect;
  return true;
}

bool ContainsAddress(uintptr_t base, SIZE_T size, uintptr_t address) noexcept {
  return base && size && address >= base && address - base < size;
}

SIZE_T ReadImageSize(uintptr_t base) noexcept {
  if (!base) return 0;
  IMAGE_DOS_HEADER dos{};
  if (!SafeRead(reinterpret_cast<const void*>(base), &dos, sizeof(dos)) ||
      dos.e_magic != IMAGE_DOS_SIGNATURE ||
      dos.e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)))
    return 0;
  IMAGE_NT_HEADERS64 nt{};
  if (!SafeRead(reinterpret_cast<const void*>(base + dos.e_lfanew), &nt,
                sizeof(nt)) ||
      nt.Signature != IMAGE_NT_SIGNATURE ||
      nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
    return 0;
  return nt.OptionalHeader.SizeOfImage;
}

bool ReadExecutableSections(uintptr_t base, SIZE_T imageSize) noexcept {
  g_executableSections.clear();
  IMAGE_DOS_HEADER dos{};
  if (!SafeRead(reinterpret_cast<const void*>(base), &dos, sizeof(dos)) ||
      dos.e_magic != IMAGE_DOS_SIGNATURE ||
      dos.e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)))
    return false;
  IMAGE_NT_HEADERS64 nt{};
  if (!SafeRead(reinterpret_cast<const void*>(base + dos.e_lfanew), &nt,
                sizeof(nt)) ||
      nt.Signature != IMAGE_NT_SIGNATURE ||
      nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
      nt.FileHeader.NumberOfSections == 0)
    return false;
  const uintptr_t table =
      base + dos.e_lfanew +
      FIELD_OFFSET(IMAGE_NT_HEADERS64, OptionalHeader) +
      nt.FileHeader.SizeOfOptionalHeader;
  const SIZE_T tableSize =
      static_cast<SIZE_T>(nt.FileHeader.NumberOfSections) *
      sizeof(IMAGE_SECTION_HEADER);
  if (table < base || table - base >= imageSize ||
      tableSize > imageSize - (table - base))
    return false;
  for (WORD index = 0; index < nt.FileHeader.NumberOfSections; ++index) {
    IMAGE_SECTION_HEADER section{};
    if (!SafeRead(
            reinterpret_cast<const void*>(
                table + index * sizeof(IMAGE_SECTION_HEADER)),
            &section, sizeof(section)))
      return false;
    if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
    SIZE_T size = section.Misc.VirtualSize
                      ? section.Misc.VirtualSize
                      : section.SizeOfRawData;
    if (section.VirtualAddress >= imageSize) return false;
    const SIZE_T available =
        imageSize - static_cast<SIZE_T>(section.VirtualAddress);
    if (size > available) size = available;
    if (size) {
      g_executableSections.emplace_back(
          base + section.VirtualAddress, size);
    }
  }
  return !g_executableSections.empty();
}

bool LocateExceptionSlot() noexcept {
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  const uintptr_t dispatcher = reinterpret_cast<uintptr_t>(
      GetProcAddress(ntdll, "KiUserExceptionDispatcher"));
  if (!ContainsAddress(g_ntdllBase, g_ntdllSize, dispatcher)) return false;
  BYTE code[40]{};
  if (!SafeRead(reinterpret_cast<const void*>(dispatcher), code,
                sizeof(code)))
    return false;
  for (SIZE_T index = 0; index + 7 <= ARRAYSIZE(code); ++index) {
    if (code[index] != 0x48 || code[index + 1] != 0x8b ||
        (code[index + 2] & 0xc7) != 0x05)
      continue;
    int32_t displacement = 0;
    memcpy(&displacement, &code[index + 3], sizeof(displacement));
    const uintptr_t candidate =
        dispatcher + index + 7 +
        static_cast<uintptr_t>(static_cast<intptr_t>(displacement));
    if (!ContainsAddress(g_ntdllBase, g_ntdllSize, candidate) ||
        g_ntdllSize - (candidate - g_ntdllBase) < sizeof(PVOID))
      continue;
    g_slotAddress = candidate;
    return true;
  }
  return false;
}

bool IsMainImageExecutableAddress(uintptr_t address) noexcept {
  for (const auto& [base, size] : g_executableSections) {
    if (ContainsAddress(base, size, address)) return true;
  }
  return false;
}

bool IsExternalInstruction(uintptr_t address) noexcept {
  return !ContainsAddress(g_imageBase, g_imageSize, address) &&
         !ContainsAddress(g_loaderBase, g_loaderSize, address);
}

bool ProtectionMakesPageAccessible(DWORD protection) noexcept {
  return (protection & 0xff) != PAGE_NOACCESS;
}

void PrepareProtectionRange(LPVOID address, SIZE_T size) noexcept {
  if (!address || !size) return;
  const uintptr_t first =
      reinterpret_cast<uintptr_t>(address) & ~(kPageSize - 1);
  const uintptr_t lastAddress =
      reinterpret_cast<uintptr_t>(address) + size - 1;
  const uintptr_t last = lastAddress & ~(kPageSize - 1);
  for (uintptr_t page = first;; page += kPageSize) {
    if (IsMainImageExecutableAddress(page)) {
      DWORD protection = 0;
      if (QueryProtection(page, &protection) &&
          (protection & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                         PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                         PAGE_EXECUTE_WRITECOPY)) == 0) {
        __try {
          volatile BYTE byte = *reinterpret_cast<volatile BYTE*>(page);
          (void)byte;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
      }
    }
    if (page == last) break;
  }
}

BOOL WINAPI VirtualProtectBridge(LPVOID address, SIZE_T size,
                                 DWORD newProtection,
                                 PDWORD oldProtection) {
  const uintptr_t caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
  if (g_slotAddress && ProtectionMakesPageAccessible(newProtection) &&
      IsExternalInstruction(caller))
    PrepareProtectionRange(address, size);
  return g_realVirtualProtect(address, size, newProtection, oldProtection);
}

BOOL WINAPI VirtualProtectExBridge(HANDLE process, LPVOID address, SIZE_T size,
                                   DWORD newProtection,
                                   PDWORD oldProtection) {
  const uintptr_t caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
  if (process == GetCurrentProcess() && g_slotAddress &&
      ProtectionMakesPageAccessible(newProtection) &&
      IsExternalInstruction(caller))
    PrepareProtectionRange(address, size);
  return g_realVirtualProtectEx(process, address, size, newProtection,
                                oldProtection);
}

bool InstallProtectionBridge() noexcept {
  const HMODULE kernelBase = GetModuleHandleW(L"kernelbase.dll");
  const HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
  g_realVirtualProtect = reinterpret_cast<VirtualProtectFn>(
      GetProcAddress(kernelBase ? kernelBase : kernel32, "VirtualProtect"));
  g_realVirtualProtectEx = reinterpret_cast<VirtualProtectExFn>(
      GetProcAddress(kernelBase ? kernelBase : kernel32, "VirtualProtectEx"));
  if (!g_realVirtualProtect || !g_realVirtualProtectEx) return false;

  LONG status = DetourTransactionBegin();
  if (status != NO_ERROR) return false;
  status = DetourUpdateThread(GetCurrentThread());
  if (status == NO_ERROR) {
    status = DetourAttach(
        reinterpret_cast<PVOID*>(&g_realVirtualProtect),
        reinterpret_cast<PVOID>(VirtualProtectBridge));
  }
  if (status == NO_ERROR) {
    status = DetourAttach(
        reinterpret_cast<PVOID*>(&g_realVirtualProtectEx),
        reinterpret_cast<PVOID>(VirtualProtectExBridge));
  }
  status = status == NO_ERROR ? DetourTransactionCommit()
                              : DetourTransactionAbort();
  if (status != NO_ERROR) return false;
  g_protectionBridgeInstalled.store(true, std::memory_order_release);
  return true;
}

void RemoveProtectionBridge() noexcept {
  if (!g_protectionBridgeInstalled.load(std::memory_order_acquire)) return;
  LONG status = DetourTransactionBegin();
  if (status == NO_ERROR)
    status = DetourUpdateThread(GetCurrentThread());
  if (status == NO_ERROR) {
    status = DetourDetach(
        reinterpret_cast<PVOID*>(&g_realVirtualProtect),
        reinterpret_cast<PVOID>(VirtualProtectBridge));
  }
  if (status == NO_ERROR) {
    status = DetourDetach(
        reinterpret_cast<PVOID*>(&g_realVirtualProtectEx),
        reinterpret_cast<PVOID>(VirtualProtectExBridge));
  }
  if (status == NO_ERROR) {
    DetourTransactionCommit();
  } else {
    DetourTransactionAbort();
  }
  g_protectionBridgeInstalled.store(false, std::memory_order_release);
}

ExceptionSlotFn OriginalSlot() noexcept {
  return reinterpret_cast<ExceptionSlotFn>(
      g_originalSlot.load(std::memory_order_acquire));
}

bool WriteExceptionSlot(PVOID value) noexcept {
  DWORD oldProtect = 0;
  if (!VirtualProtect(reinterpret_cast<LPVOID>(g_slotAddress),
                      sizeof(PVOID), PAGE_READWRITE, &oldProtect))
    return false;
  InterlockedExchangePointer(
      reinterpret_cast<PVOID volatile*>(g_slotAddress), value);
  DWORD ignored = 0;
  return VirtualProtect(reinterpret_cast<LPVOID>(g_slotAddress),
                        sizeof(PVOID), oldProtect, &ignored) != FALSE;
}

PendingWriteState* ExistingThreadState() noexcept {
  if (g_pendingWriteTls == TLS_OUT_OF_INDEXES) return nullptr;
  return static_cast<PendingWriteState*>(TlsGetValue(g_pendingWriteTls));
}

PendingWriteState* CurrentThreadState() noexcept {
  PendingWriteState* state = ExistingThreadState();
  if (state) return state;
  state = static_cast<PendingWriteState*>(
      HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(PendingWriteState)));
  if (!state) return nullptr;
  if (!TlsSetValue(g_pendingWriteTls, state)) {
    HeapFree(GetProcessHeap(), 0, state);
    return nullptr;
  }
  return state;
}

bool QueuePendingPage(PendingWriteState* state, uintptr_t page,
                      DWORD restoreProtection) noexcept {
  for (DWORD index = 0; index < state->pageCount; ++index) {
    if (state->pages[index] == page) return true;
  }
  if (state->pageCount >= kMaximumPendingWritePages) return false;
  state->pages[state->pageCount] = page;
  state->restoreProtection[state->pageCount] = restoreProtection;
  ++state->pageCount;
  return true;
}

void RestorePendingPages(PendingWriteState* state,
                         const CONTEXT* context) noexcept {
  const BOOL originalTrapFlag = state->originalTrapFlag;
  for (DWORD index = 0; index < state->pageCount; ++index) {
    DWORD oldProtect = 0;
    VirtualProtect(reinterpret_cast<void*>(state->pages[index]), kPageSize,
                   state->restoreProtection[index], &oldProtect);
  }
  state->pageCount = 0;
  state->active = FALSE;
  CONTEXT resume = *context;
  resume.ContextFlags = CONTEXT_ALL;
  resume.EFlags &= ~0x100ull;
  if (originalTrapFlag) resume.EFlags |= 0x100ull;
  resume.Dr6 &= ~(1ull << 14);
  g_ntContinue(&resume, FALSE);
}

void NTAPI ExceptionBridge(PEXCEPTION_RECORD record, PCONTEXT context) {
  PendingWriteState* pending = ExistingThreadState();
  if (record && context && record->ExceptionCode == EXCEPTION_SINGLE_STEP &&
      pending && pending->active) {
    RestorePendingPages(pending, context);
    return;
  }

  const ExceptionSlotFn original = OriginalSlot();
  if (!record || !context || !original || original == ExceptionBridge ||
      record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
      record->NumberParameters < 2) {
    if (original) original(record, context);
    return;
  }

  const ULONG64 accessType = record->ExceptionInformation[0];
  const bool readFault = accessType == 0;
  const bool writeFault = accessType == 1;
  const uintptr_t faultAddress =
      static_cast<uintptr_t>(record->ExceptionInformation[1]);
  const uintptr_t instructionAddress =
      static_cast<uintptr_t>(context->Rip);
  if ((!readFault && !writeFault) ||
      !IsMainImageExecutableAddress(faultAddress) ||
      !IsExternalInstruction(instructionAddress)) {
    original(record, context);
    return;
  }

  const uintptr_t page = faultAddress & ~(kPageSize - 1);
  DWORD protect = 0;
  QueryProtection(page, &protect);
  const bool readable =
      (protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                  PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                  PAGE_EXECUTE_WRITECOPY)) != 0;
  const bool writable =
      (protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE |
                  PAGE_EXECUTE_WRITECOPY)) != 0;

  bool materialized = readable;
  if (!readable) {
    EXCEPTION_RECORD preparation = *record;
    preparation.ExceptionInformation[0] = 8;
    original(&preparation, context);
    BYTE probe = 0;
    materialized =
        SafeRead(reinterpret_cast<const void*>(page), &probe, sizeof(probe));
    if (!materialized) {
      original(record, context);
      return;
    }
    if (readFault) {
      CONTEXT resume = *context;
      resume.ContextFlags = CONTEXT_ALL;
      g_ntContinue(&resume, FALSE);
      return;
    }
  }

  if (writeFault && materialized && !writable) {
    PendingWriteState* state = CurrentThreadState();
    if (!state) {
      original(record, context);
      return;
    }
    const bool firstPageForInstruction = !state->active;
    if (firstPageForInstruction) {
      state->originalTrapFlag =
          (context->EFlags & 0x100ull) ? TRUE : FALSE;
      state->active = TRUE;
    }
    DWORD oldProtect = 0;
    const BOOL granted =
        VirtualProtect(reinterpret_cast<void*>(page), kPageSize,
                       PAGE_EXECUTE_READWRITE, &oldProtect);
    const bool queued =
        granted && QueuePendingPage(state, page, oldProtect);
    if (!queued) {
      if (granted) {
        DWORD ignored = 0;
        VirtualProtect(reinterpret_cast<void*>(page), kPageSize, oldProtect,
                       &ignored);
      }
      if (firstPageForInstruction) state->active = FALSE;
      original(record, context);
      return;
    }
    CONTEXT resume = *context;
    resume.ContextFlags = CONTEXT_ALL;
    resume.EFlags |= 0x100ull;
    g_ntContinue(&resume, FALSE);
    return;
  }

  original(record, context);
}

bool PrepareGeometry() noexcept {
  const host::HostBuild* build = g_build.load(std::memory_order_acquire);
  if (!build) return false;
  const HMODULE image = GetModuleHandleW(nullptr);
  if (client::identify(image) != build->host) return false;
  const HMODULE loader = GetModuleHandleW(build->loader.module);
  if (client::identify(loader) != build->loader.identity) return false;
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  g_imageBase = reinterpret_cast<uintptr_t>(image);
  g_loaderBase = reinterpret_cast<uintptr_t>(loader);
  g_ntdllBase = reinterpret_cast<uintptr_t>(ntdll);
  g_imageSize = ReadImageSize(g_imageBase);
  g_loaderSize = ReadImageSize(g_loaderBase);
  g_ntdllSize = ReadImageSize(g_ntdllBase);
  g_ntContinue = reinterpret_cast<NtContinueFn>(
      GetProcAddress(ntdll, "NtContinue"));
  return g_imageSize && g_loaderSize && g_ntdllSize && g_ntContinue &&
         ReadExecutableSections(g_imageBase, g_imageSize) &&
         LocateExceptionSlot();
}

bool ReadExceptionSlot(PVOID* value) noexcept {
  return g_slotAddress &&
         SafeRead(reinterpret_cast<const void*>(g_slotAddress), value,
                  sizeof(*value));
}

DWORD WINAPI Worker(void*) {
  while (!PrepareGeometry() &&
         WaitForSingleObject(g_stopEvent, 10) == WAIT_TIMEOUT) {
  }
  if (WaitForSingleObject(g_stopEvent, 0) != WAIT_TIMEOUT)
    return 0;

  PVOID current = nullptr;
  while (WaitForSingleObject(g_stopEvent, 2) == WAIT_TIMEOUT) {
    if (ReadExceptionSlot(&current) && current) break;
  }
  if (!current ||
      WaitForSingleObject(g_stopEvent, 0) != WAIT_TIMEOUT)
    return 0;
  if (current != reinterpret_cast<PVOID>(ExceptionBridge)) {
    g_originalSlot.store(current, std::memory_order_release);
    if (!WriteExceptionSlot(reinterpret_cast<PVOID>(ExceptionBridge)))
      return 1;
  }
  if (!InstallProtectionBridge()) return 1;

  while (WaitForSingleObject(g_stopEvent, 20) == WAIT_TIMEOUT) {
    PVOID observed = nullptr;
    if (!ReadExceptionSlot(&observed) || !observed ||
        observed == reinterpret_cast<PVOID>(ExceptionBridge))
      continue;
    g_originalSlot.store(observed, std::memory_order_release);
    WriteExceptionSlot(reinterpret_cast<PVOID>(ExceptionBridge));
  }
  return 0;
}

}  // namespace

#endif

bool PrepareDeferredCodePages(const host::HostBuild& build) noexcept {
#ifdef _M_X64
  bool expected = false;
  if (!g_started.compare_exchange_strong(
          expected, true, std::memory_order_acq_rel))
    return true;
  g_build.store(&build, std::memory_order_release);
  g_pendingWriteTls = TlsAlloc();
  g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  if (g_pendingWriteTls == TLS_OUT_OF_INDEXES || !g_stopEvent) {
    if (g_stopEvent) CloseHandle(g_stopEvent);
    g_stopEvent = nullptr;
    if (g_pendingWriteTls != TLS_OUT_OF_INDEXES) TlsFree(g_pendingWriteTls);
    g_pendingWriteTls = TLS_OUT_OF_INDEXES;
    g_build.store(nullptr, std::memory_order_release);
    g_started.store(false, std::memory_order_release);
    return false;
  }
  g_workerThread =
      CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
  if (!g_workerThread) {
    CloseHandle(g_stopEvent);
    g_stopEvent = nullptr;
    TlsFree(g_pendingWriteTls);
    g_pendingWriteTls = TLS_OUT_OF_INDEXES;
    g_build.store(nullptr, std::memory_order_release);
    g_started.store(false, std::memory_order_release);
    return false;
  }
  return true;
#else
  (void)build;
  return false;
#endif
}

void AbandonDeferredCodePages() noexcept {
#ifdef _M_X64
  if (!g_started.load(std::memory_order_acquire)) return;
  if (g_stopEvent) SetEvent(g_stopEvent);
  if (g_workerThread) {
    WaitForSingleObject(g_workerThread, INFINITE);
    CloseHandle(g_workerThread);
    g_workerThread = nullptr;
  }
  RemoveProtectionBridge();
  PVOID current = nullptr;
  if (ReadExceptionSlot(&current) &&
      current == reinterpret_cast<PVOID>(ExceptionBridge)) {
    const ExceptionSlotFn original = OriginalSlot();
    if (original) WriteExceptionSlot(reinterpret_cast<PVOID>(original));
  }
  if (g_stopEvent) {
    CloseHandle(g_stopEvent);
    g_stopEvent = nullptr;
  }
  if (g_pendingWriteTls != TLS_OUT_OF_INDEXES) {
    TlsFree(g_pendingWriteTls);
    g_pendingWriteTls = TLS_OUT_OF_INDEXES;
  }
  g_executableSections.clear();
  g_build.store(nullptr, std::memory_order_release);
  g_started.store(false, std::memory_order_release);
#endif
}
