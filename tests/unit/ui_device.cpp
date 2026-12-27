// Optional desktop test. Does not require a Warcraft install or alter display settings.
#include "ui/graphics.h"
#include "ui/host.h"
#include <imgui.h>
#include <cstdio>
#ifdef TEST_D3D8
#include "ui/d3d8.h"
using Viewport = D3DVIEWPORT8;
using Device = IDirect3DDevice8;
using Surface = IDirect3DSurface8;
const auto& backend = ui::direct3D8;
#else
#include <d3d9.h>
using Viewport = D3DVIEWPORT9;
using Device = IDirect3DDevice9;
using Surface = IDirect3DSurface9;
const auto& backend = ui::direct3D9;
#endif

void render(const ui::Graphics& backend, void* device, IUnknown* atlas, int width) {
  auto& io = ImGui::GetIO();
  io.DisplaySize = ImVec2(float(width), 240);
  io.AddMousePosEvent(145, 110);
  io.MouseDrawCursor = true;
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
  // Cursor appears in the foreground list outside the clipped red rectangle.
  bool cursor = false;
  for (int y = 110; y < 142; ++y) {
    auto* row = reinterpret_cast<const DWORD*>(static_cast<char*>(bits.pBits) + y * bits.Pitch);
    for (int x = 145; x < 177; ++x) cursor |= (row[x] & 0xffffff) == 0xffffff;
  }
  assert(cursor);
}

void verify(Device* d, const ui::Graphics& backend, IUnknown* atlas, UINT width) {
  Viewport original{11, 6, width - 55, 207, .25f, .75f};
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
  Viewport view{};
  assert(SUCCEEDED(d->GetViewport(&view)) && !memcmp(&view, &original, sizeof(view)));
  for (auto state : {D3DTS_WORLD, D3DTS_VIEW, D3DTS_PROJECTION}) {
    D3DMATRIX restored{};
    matrix._41 = float(state);
    assert(SUCCEEDED(d->GetTransform(state, &restored)) && !memcmp(&restored, &matrix, sizeof(matrix)));
  }
}

void test(HWND window) {
#ifdef TEST_D3D8
  HMODULE dll = LoadLibraryExW(L"d3d8.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  assert(dll);
  auto create = reinterpret_cast<decltype(&Direct3DCreate8)>(GetProcAddress(dll, "Direct3DCreate8"));
  assert(create);
  auto* api = create(D3D_SDK_VERSION);
#else
  auto* api = Direct3DCreate9(D3D_SDK_VERSION);
#endif
  assert(api);
  D3DPRESENT_PARAMETERS params{};
  params.Windowed = TRUE;
  params.SwapEffect = D3DSWAPEFFECT_DISCARD;
  params.BackBufferFormat = D3DFMT_X8R8G8B8;
  params.BackBufferWidth = 320;
  params.BackBufferHeight = 240;
  params.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
  params.hDeviceWindow = window;
  Device* d{};
  assert(SUCCEEDED(api->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &params, &d)));
  auto* atlas = backend.upload(d);
  assert(atlas);
  for (UINT w : {320, 400, 320}) {
    params.BackBufferWidth = w;
    assert(SUCCEEDED(d->Reset(&params)) && backend.window(d) == window);
    assert(SUCCEEDED(d->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.f, 0)));
    assert(SUCCEEDED(d->BeginScene()));
    verify(d, backend, atlas, w);
    assert(SUCCEEDED(d->EndScene()));
    Surface* back{};
#ifdef TEST_D3D8
    assert(SUCCEEDED(d->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back)));
#else
    assert(SUCCEEDED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)));
#endif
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
#ifdef TEST_D3D8
  FreeLibrary(dll);
#endif
  std::puts("Reset, viewport and matrix restore, clipped pixels and release passed");
}

int main() {
  HWND window = CreateWindowExW(0, L"STATIC", L"UI test", WS_POPUP, 0, 0, 400, 240, nullptr, nullptr, nullptr, nullptr);
  assert(window);
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  test(window);
  ImGui::DestroyContext();
  DestroyWindow(window);
}
