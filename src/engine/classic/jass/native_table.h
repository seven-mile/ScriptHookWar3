#pragma once
#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/memory.h"

// 1.20e
/* internal call stack construction information storage
grammar:
Hxxx; -> handle   7
B     -> boolean  8
C     -> code     3
R     -> real     5
S     -> string   6
I     -> integer  4
V     -> void     0

function_name1 [function_names...] ( [argument_type_list] ) return_type ;
(align 4 bytes using spaces)
*/

// A borrowed view of the common fields. No assumption about node header or tail.
struct NativeView {
  const char* fnName{};
  PROC* target{};
  UINT32 argCount{};
  const char* protoStr{};
  PROC address() const { return target ? *target : nullptr; }
  explicit operator bool() const { return address() && fnName && protoStr; }
};

inline NativeView NativeAt(size_t node, const JassLayout& layout) {
  if (!node) return {};
  const auto p = node + layout.nativeName;
  return {MemRead<const char*>(p), reinterpret_cast<PROC*>(p + sizeof(size_t)),
          MemRead<UINT32>(p + 2 * sizeof(size_t)), MemRead<const char*>(p + 3 * sizeof(size_t))};
}

NativeView GetNativeFuncNode(const char* name);
