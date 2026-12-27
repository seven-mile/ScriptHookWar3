#pragma once
#include <d3d9.h>

// The Windows SDK no longer ships D3D8. Only the x86 device interface subset
// we use is listed here. Slots are COM indices (including IUnknown); creation
// parameters, viewport, locked rect, matrices and common states use the same
// layout as D3D9. D3D8 shaders and state blocks are DWORD handles.
namespace ui::d3d8 {
  struct Interface : IUnknown {
    template<unsigned slot, class... Args>
    HRESULT call(Args... args) {
      static_assert(((sizeof(Args) == 4) && ...));
      using Method = HRESULT(STDMETHODCALLTYPE*)(Interface*, Args...);
      return reinterpret_cast<Method>((*reinterpret_cast<void***>(this))[slot])(this, args...);
    }
  };

  struct Texture : Interface {
    HRESULT lock(D3DLOCKED_RECT* bits) { return call<16>(0u, bits, nullptr, 0u); }
    HRESULT unlock() { return call<17>(0u); }
  };

  struct Device : Interface {
    HRESULT TestCooperativeLevel() { return call<3>(); }
    HRESULT GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* p) { return call<9>(p); }
    HRESULT createAtlas(int w, int h, Texture** t) {
      return call<20>(w, h, 1u, 0u, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, t);
    }
    HRESULT SetTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m) { return call<37>(state, m); }
    HRESULT GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX* m) { return call<38>(state, m); }
    HRESULT GetViewport(D3DVIEWPORT9* vp) { return call<41>(vp); }
    HRESULT SetViewport(const D3DVIEWPORT9* vp) { return call<40>(vp); }
    HRESULT SetRenderState(D3DRENDERSTATETYPE state, DWORD value) { return call<50>(state, value); }
    HRESULT ApplyStateBlock(DWORD token) { return call<54>(token); }
    HRESULT DeleteStateBlock(DWORD token) { return call<56>(token); }
    HRESULT CreateStateBlock(D3DSTATEBLOCKTYPE type, DWORD* token) { return call<57>(type, token); }
    HRESULT SetTexture(DWORD stage, Texture* atlas) { return call<61>(stage, atlas); }
    HRESULT SetTextureStageState(DWORD stage, DWORD state, DWORD value) { return call<63>(stage, state, value); }
    HRESULT DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT first, UINT count, UINT triangles,
                                   const void* indices, D3DFORMAT format, const void* vertices, UINT stride) {
      return call<73>(type, first, count, triangles, indices, format, vertices, stride);
    }
    HRESULT SetVertexShader(DWORD shader) { return call<76>(shader); }
    HRESULT SetPixelShader(DWORD shader) { return call<88>(shader); }
  };
}
