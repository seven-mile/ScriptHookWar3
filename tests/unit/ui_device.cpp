// Optional desktop test. Does not require a Warcraft install or alter display settings.
#include "ui/graphics.h"
#include "ui/host.h"
#include "ui/frame.h"
#include <imgui.h>
#include <cstdio>
#include <string>
#include <cstdlib>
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

void render(const ui::Graphics& backend, void* device, int width) {
  auto& io = ImGui::GetIO();
  io.DisplaySize = ImVec2(320, 240);
  io.DisplayFramebufferScale = {width / 320.f, 1};
  io.AddMousePosEvent(145, 110);
  io.MouseDrawCursor = true;
  ImGui::NewFrame();
  auto* list = ImGui::GetForegroundDrawList();
  list->PushClipRect({20,20}, {80,80});
  list->AddRectFilled({10,10}, {100,100}, IM_COL32(255,0,0,255));
  list->PopClipRect();
  ImGui::Render();
  assert(backend.draw(device, backend.target(device), ImGui::GetDrawData()));
}

void check(const D3DLOCKED_RECT& bits, UINT width) {
  auto pixel = [&](int x) {
    return reinterpret_cast<const DWORD*>(static_cast<char*>(bits.pBits)+40*bits.Pitch)[x] & 0xffffff;
  };
  const auto left = 20 * width / 320, right = 80 * width / 320;
  assert(pixel(left - 1) == 0 && pixel(left) == 0xff0000);
  assert(pixel(right - 1) == 0xff0000 && pixel(right) == 0);
  // Cursor appears in the foreground list outside the clipped red rectangle.
  bool cursor = false;
  for (int y = 110; y < 142; ++y) {
    auto* row = reinterpret_cast<const DWORD*>(static_cast<char*>(bits.pBits) + y * bits.Pitch);
    for (UINT x = 145 * width / 320; x < 177 * width / 320; ++x) cursor |= (row[x] & 0xffffff) == 0xffffff;
  }
  assert(cursor);
}

void verify(Device* d, const ui::Graphics& backend, UINT width) {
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
  render(backend, d, width);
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
  ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
  for (UINT w : {320, 400, 320}) {
    params.BackBufferWidth = w;
    assert(SUCCEEDED(d->Reset(&params)) && backend.window(d) == window);
    assert(SUCCEEDED(d->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.f, 0)));
    assert(SUCCEEDED(d->BeginScene()));
    auto size = backend.target(d);
    assert(size.cx == LONG(w) && size.cy == 240);
    verify(d, backend, w);
    assert(SUCCEEDED(d->EndScene()));
    Surface* back{};
#ifdef TEST_D3D8
    assert(SUCCEEDED(d->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back)));
#else
    assert(SUCCEEDED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)));
#endif
    D3DLOCKED_RECT bits{};
    assert(SUCCEEDED(back->LockRect(&bits, nullptr, D3DLOCK_READONLY)));
    check(bits, w);
    back->UnlockRect();
    back->Release();
  }
  // Release the standalone test context before testing Host ownership.
  for (auto* tex : ImGui::GetPlatformIO().Textures) {
    if (auto id = tex->GetTexID()) {
      reinterpret_cast<IUnknown*>(uintptr_t(id))->Release();
      tex->SetTexID(ImTextureID_Invalid);
      tex->SetStatus(ImTextureStatus_Destroyed);
    }
  }
  ImGui::DestroyContext();
  ui::start();
  ui::submit(backend, d);
  for (int i = 0; i < 2; ++i) {
    ui::update([] {
      ImGui::Begin("test");
      ImGui::TextUnformatted("Reset");
      ImGui::End();
      ui::active.frame->pending.push_back({{0,0}, {100,100}});
    });
    assert(SUCCEEDED(d->BeginScene()));
    ui::submit(backend, d);
    assert(SUCCEEDED(d->EndScene()));
    assert(ImGui::GetIO().Fonts->TexData->GetTexID());
    ui::submit(backend, nullptr);
    assert(!ImGui::GetIO().Fonts->TexData->GetTexID());
    ui::submit(backend, d);
  }
  // Observe the actual Win32 subclass boundary, without foreground input.
  static lua_State* L;
  static std::string submitted, draft;
  L = luaL_newstate();
  auto draw = [] {
    ui::active.vm = L;
    lua_pushcfunction(L, ui::console);
    lua_pushliteral(L, "test");
    assert(lua_pcall(L, 1, 2, 0) == LUA_OK);
    if (lua_isstring(L, -2)) submitted = lua_tostring(L, -2);
    if (lua_isstring(L, -1)) draft = lua_tostring(L, -1);
    lua_pop(L, 2);
  };
  ui::update(draw);
  auto send = [window](UINT msg, WPARAM key) { return SendMessageW(window, msg, key, 0); };
  assert(send(WM_KEYDOWN, VK_SHIFT) == 42);
  assert(send(WM_KEYDOWN, VK_OEM_3) == 0);
  assert(send(WM_KEYUP, VK_OEM_3) == 0);
  assert(send(WM_KEYUP, VK_SHIFT) == 42);
  ui::update(draw);
  assert(send(WM_MOUSEWHEEL, 0) == 0);
  assert(send(WM_MOUSEMOVE, 0) == 0);
  auto settle = [&] { for (int i = 0; i < 4; ++i) ui::update(draw); };
  settle();
  assert(send(WM_CHAR, '4') == 0);
  assert(send(WM_CHAR, '2') == 0);
  settle();
  assert(draft == "42");
  auto press = [&](WPARAM key) {
    assert(send(WM_KEYDOWN, key) == 0);
    assert(send(WM_KEYUP, key) == 0);
    settle();
  };
  press(VK_RETURN);
  assert(submitted == "42" && draft.empty());
  assert(send(WM_CHAR, '7') == 0);
  settle();
  press(VK_UP);
  assert(draft == "42");
  press(VK_DOWN);
  assert(draft == "7");
  assert(send(WM_XBUTTONDOWN, MAKEWPARAM(0, XBUTTON1)) == TRUE);
  assert(send(WM_KEYDOWN, 'A') == 0);
  assert(send(WM_CHAR, 'a') == 0);
  assert(send(WM_KEYDOWN, VK_ESCAPE) == 0);
  assert(send(WM_KEYUP, VK_ESCAPE) == 0);
  assert(send(WM_KEYUP, 'A') == 0);
  assert(send(WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1)) == TRUE);
  assert(send(WM_KEYDOWN, 'B') == 42);
  assert(send(WM_KEYUP, 'B') == 42);
  assert(send(WM_KEYDOWN, VK_SHIFT) == 42);
  assert(send(WM_KEYDOWN, VK_OEM_3) == 0);
  assert(send(WM_KEYUP, VK_OEM_3) == 0);
  assert(send(WM_KEYUP, VK_SHIFT) == 42);
  draft.clear();
  settle();
  assert(draft == "7");
  ui::update([] {}); // Missing package must release modal input.
  assert(send(WM_KEYDOWN, 'C') == 42);
  lua_close(L);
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

LRESULT CALLBACK game(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
  if ((msg >= WM_KEYFIRST && msg <= WM_KEYLAST) ||
      (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST)) return 42;
  return DefWindowProcW(window, msg, wp, lp);
}

int main() {
  _set_error_mode(_OUT_TO_STDERR);
  WNDCLASSW wc{};
  wc.lpfnWndProc = game;
  wc.lpszClassName = L"StudioTest";
  wc.hInstance = GetModuleHandleW(nullptr);
  assert(RegisterClassW(&wc));
  HWND window = CreateWindowExW(0, wc.lpszClassName, L"UI test", WS_POPUP, 0, 0, 400, 240, nullptr, nullptr, wc.hInstance, nullptr);
  assert(window);
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  test(window);
  ImGui::DestroyContext();
  DestroyWindow(window);
}
