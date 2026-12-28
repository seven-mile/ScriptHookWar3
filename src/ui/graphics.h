#pragma once
#include "pch.h"
#include <unknwn.h>

struct ImDrawData;
namespace ui {
  struct Graphics {
    HWND (*window)(void* device);
    SIZE (*target)(void* device);
    bool (*draw)(void* device, SIZE pixels, ImDrawData*);
  };
#ifndef _M_X64
  extern const Graphics direct3D8;
#endif
  extern const Graphics direct3D9;
}
