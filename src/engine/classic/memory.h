#pragma once
#include "engine/classic/jass/handles.h"

// Most helper functions from https://github.com/cleolibrary/CLEO4/blob/master/source/Mem.h
// Thanks CLEO4 library repo!

// a pointer automatically convertible to integral types
union MemPtr
{
  size_t address;
  void* pointer;
  HObject handle;

  inline constexpr MemPtr(std::nullptr_t) : pointer(nullptr) { }
  inline constexpr MemPtr(void* p) : pointer(p) { }
  inline constexpr MemPtr(size_t a) : address(a) { }
  inline constexpr MemPtr(const HObject &o) : handle(o) { }
  inline constexpr operator void* () { return pointer; }
  inline constexpr operator size_t() { return address; }
  inline constexpr operator HObject() { return handle; }

  // conversion to/from any-type pointer
  template<typename T>
  inline constexpr MemPtr(T* p) : pointer(p) {}
  template<typename T>
  inline constexpr operator T* () { return reinterpret_cast<T*>(pointer); }
  template<typename T>
  inline constexpr MemPtr& operator=(const T* p) { this->pointer = const_cast<T*>(p); return *this; }
};

static_assert(sizeof(MemPtr) == sizeof(void*));

template<typename T, typename U>
inline void MemWrite(U p, const T v) { *(T*)p = v; }
template<typename T = size_t, typename U>
inline T MemRead(U p) { return *(T*)p; }
// Read and convert a relative offset to full
template<typename T, typename U>
inline T MemReadOffsetPtr(U p)
{
  return (T)((size_t)p + 4 + MemRead<int32_t>(p));
}
