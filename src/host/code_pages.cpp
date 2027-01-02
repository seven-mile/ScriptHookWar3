#include "pch.h"
#include "host/code_pages.h"
#include "host/materialize_code.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <type_traits>

#ifdef _M_X64

namespace {

constexpr SIZE_T kPageSize = 0x1000;
constexpr SIZE_T kMaxExecutableSections = 32;

struct ExecutableSection {
  uintptr_t base{};
  SIZE_T size{};
};

using ExceptionSlotFn = void(NTAPI*)(PEXCEPTION_RECORD, PCONTEXT);
using NtContinueFn = LONG(NTAPI*)(PCONTEXT, BOOLEAN);

enum class State : std::uint32_t {
  Idle,
  Preparing,
  Active,
  Failed,
  Stopped,
};

class DeferredCodeMaterializer final {
public:
  bool Start(const host::HostBuild& build) noexcept;
  bool Materialize(const void* address, SIZE_T size) noexcept;
  void Stop() noexcept;
  void HandleException(PEXCEPTION_RECORD record, PCONTEXT context) noexcept;

private:
  static DWORD WINAPI WorkerEntry(void* parameter) noexcept;
  DWORD Worker() noexcept;
  bool PrepareGeometry() noexcept;
  bool TouchPage(uintptr_t page) noexcept;

  std::atomic<State> state_{State::Idle};
  std::atomic<const host::HostBuild*> build_{};
  HANDLE stopEvent_{};
  HANDLE workerThread_{};

  uintptr_t imageBase_{};
  SIZE_T imageSize_{};
  uintptr_t loaderBase_{};
  SIZE_T loaderSize_{};
  uintptr_t ntdllBase_{};
  SIZE_T ntdllSize_{};
  uintptr_t slotAddress_{};
  std::atomic<PVOID> originalSlot_{};
  NtContinueFn ntContinue_{};
  ExecutableSection executableSections_[kMaxExecutableSections]{};
  SIZE_T executableSectionCount_{};
};

static_assert(std::is_trivially_destructible_v<DeferredCodeMaterializer>);

DeferredCodeMaterializer g_materializer;

void NTAPI ExceptionBridge(PEXCEPTION_RECORD record,
                           PCONTEXT context) noexcept {
  g_materializer.HandleException(record, context);
}

bool SafeRead(const void* source, void* destination, SIZE_T size) noexcept {
  SIZE_T copied = 0;
  return ReadProcessMemory(GetCurrentProcess(), source, destination, size,
                           &copied) != FALSE &&
         copied == size;
}

bool QueryProtection(uintptr_t address, DWORD* protection) noexcept {
  MEMORY_BASIC_INFORMATION information{};
  if (!VirtualQuery(reinterpret_cast<LPCVOID>(address), &information,
                    sizeof(information)))
    return false;
  if (protection) *protection = information.Protect;
  return true;
}

bool ContainsAddress(uintptr_t base, SIZE_T size, uintptr_t address) noexcept {
  return base && size && address >= base && address - base < size;
}

bool IsReadableProtection(DWORD protection) noexcept {
  return (protection &
          (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
           PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
           PAGE_EXECUTE_WRITECOPY)) != 0;
}

bool ReadImage(uintptr_t base, SIZE_T* imageSize,
               ExecutableSection* executableSections,
               SIZE_T executableSectionCapacity,
               SIZE_T* executableSectionCount) noexcept {
  if (!base || !imageSize) return false;
  IMAGE_DOS_HEADER dos{};
  if (!SafeRead(reinterpret_cast<const void*>(base), &dos, sizeof(dos)) ||
      dos.e_magic != IMAGE_DOS_SIGNATURE ||
      dos.e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)))
    return false;
  IMAGE_NT_HEADERS64 nt{};
  if (!SafeRead(reinterpret_cast<const void*>(base + dos.e_lfanew), &nt,
                sizeof(nt)) ||
      nt.Signature != IMAGE_NT_SIGNATURE ||
      nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
    return false;
  const SIZE_T mappedSize = nt.OptionalHeader.SizeOfImage;
  if (!mappedSize) return false;
  *imageSize = mappedSize;
  if (!executableSections) return true;
  if (!executableSectionCount || !executableSectionCapacity ||
      nt.FileHeader.NumberOfSections == 0)
    return false;
  *executableSectionCount = 0;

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
    if (!SafeRead(
            reinterpret_cast<const void*>(
                table + index * sizeof(IMAGE_SECTION_HEADER)),
            &section, sizeof(section)))
      return false;
    if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
    SIZE_T size = section.Misc.VirtualSize
                      ? section.Misc.VirtualSize
                      : section.SizeOfRawData;
    if (section.VirtualAddress >= mappedSize) return false;
    const SIZE_T available =
        mappedSize - static_cast<SIZE_T>(section.VirtualAddress);
    if (size > available) size = available;
    if (!size) continue;
    if (count == executableSectionCapacity) return false;
    executableSections[count++] = {base + section.VirtualAddress, size};
  }
  *executableSectionCount = count;
  return count != 0;
}

bool LocateExceptionSlot(uintptr_t ntdllBase, SIZE_T ntdllSize,
                         uintptr_t* slotAddress) noexcept {
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  const uintptr_t dispatcher = reinterpret_cast<uintptr_t>(
      GetProcAddress(ntdll, "KiUserExceptionDispatcher"));
  if (!slotAddress ||
      !ContainsAddress(ntdllBase, ntdllSize, dispatcher))
    return false;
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
    if (!ContainsAddress(ntdllBase, ntdllSize, candidate) ||
        ntdllSize - (candidate - ntdllBase) < sizeof(PVOID))
      continue;
    *slotAddress = candidate;
    return true;
  }
  return false;
}

bool ContainsExecutableAddress(
    const ExecutableSection* sections, SIZE_T count,
    uintptr_t address) noexcept {
  for (SIZE_T index = 0; index < count; ++index) {
    if (ContainsAddress(sections[index].base, sections[index].size, address))
      return true;
  }
  return false;
}

bool WriteExceptionSlot(uintptr_t slotAddress, PVOID value) noexcept {
  DWORD oldProtection = 0;
  if (!VirtualProtect(reinterpret_cast<LPVOID>(slotAddress),
                      sizeof(PVOID), PAGE_READWRITE, &oldProtection))
    return false;
  InterlockedExchangePointer(
      reinterpret_cast<PVOID volatile*>(slotAddress), value);
  DWORD ignored = 0;
  return VirtualProtect(reinterpret_cast<LPVOID>(slotAddress),
                        sizeof(PVOID), oldProtection, &ignored) != FALSE;
}

bool ReadExceptionSlot(uintptr_t slotAddress, PVOID* value) noexcept {
  return slotAddress &&
         SafeRead(reinterpret_cast<const void*>(slotAddress), value,
                  sizeof(*value));
}

}  // namespace

bool DeferredCodeMaterializer::Start(
    const host::HostBuild& build) noexcept {
  State expected = State::Idle;
  if (!state_.compare_exchange_strong(expected, State::Preparing,
                                      std::memory_order_acq_rel))
    return expected == State::Preparing || expected == State::Active;

  build_.store(&build, std::memory_order_release);
  stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  if (!stopEvent_) {
    state_.store(State::Failed, std::memory_order_release);
    return false;
  }
  workerThread_ =
      CreateThread(nullptr, 0, WorkerEntry, this, 0, nullptr);
  if (!workerThread_) {
    CloseHandle(stopEvent_);
    stopEvent_ = nullptr;
    state_.store(State::Failed, std::memory_order_release);
    return false;
  }
  return true;
}

DWORD WINAPI DeferredCodeMaterializer::WorkerEntry(
    void* parameter) noexcept {
  return static_cast<DeferredCodeMaterializer*>(parameter)->Worker();
}

bool DeferredCodeMaterializer::PrepareGeometry() noexcept {
  const host::HostBuild* build = build_.load(std::memory_order_acquire);
  if (!build) return false;
  const HMODULE image = GetModuleHandleW(nullptr);
  if (client::identify(image) != build->host) return false;
  const HMODULE loader = GetModuleHandleW(build->loader.module);
  if (client::identify(loader) != build->loader.identity) return false;
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  if (!image || !loader || !ntdll) return false;

  imageBase_ = reinterpret_cast<uintptr_t>(image);
  loaderBase_ = reinterpret_cast<uintptr_t>(loader);
  ntdllBase_ = reinterpret_cast<uintptr_t>(ntdll);
  ntContinue_ = reinterpret_cast<NtContinueFn>(
      GetProcAddress(ntdll, "NtContinue"));
  return ntContinue_ &&
         ReadImage(imageBase_, &imageSize_, executableSections_,
                   kMaxExecutableSections, &executableSectionCount_) &&
         ReadImage(loaderBase_, &loaderSize_, nullptr, 0, nullptr) &&
         ReadImage(ntdllBase_, &ntdllSize_, nullptr, 0, nullptr) &&
         LocateExceptionSlot(ntdllBase_, ntdllSize_, &slotAddress_);
}

DWORD DeferredCodeMaterializer::Worker() noexcept {
  while (!PrepareGeometry()) {
    if (WaitForSingleObject(stopEvent_, 10) != WAIT_TIMEOUT) return 0;
  }

  PVOID current = nullptr;
  while (WaitForSingleObject(stopEvent_, 2) == WAIT_TIMEOUT) {
    if (ReadExceptionSlot(slotAddress_, &current) && current) break;
  }
  if (!current || WaitForSingleObject(stopEvent_, 0) != WAIT_TIMEOUT)
    return 0;

  originalSlot_.store(current, std::memory_order_release);
  if (!WriteExceptionSlot(slotAddress_,
                          reinterpret_cast<PVOID>(ExceptionBridge))) {
    state_.store(State::Failed, std::memory_order_release);
    return 1;
  }
  state_.store(State::Active, std::memory_order_release);

  while (WaitForSingleObject(stopEvent_, 20) == WAIT_TIMEOUT) {
    PVOID observed = nullptr;
    if (!ReadExceptionSlot(slotAddress_, &observed) || !observed ||
        observed == reinterpret_cast<PVOID>(ExceptionBridge))
      continue;
    originalSlot_.store(observed, std::memory_order_release);
    WriteExceptionSlot(slotAddress_,
                       reinterpret_cast<PVOID>(ExceptionBridge));
  }
  return 0;
}

bool DeferredCodeMaterializer::TouchPage(uintptr_t page) noexcept {
  bool touched = false;
  __try {
    volatile BYTE byte = *reinterpret_cast<volatile BYTE*>(page);
    (void)byte;
    touched = true;
  } __except (EXCEPTION_EXECUTE_HANDLER) {
  }
  return touched;
}

bool DeferredCodeMaterializer::Materialize(
    const void* address, SIZE_T size) noexcept {
  const State state = state_.load(std::memory_order_acquire);
  if (state == State::Idle) return true;
  if (state != State::Active) return false;
  if (!address || !size) return true;

  const uintptr_t firstAddress = reinterpret_cast<uintptr_t>(address);
  if (size - 1 > UINTPTR_MAX - firstAddress) return false;
  const uintptr_t first =
      firstAddress & ~(static_cast<uintptr_t>(kPageSize) - 1);
  const uintptr_t last =
      (firstAddress + size - 1) & ~(static_cast<uintptr_t>(kPageSize) - 1);
  for (uintptr_t page = first;; page += kPageSize) {
    if (ContainsExecutableAddress(executableSections_,
                                  executableSectionCount_, page)) {
      DWORD protection = 0;
      if (!QueryProtection(page, &protection) ||
          (protection & PAGE_GUARD))
        return false;
      if (!IsReadableProtection(protection)) {
        if (!TouchPage(page)) return false;
        if (!QueryProtection(page, &protection) ||
            (protection & PAGE_GUARD) ||
            !IsReadableProtection(protection))
          return false;
      }
    }
    if (page == last) break;
  }
  return true;
}

void DeferredCodeMaterializer::HandleException(
    PEXCEPTION_RECORD record, PCONTEXT context) noexcept {
  const ExceptionSlotFn original = reinterpret_cast<ExceptionSlotFn>(
      originalSlot_.load(std::memory_order_acquire));
  if (!record || !context || !original || original == ExceptionBridge ||
      record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
      record->NumberParameters < 2 ||
      record->ExceptionInformation[0] != 0) {
    if (original) original(record, context);
    return;
  }

  const uintptr_t faultAddress =
      static_cast<uintptr_t>(record->ExceptionInformation[1]);
  const uintptr_t instructionAddress =
      static_cast<uintptr_t>(context->Rip);
  if (!ContainsExecutableAddress(executableSections_, executableSectionCount_,
                                 faultAddress) ||
      ContainsAddress(imageBase_, imageSize_, instructionAddress) ||
      ContainsAddress(loaderBase_, loaderSize_, instructionAddress)) {
    original(record, context);
    return;
  }

  const uintptr_t page =
      faultAddress & ~(static_cast<uintptr_t>(kPageSize) - 1);
  DWORD protection = 0;
  if (!QueryProtection(page, &protection) ||
      (protection & PAGE_GUARD) || IsReadableProtection(protection)) {
    original(record, context);
    return;
  }

  EXCEPTION_RECORD preparation = *record;
  preparation.ExceptionInformation[0] = 8;
  original(&preparation, context);
  if (!QueryProtection(page, &protection) ||
      (protection & PAGE_GUARD) || !IsReadableProtection(protection)) {
    original(record, context);
    return;
  }

  if (ntContinue_(context, FALSE) != 0) original(record, context);
}

void DeferredCodeMaterializer::Stop() noexcept {
  const State state = state_.load(std::memory_order_acquire);
  if (state == State::Idle) return;
  state_.store(State::Stopped, std::memory_order_release);
  if (stopEvent_) SetEvent(stopEvent_);
  if (workerThread_) {
    WaitForSingleObject(workerThread_, INFINITE);
    CloseHandle(workerThread_);
    workerThread_ = nullptr;
  }
  PVOID current = nullptr;
  if (ReadExceptionSlot(slotAddress_, &current) &&
      current == reinterpret_cast<PVOID>(ExceptionBridge)) {
    const PVOID original = originalSlot_.load(std::memory_order_acquire);
    if (original) WriteExceptionSlot(slotAddress_, original);
  }
  if (stopEvent_) {
    CloseHandle(stopEvent_);
    stopEvent_ = nullptr;
  }
}

#endif

namespace host {

bool PrepareDeferredCodePages(const HostBuild& build) noexcept {
#ifdef _M_X64
  return g_materializer.Start(build);
#else
  (void)build;
  return false;
#endif
}

void AbandonDeferredCodePages() noexcept {
#ifdef _M_X64
  g_materializer.Stop();
#endif
}

bool MaterializeCode(const void* address, std::size_t size) noexcept {
#ifdef _M_X64
  return g_materializer.Materialize(address, size);
#else
  (void)address;
  (void)size;
  return true;
#endif
}

}  // namespace host
