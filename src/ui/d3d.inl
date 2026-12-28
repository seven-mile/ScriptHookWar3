// Compiled once for each Direct3D interface. The D3D8 and D3D9 SDK
// declarations conflict if included in the same translation unit.
#include <algorithm>
#include <imgui.h>

namespace ui {
  namespace {
    struct Vertex { float x, y, z; DWORD color; float u, v; };
    constexpr DWORD format = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;

    template<class Device> HWND window(void* raw) {
      auto* device = static_cast<Device*>(raw);
      D3DDEVICE_CREATION_PARAMETERS p{};
      if (FAILED(device->TestCooperativeLevel()) || FAILED(device->GetCreationParameters(&p))) return nullptr;
      return p.hFocusWindow;
    }

    template<class Backend> IUnknown* upload(void* raw) {
      Backend backend{static_cast<typename Backend::Device*>(raw)};
      unsigned char* pixels;
      int w, h;
      ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
      typename Backend::Texture* atlas{};
      if (FAILED(backend.create(w, h, &atlas))) return nullptr;
      D3DLOCKED_RECT bits{};
      if (SUCCEEDED(atlas->LockRect(0, &bits, nullptr, 0))) {
        for (int y = 0; y < h; ++y)
          memcpy(static_cast<char*>(bits.pBits) + y * bits.Pitch, pixels + y * w * 4, w * 4);
        if (SUCCEEDED(atlas->UnlockRect(0))) return atlas;
      }
      atlas->Release();
      return nullptr;
    }

    // D3D8 has no scissor rectangle. Map the clip rectangle to the complete
    // projection volume and set the corresponding viewport on both backends.
    template<class Device> bool clip(Device* d, ImVec4 r, ImVec2 size) {
      int x = (int)std::max(0.f, r.x), y = (int)std::max(0.f, r.y);
      int w = (int)std::min(size.x, r.z) - x, h = (int)std::min(size.y, r.w) - y;
      if (w <= 0 || h <= 0) return false;
      Viewport view{DWORD(x), DWORD(y), DWORD(w), DWORD(h), 0.f, 1.f};
      D3DMATRIX projection{};
      projection._11 = 2.f / w;
      projection._22 = -2.f / h;
      projection._33 = projection._44 = 1.f;
      projection._41 = -1.f - (2.f * x + 1.f) / w;
      projection._42 = 1.f + (2.f * y + 1.f) / h;
      return SUCCEEDED(d->SetViewport(&view)) && SUCCEEDED(d->SetTransform(D3DTS_PROJECTION, &projection));
    }

    template<class Backend> bool draw(void* raw, IUnknown* atlas, ImDrawData* data) {
      auto* d = static_cast<typename Backend::Device*>(raw);
      Backend backend{d};
      if (!backend.save()) return false;
      backend.setup();
      D3DMATRIX identity{};
      identity._11 = identity._22 = identity._33 = identity._44 = 1.f;
      d->SetTransform(D3DTS_WORLD, &identity);
      d->SetTransform(D3DTS_VIEW, &identity);
      d->SetRenderState(D3DRS_CLIPPING, TRUE);
      d->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
      d->SetRenderState(D3DRS_ZENABLE, FALSE);
      d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
      d->SetRenderState(D3DRS_LIGHTING, FALSE);
      d->SetRenderState(D3DRS_STENCILENABLE, FALSE);
      d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
      d->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
      d->SetRenderState(D3DRS_FOGENABLE, FALSE);
      d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
      d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
      d->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
      d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
      d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
      d->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
      d->SetTexture(0, static_cast<typename Backend::Texture*>(atlas));
      d->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
      d->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
      d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
      d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
      d->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
      d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
      d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
      d->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
      d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
      d->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
      static_assert(sizeof(ImDrawIdx) == 2);
      std::vector<Vertex> vertices;
      for (auto* list : data->CmdLists) {
        vertices.clear();
        vertices.reserve(list->VtxBuffer.Size);
        for (const auto& v : list->VtxBuffer) {
          DWORD c = v.col;
          vertices.push_back({v.pos.x, v.pos.y, 0.5f, (c & 0xff00ff00) | ((c & 255) << 16) |
                              ((c >> 16) & 255), v.uv.x, v.uv.y});
        }
        for (const auto& cmd : list->CmdBuffer) {
          if (!cmd.ElemCount || cmd.UserCallback || !clip(d, cmd.ClipRect, data->DisplaySize)) continue;
          if (FAILED(d->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, UINT(vertices.size()) - cmd.VtxOffset,
                     cmd.ElemCount / 3, list->IdxBuffer.Data + cmd.IdxOffset, D3DFMT_INDEX16,
                     vertices.data() + cmd.VtxOffset, sizeof(Vertex)))) return false;
        }
      }
      return true;
    }
  }
}
