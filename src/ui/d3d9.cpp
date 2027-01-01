#include "ui/graphics.h"
#include <d3d9.h>

using Viewport = D3DVIEWPORT9;
#include "ui/d3d.inl"

namespace ui {
  namespace {
    // State blocks are local to a submission. Retain no default-pool
    // resources across Reset.
    struct D9 {
      using Device = IDirect3DDevice9;
      using Texture = IDirect3DTexture9;
      Device* d;
      IDirect3DStateBlock9* state{};
      using Surface = IDirect3DSurface9;
      HRESULT current(Surface** surface) { return d->GetRenderTarget(0, surface); }
      bool save() { return SUCCEEDED(d->CreateStateBlock(D3DSBT_ALL, &state)); }
      ~D9() {
        if (state) { state->Apply(); state->Release(); }
      }
      void setup() {
        d->SetPixelShader(nullptr);
        d->SetVertexShader(nullptr);
        d->SetFVF(format);
        d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
        d->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        d->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
      }
      HRESULT create(int w, int h, Texture** t) {
        return d->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, t, nullptr);
      }
    };
  }
  const Graphics direct3D9{window<D9::Device>, target<D9>, draw<D9>};
}
