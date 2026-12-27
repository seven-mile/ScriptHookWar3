// Optional desktop test. Does not require a Warcraft install or alter display settings.
#include "ui/graphics.h"
#include "ui/host.h"
#include <d3d9.h>
#include <imgui.h>
#include <cstdio>
#ifndef _M_X64
#include "ui/d3d8.h"
#endif

void render(const ui::Graphics& backend, void* device, IUnknown* atlas, int width) {
  auto& io = ImGui::GetIO();
  io.DisplaySize = ImVec2(float(width), 240);
  ImGui::NewFrame();
  auto* list = ImGui::GetForegroundDrawList();
  list->PushClipRect({20,20}, {80,80});
  list->AddRectFilled({10,10}, {100,100}, IM_COL32(255,0,0,255));
  list->PopClipRect();
  ImGui::Render();
  assert(backend.draw(device, atlas, ImGui::GetDrawData()));
}

void check(const D3DLOCKED_RECT& bits) {
  auto pixel = [&](int x) {
    return reinterpret_cast<const DWORD*>(static_cast<char*>(bits.pBits)+40*bits.Pitch)[x] & 0xffffff;
  };
  assert(pixel(40) == 0xff0000 && pixel(19) == 0 && pixel(80) == 0);
}

template<class Device> void verify(Device* d, const ui::Graphics& backend, IUnknown* atlas, UINT width) {
  D3DVIEWPORT9 original{11, 6, width - 55, 207, .25f, .75f};
  assert(SUCCEEDED(d->SetViewport(&original)));
  D3DMATRIX matrix{};
  matrix._11 = 1.f;
  matrix._22 = 2.f;
  matrix._33 = 3.f;
  matrix._44 = 1.f;
  for (auto state : {D3DTS_WORLD, D3DTS_VIEW, D3DTS_PROJECTION}) {
    matrix._41 = float(state);
    assert(SUCCEEDED(d->SetTransform(state, &matrix)));
  }
  render(backend, d, atlas, width);
  D3DVIEWPORT9 view{};
  assert(SUCCEEDED(d->GetViewport(&view)) && !memcmp(&view, &original, sizeof(view)));
  for (auto state : {D3DTS_WORLD, D3DTS_VIEW, D3DTS_PROJECTION}) {
    D3DMATRIX restored{};
    matrix._41 = float(state);
    assert(SUCCEEDED(d->GetTransform(state, &restored)) && !memcmp(&restored, &matrix, sizeof(matrix)));
  }
}

void test9(HWND window) {
  auto* api = Direct3DCreate9(D3D_SDK_VERSION);
  assert(api);
  D3DPRESENT_PARAMETERS params{};
  params.Windowed = TRUE;
  params.SwapEffect = D3DSWAPEFFECT_DISCARD;
  params.BackBufferFormat = D3DFMT_X8R8G8B8;
  params.BackBufferWidth = 320;
  params.BackBufferHeight = 240;
  params.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
  params.hDeviceWindow = window;
  IDirect3DDevice9* d{};
  assert(SUCCEEDED(api->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &params, &d)));
  const auto& backend = ui::direct3D9;
  auto* atlas = backend.upload(d);
  assert(atlas);
  for (UINT w : {320, 400, 320}) {
    params.BackBufferWidth = w;
    assert(SUCCEEDED(d->Reset(&params)) && backend.window(d) == window);
    assert(SUCCEEDED(d->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.f, 0)));
    assert(SUCCEEDED(d->BeginScene()));
    verify(d, backend, atlas, w);
    assert(SUCCEEDED(d->EndScene()));
    IDirect3DSurface9* back{};
    assert(SUCCEEDED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)));
    D3DLOCKED_RECT bits{};
    assert(SUCCEEDED(back->LockRect(&bits, nullptr, D3DLOCK_READONLY)));
    check(bits);
    back->UnlockRect();
    back->Release();
  }
  atlas->Release();
  ImGui::DestroyContext();
  ui::start();
  ui::submit(backend, d);
  ui::update([] {
    ui::stop(); // Synchronous session reset while the UI frame is open.
    assert(ImGui::GetCurrentContext());
  });
  assert(!ImGui::GetCurrentContext());
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  assert(d->Release() == 0);
  api->Release();
  std::puts("D3D9 reset, viewport and matrix restore, clipped pixels and release passed");
}

#ifndef _M_X64
void test8(HWND window) {
  using namespace ui::d3d8;
  HMODULE dll = LoadLibraryExW(L"d3d8.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  assert(dll);
  auto create = reinterpret_cast<Interface* (WINAPI*)(UINT)>(GetProcAddress(dll, "Direct3DCreate8"));
  assert(create);
  auto* api = create(220);
  assert(api);
  // D3DPRESENT_PARAMETERS8 has no MultiSampleQuality.
  struct Params {
    UINT width, height;
    D3DFORMAT format;
    UINT buffers;
    D3DMULTISAMPLE_TYPE samples;
    D3DSWAPEFFECT swap;
    HWND window;
    BOOL windowed, depth;
    D3DFORMAT depthFormat;
    DWORD flags, refresh, interval;
  } params{320, 240, D3DFMT_X8R8G8B8, 1, D3DMULTISAMPLE_NONE, D3DSWAPEFFECT_DISCARD,
           window, TRUE, FALSE, D3DFMT_UNKNOWN, D3DPRESENTFLAG_LOCKABLE_BACKBUFFER};
  Device* d{};
  assert(SUCCEEDED(api->call<15>(0, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &params, &d)));
  const auto& backend = ui::direct3D8;
  auto* atlas = backend.upload(d);
  assert(atlas);
  for (UINT w : {320, 400, 320}) {
    params.width = w;
    assert(SUCCEEDED(d->call<14>(&params)) && backend.window(d) == window);
    assert(SUCCEEDED(d->call<36>(0, nullptr, D3DCLEAR_TARGET, 0, 1.f, 0)));
    assert(SUCCEEDED(d->call<34>()));
    verify(d, backend, atlas, w);
    assert(SUCCEEDED(d->call<35>()));
    Interface* back{};
    assert(SUCCEEDED(d->call<16>(0, D3DBACKBUFFER_TYPE_MONO, &back)));
    D3DLOCKED_RECT bits{};
    assert(SUCCEEDED(back->call<9>(&bits, nullptr, D3DLOCK_READONLY)));
    check(bits);
    back->call<10>();
    back->Release();
  }
  atlas->Release();
  assert(d->Release() == 0);
  api->Release();
  FreeLibrary(dll);
  std::puts("D3D8 reset, viewport and matrix restore, clipped pixels and release passed");
}
#endif

int main() {
  HWND window = CreateWindowExW(0, L"STATIC", L"UI test", WS_POPUP, 0, 0, 400, 240, nullptr, nullptr, nullptr, nullptr);
  assert(window);
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  test9(window);
#ifndef _M_X64
  test8(window);
#endif
  ImGui::DestroyContext();
  DestroyWindow(window);
}
