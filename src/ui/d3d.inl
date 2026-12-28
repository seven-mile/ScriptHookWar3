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

    template<class Backend> SIZE target(void* raw) {
      Backend backend{static_cast<typename Backend::Device*>(raw)};
      typename Backend::Surface* surface{};
      if (FAILED(backend.current(&surface))) return {};
      D3DSURFACE_DESC desc{};
      const auto hr = surface->GetDesc(&desc);
      surface->Release();
      if (FAILED(hr)) return {};
      return {LONG(desc.Width), LONG(desc.Height)};
    }

    // ImGui 1.92 rasterizes glyphs on demand. Old and new atlases may both
    // be referenced by commands in the frame in which an atlas grows.
    template<class Backend> bool sync(Backend& backend, ImTextureData& tex) {
      auto* gpu = reinterpret_cast<typename Backend::Texture*>(uintptr_t(tex.GetTexID()));
      if (tex.Status == ImTextureStatus_WantDestroy) {
        if (gpu) gpu->Release();
        tex.SetTexID(ImTextureID_Invalid);
        tex.SetStatus(ImTextureStatus_Destroyed);
        return true;
      }
      const bool create = tex.Status == ImTextureStatus_WantCreate;
      if (!create && tex.Status != ImTextureStatus_WantUpdates) return true;
      if (tex.Format != ImTextureFormat_RGBA32) return false;
      if (create && FAILED(backend.create(tex.Width, tex.Height, &gpu))) return false;
      const auto r = tex.UpdateRect;
      RECT rect{r.x, r.y, r.x + r.w, r.y + r.h};
      if (create) rect = {0, 0, tex.Width, tex.Height};
      D3DLOCKED_RECT bits{};
      if (SUCCEEDED(gpu->LockRect(0, &bits, &rect, 0))) {
        for (int y = rect.top; y < rect.bottom; ++y)
          memcpy(static_cast<char*>(bits.pBits) + (y - rect.top) * bits.Pitch,
                 tex.GetPixelsAt(rect.left, y), (rect.right - rect.left) * 4);
        if (SUCCEEDED(gpu->UnlockRect(0))) {
          tex.SetTexID(ImTextureID(uintptr_t(gpu)));
          tex.SetStatus(ImTextureStatus_OK);
          return true;
        }
      }
      if (create) gpu->Release();
      return false;
    }

    // D3D8 has no scissor rectangle. Map the clip rectangle to the complete
    // projection volume and set the corresponding viewport on both backends.
    // Keep vertices in logical units. Only the viewport and half-pixel
    // correction use target pixels, including on non-uniformly scaled targets.
    template<class Device> bool clip(Device* d, ImVec4 r, SIZE pixels, ImVec2 scale) {
      int x = int(std::max(0.f, r.x * scale.x)), y = int(std::max(0.f, r.y * scale.y));
      int w = int(std::min(float(pixels.cx), r.z * scale.x)) - x;
      int h = int(std::min(float(pixels.cy), r.w * scale.y)) - y;
      if (w <= 0 || h <= 0) return false;
      Viewport view{DWORD(x), DWORD(y), DWORD(w), DWORD(h), 0.f, 1.f};
      D3DMATRIX projection{};
      projection._11 = 2.f * scale.x / w;
      projection._22 = -2.f * scale.y / h;
      projection._33 = projection._44 = 1.f;
      projection._41 = -1.f - (2.f * x + 1.f) / w;
      projection._42 = 1.f + (2.f * y + 1.f) / h;
      return SUCCEEDED(d->SetViewport(&view)) && SUCCEEDED(d->SetTransform(D3DTS_PROJECTION, &projection));
    }

    template<class Backend> bool draw(void* raw, SIZE pixels, ImDrawData* data) {
      auto* d = static_cast<typename Backend::Device*>(raw);
      Backend backend{d};
      if (data->Textures)
        for (auto* tex : *data->Textures)
          if (!sync(backend, *tex)) return false;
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
          if (!cmd.ElemCount || cmd.UserCallback ||
              !clip(d, cmd.ClipRect, pixels, data->FramebufferScale)) continue;
          d->SetTexture(0, reinterpret_cast<typename Backend::Texture*>(uintptr_t(cmd.GetTexID())));
          if (FAILED(d->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, UINT(vertices.size()) - cmd.VtxOffset,
                     cmd.ElemCount / 3, list->IdxBuffer.Data + cmd.IdxOffset, D3DFMT_INDEX16,
                     vertices.data() + cmd.VtxOffset, sizeof(Vertex)))) return false;
        }
      }
      return true;
    }
  }
}
