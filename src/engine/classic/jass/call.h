#pragma once
#include "pch.h"
#include "engine/classic/build.h"
#include "engine/classic/jass/handles.h"
#include "engine/classic/jass/native_table.h"
#include "engine/classic/jass/string.h"
#include "engine/classic/jass/callback.h"
#include <bit>
#include <array>
#include <cstring>

// Classic native calls use one pointer-sized argument slot followed by the
// native name. Reals are indirect on input and returned as bits in EAX.
struct NativeArg {
  JassStringArg string;
  float real;

  size_t Real(float value) {
    real = value;
    return reinterpret_cast<size_t>(&real);
  }

  template<class T> size_t Pack(const T& value) {
    // nullptr also converts to const char*. A null handle must stay a zero word.
    if constexpr (std::is_null_pointer_v<T>) return 0;
    else if constexpr (std::is_same_v<T, std::string>) return string.Bind(value.c_str());
    else if constexpr (simple_string<T>) return string.Bind(value);
    else if constexpr (std::is_floating_point_v<T>) return Real(static_cast<float>(value));
    else if constexpr (std::is_same_v<T, HObject>) return reinterpret_cast<size_t>(value);
    else if constexpr (std::is_invocable_v<T>) return reinterpret_cast<size_t>(CreateJassCallback(value));
    else return static_cast<size_t>(value);
  }
};

#ifdef _M_X64
// All visible JASS arguments are integer/pointer-class, including R (float*).
// Generate fixed arities so MSVC supplies shadow space and stack alignment.
template<size_t... I>
inline uint32_t InvokeWords(PROC target, const size_t* words, std::index_sequence<I...>) {
  using Fn = uint32_t(*)(decltype((void)I, size_t{})...);
  return reinterpret_cast<Fn>(target)(words[I]...);
}

template<size_t... N>
constexpr auto WordCalls(std::index_sequence<N...>) {
  using Thunk = uint32_t(*)(PROC, const size_t*);
  return std::array<Thunk, sizeof...(N)>{+[](PROC target, const size_t* words) {
    return InvokeWords(target, words, std::make_index_sequence<N>{});
  }...};
}
inline uint32_t InvokeNative(PROC target, const size_t* words, size_t count) {
  static constexpr auto calls = WordCalls(std::make_index_sequence<66>{});
  return count < calls.size() ? calls[count](target, words) : 0;
}
#else
__declspec(noinline) inline size_t InvokeNative(PROC target, const size_t* words, size_t count) {
  size_t result;
  const size_t bytes = count * sizeof(size_t);
  __asm {
    mov ecx, count
    test ecx, ecx
    jz invoke_target
    mov edx, words
  push_word:
    dec ecx
    push dword ptr [edx + ecx * 4]
    test ecx, ecx
    jnz push_word
  invoke_target:
    call target
    add esp, bytes
    mov result, eax
  }
  return result;
}

#endif

// Only a native S return needs the producing VM. Keep the observation scoped
// to that invocation, including when a native re-enters another mod.
struct StringResult {
  inline static thread_local StringResult* current{};
  StringResult* outer{};
  size_t index{}, vm{};
  static void Record(size_t id, size_t owner) {
    if (current) {
      current->index = id;
      current->vm = owner;
    }
  }
  const char* Call(PROC fn, const size_t* args, size_t count) {
    index = vm = 0;
    outer = current;
    current = this;
    const auto result = InvokeNative(fn, args, count);
    current = outer;
    return result && result == index ? ReadJassString(vm, result) : nullptr;
  }
};

inline bool NativeBool(size_t word) {
  return g_build->jass.byteBoolean ? (word & 0xff) != 0 : word != 0;
}

template<typename R, typename... T>
R CallFn(const std::string& name, const T&... args) {
  const auto node = GetNativeFuncNode(name.c_str());
  if (!node || node.argCount != sizeof...(T) || std::string_view(node.protoStr).starts_with("(U")) {
    OutputDebugStringA(("ScriptHookWar3: missing native or wrong arity " + name + "\n").c_str());
    return R{};
  }
  NativeArg storage[sizeof...(T) + 1];
  size_t i = 0;
  const size_t words[] = {storage[i++].Pack(args)..., reinterpret_cast<size_t>(name.c_str())};
  if constexpr (simple_string<R>) {
    const auto text = StringResult{}.Call(node.address(), words, std::size(words));
    if constexpr (std::is_same_v<R, std::string>) return text ? text : "";
    else return text;
  } else {
    auto result = InvokeNative(node.address(), words, std::size(words));
    if constexpr (std::is_floating_point_v<R>) return std::bit_cast<float>(result);
    else if constexpr (std::is_same_v<R, HObject>) return reinterpret_cast<HObject>(static_cast<size_t>(result));
    else if constexpr (!std::is_void_v<R>) {
      if (g_build->jass.byteBoolean) {
        const auto end = std::strchr(node.protoStr, ')');
        if (end && end[1] == 'B') result = NativeBool(result);
      }
      return static_cast<R>(result);
    }
  }
}
