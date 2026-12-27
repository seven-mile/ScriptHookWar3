#pragma once
// Wine SDK flags use its MS ABI long suffix. Compiled only on Win32.
#ifndef __MSABI_LONG
#define __MSABI_LONG(value) value##L
#endif
#include <d3d8.h>
