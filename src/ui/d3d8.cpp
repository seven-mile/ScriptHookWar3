#include "ui/graphics.h"
#include "ui/d3d8.h"

using Viewport = D3DVIEWPORT8;
#include "ui/d3d.inl"

namespace ui {
  namespace {
    // State blocks are local to a submission. Retain no default-pool
    // resources across Reset.
    struct D8 {
      using Device = IDirect3DDevice8;
      using Texture = IDirect3DTexture8;
      Device* d;
      DWORD state{};
      using Surface = IDirect3DSurface8;
      HRESULT current(Surface** surface) { return d->GetRenderTarget(surface); }
      bool save() { return SUCCEEDED(d->CreateStateBlock(D3DSBT_ALL, &state)); }
      ~D8() {
        if (state) { d->ApplyStateBlock(state); d->DeleteStateBlock(state); }
      }
      void setup() {
        d->SetPixelShader(0);
        d->SetVertexShader(format);
        d->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        d->SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
      }
      HRESULT create(int w, int h, Texture** t) {
        return d->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, t);
      }
    };
  }
  const Graphics direct3D8{window<D8::Device>, target<D8>, draw<D8>};
}
