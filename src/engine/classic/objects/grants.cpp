#include "pch.h"
#include "engine/classic/inventory.h"
#include "engine/classic/objects/objects.h"
#include <detours/detours.h>

namespace classic {
#ifndef _M_X64
  namespace {
    using Create = size_t(__thiscall*)(size_t, size_t, size_t);
    using Load = size_t(__thiscall*)(size_t, size_t);
    using Text = const char*(__thiscall*)(size_t);
    Create create;
    Load load;
    Text text;
    void *wear, *resume;

    size_t __fastcall created(size_t item, size_t, size_t arg, size_t data) {
      auto result = create(item, arg, data);
      trackItem(item);
      return result;
    }

    size_t __fastcall loaded(size_t item, size_t, size_t stream) {
      auto result = load(item, stream);
      trackItem(item);
      return result;
    }

    const char* __fastcall declarations(size_t string, size_t item) {
      if (auto list = privateGrantList(item)) return list;
      return text(string);
    }

    // Replace just the text call in the wear loop. ECX is the public
    // string and EDI is CItem on all four legacy builds. The caller
    // continues to parse, allocate, link and apply each ability.
    __declspec(naked) void wearText() {
      __asm {
        mov edx, edi
        call declarations
        jmp dword ptr [resume]
      }
    }
  }
#endif

  bool attachGrants(size_t base, const GameBuild& build) {
    const auto& abi = build.inventory;
    if (abi.declaredId) return true;
#ifdef _M_X64
    return false;
#else
    if (!abi.createItem || !abi.loadItem || !abi.wearText) return false;
    auto call = base + abi.wearText;
    if (MemRead<BYTE>(call) != 0xe8 || MemRead<uint16_t>(call - 2) != 0xc88b ||
        MemRead<BYTE>(call + 5) != 0x33) return false;
    create = Create(base + abi.createItem);
    load = Load(base + abi.loadItem);
    wear = reinterpret_cast<void*>(call);
    resume = reinterpret_cast<void*>(call + 5);
    text = Text(call + 5 + MemRead<int>(call + 1));
    return DetourAttach(reinterpret_cast<void**>(&create), PVOID(created)) == NO_ERROR &&
           DetourAttach(reinterpret_cast<void**>(&load), PVOID(loaded)) == NO_ERROR &&
           DetourAttach(&wear, PVOID(wearText)) == NO_ERROR;
#endif
  }
}
