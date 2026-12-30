#include "DisplayDX9.h"
#include "DisplayFormats.h"
#include <jet/Bitmap.h>
#include <jet/RenderSystem.h>
#include <algorithm>
#include <cstring>
#include <new>

namespace Jet::DX9 {
namespace {

unsigned __cdecl Samples(Display* d)
{
    IDirect3DSurface9* buffer = nullptr;
    Device(d)->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &buffer);
    if (!buffer) return 0;
    D3DSURFACE_DESC info{};
    buffer->GetDesc(&info);
    buffer->Release();
    return info.MultiSampleType == D3DMULTISAMPLE_NONMASKABLE ? 0 : info.MultiSampleType;
}

bool CopyPixels(const D3DLOCKED_RECT& locked, D3DFORMAT format, const Rect& area, unsigned char* pixels)
{
    if (format != D3DFMT_R5G6B5 && format != D3DFMT_X8R8G8B8 && format != D3DFMT_A8R8G8B8) return false;
    for (int y = area.y + area.h; y > area.y; ) {
        const auto* row = static_cast<unsigned char*>(locked.pBits) + --y * locked.Pitch;
        if (format == D3DFMT_R5G6B5) {
            auto* src = reinterpret_cast<const unsigned short*>(row) + area.x;
            for (int x = 0; x < area.w; ++x) {
                const unsigned color = src[x];
                *pixels++ = static_cast<unsigned char>((color & 31) * (255.0f / 31));
                *pixels++ = static_cast<unsigned char>(((color >> 5) & 63) * (255.0f / 63));
                *pixels++ = static_cast<unsigned char>((color >> 11) * (255.0f / 31));
                *pixels++ = 255;
            }
        } else {
            std::memcpy(pixels, row + area.x * 4, area.w * 4);
            pixels += area.w * 4;
        }
    }
    return true;
}

bool __cdecl ReadBack(Display* d, const Rect& request, unsigned char* pixels)
{
    const auto& size = d->GetTargetSize();
    Rect area = request;
    if (area.x < 0 || area.y < 0 || area.w < 0 || area.h < 0 || area.x > size.w - area.w ||
        area.y > size.h - area.h) return false;
    if (!(Field<unsigned char>(d, 0x1070) & 8)) area.y = Field<int>(d, 0x290) - area.y - area.h;
    auto* device = Device(d);
    IDirect3DSurface9 *back = nullptr, *system = nullptr, *resolved = nullptr;
    device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
    if (!back) return false;
    D3DSURFACE_DESC desc{};
    back->GetDesc(&desc);
    bool ok = false;
    if (desc.Width && desc.Height && area.y >= 0 && unsigned(area.y + area.h) <= desc.Height &&
        unsigned(area.x + area.w) <= desc.Width &&
        SUCCEEDED(device->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format,
                                                       D3DPOOL_SYSTEMMEM, &system, nullptr)) &&
        SUCCEEDED(device->CreateRenderTarget(desc.Width, desc.Height, desc.Format, D3DMULTISAMPLE_NONE,
                                            0, FALSE, &resolved, nullptr)) &&
        SUCCEEDED(device->StretchRect(back, nullptr, resolved, nullptr, D3DTEXF_NONE)) &&
        device->GetRenderTargetData(resolved, system) == D3D_OK) {
        D3DLOCKED_RECT locked;
        if (system->LockRect(&locked, nullptr, D3DLOCK_READONLY) == D3D_OK) {
            ok = CopyPixels(locked, desc.Format, area, pixels);
            system->UnlockRect();
        }
    }
    back->Release();
    if (system) system->Release();
    if (resolved) resolved->Release();
    return ok;
}

bool CompressSurface(IDirect3DSurface9* surface, Bitmap*& out, Bitmap* source, unsigned sourceId, unsigned h)
{
    using Load = HRESULT(WINAPI*)(IDirect3DSurface9*, const PALETTEENTRY*, const RECT*, const void*, D3DFORMAT,
                                 UINT, const PALETTEENTRY*, const RECT*, DWORD, D3DCOLOR);
    static auto load = reinterpret_cast<Load>(D3DXProc("D3DXLoadSurfaceFromMemory"));
    auto* entry = DX9FormatEntry(sourceId);
    const Size size{source->width, source->height};
    void* data = source->GetPtr();
    int pitch = source->GetPitch();
    if (!(entry->flags & 1)) {
        const DisplayFormat from(static_cast<DFormatId>(sourceId));
        int left = 0, top = 0;
        pitch /= from.bits / 8;
        entry = DX9CheckFormat(from, data, pitch, left, top, size.w, size.h);
        if (!entry) return false;
        pitch *= entry->pixelBytes;
    }
    // Only the destination is block-sized. Reading a padded source would overrun small mip levels.
    const RECT rect{0, 0, size.w, size.h};
    const DWORD filter = size.w < 4 || size.h < 4 ? 2 : 1;
    if (!load || FAILED(load(surface, nullptr, nullptr, data, entry->format, pitch, nullptr, &rect, filter, 0))) return false;
    D3DLOCKED_RECT locked;
    if (FAILED(surface->LockRect(&locked, nullptr, 0))) return false;
    const auto bytes = (h / 4) * locked.Pitch;
    out = ::new (Alloc::New(sizeof(Bitmap))) Bitmap;
    out->Init(size, 0, Bitmap::UNSPECIFIED, nullptr, bytes);
    std::memcpy(out->GetPtr(), locked.pBits, bytes);
    surface->UnlockRect();
    return true;
}

bool __cdecl Compress(Display* d, Bitmap*& out, Bitmap* source, unsigned destinationId, unsigned sourceId)
{
    auto* dest = DX9FormatEntry(destinationId);
    auto* input = DX9FormatEntry(sourceId);
    if (!dest || (dest->flags & 3) != 3 || !input) return false;
    if (!(input->flags & 1)) input = input->fallback;
    if (!input || (input->flags & 3) != 1) return false;
    const unsigned w = (std::max)(4, source->width), h = (std::max)(4, source->height);
    IDirect3DTexture9* texture;
    if (FAILED(Device(d)->CreateTexture(w, h, 1, 0, dest->format, D3DPOOL_SYSTEMMEM, &texture, nullptr))) return false;
    IDirect3DSurface9* surface;
    bool ok = false;
    if (SUCCEEDED(texture->GetSurfaceLevel(0, &surface))) {
        ok = CompressSurface(surface, out, source, sourceId, h);
        surface->Release();
    }
    texture->Release();
    return ok;
}

bool __cdecl Unsupported() { return false; }
unsigned __cdecl NoBuffer() { return 0; }
void __cdecl FinishCompression() {} // RVA 0xa7f0 is a bare return.

}

void InstallReadback(void** slots)
{
    slots[35] = reinterpret_cast<void*>(Samples);
    slots[53] = reinterpret_cast<void*>(ReadBack);
    slots[54] = reinterpret_cast<void*>(Unsupported);
    slots[55] = reinterpret_cast<void*>(NoBuffer);
    slots[82] = reinterpret_cast<void*>(Compress);
    slots[83] = reinterpret_cast<void*>(FinishCompression);
}

}
