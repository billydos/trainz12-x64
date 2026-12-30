#include "RenderDirectX9.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>

namespace Jet {

namespace {

Bitmap* ReadLockedBitmap(const Size& extent, D3DFORMAT native, const D3DLOCKED_RECT& locked)
{
    std::unique_ptr<void, void(__cdecl*)(void*)> memory(Alloc::New(sizeof(Bitmap)), &Alloc::Delete);
    if (native != D3DFMT_A8R8G8B8) {
        auto* bitmap = ::new (memory.get()) Bitmap();
        memory.release();
        const int blocks = (std::max)(1, extent.w / 4) * (std::max)(1, extent.h / 4);
        const int bytes = blocks * (native == D3DFMT_DXT1 ? 8 : 16);
        bitmap->Init(extent, 0, Bitmap::UNSPECIFIED, nullptr, bytes);
        std::memcpy(bitmap->GetPtr(), locked.pBits, bytes);
        return bitmap;
    }

    auto* bitmap = ::new (memory.get()) Bitmap(extent, Bitmap::ARGB, nullptr);
    memory.release();
    auto* destination = bitmap->GetPtr();
    const auto* source = static_cast<const unsigned char*>(locked.pBits);
    const auto pitch = bitmap->GetPitch();
    for (int row = 0; row < extent.h; ++row)
        std::memcpy(destination + row * pitch, source + row * locked.Pitch, extent.w * 4);
    return bitmap;
}

}

Bitmap* __thiscall DisplayTextureDirectX9::GetBitmap(unsigned level, unsigned face, DisplayFormat& format,
                                                     DFormatId as) const
{
    if (firstLevel == -1 || level >= mipLevels || (depthLevels && face >= depthLevels)) return nullptr;
    if (construct && construct->GetRenderType() != 0) return nullptr;

    const Size extent = MipExtent(level);
    if (dimension == 1 && face >= 6) return nullptr;
    IDirect3DSurface9* source = DisplayTextureDirectX9::GetSurface(level, face);
    if (!source) return nullptr;

    D3DFORMAT native = D3DFMT_A8R8G8B8;
    format.Set(DFORMAT_DEFAULT);
    if (as != DFORMAT_DEFAULT) {
        D3DSURFACE_DESC description{};
        source->GetDesc(&description);
        native = description.Format;
        if (native == D3DFMT_DXT1) format.Set(static_cast<DFormatId>(10));
        else if (native == D3DFMT_DXT3) format.Set(static_cast<DFormatId>(11));
        else if (native == D3DFMT_DXT5) format.Set(static_cast<DFormatId>(12));
        else native = D3DFMT_A8R8G8B8;
    }

    IDirect3DTexture9* staging = nullptr;
    GetDevice()->CreateTexture(extent.w, extent.h, 1, 0, native, D3DPOOL_SYSTEMMEM, &staging, nullptr);
    if (!staging) {
        source->Release();
        return nullptr;
    }
    IDirect3DSurface9* surface = nullptr;
    staging->GetSurfaceLevel(0, &surface);
    if (!surface || CopySurface(surface, nullptr, source, nullptr) != D3D_OK) {
        if (surface) surface->Release();
        source->Release();
        staging->Release();
        return nullptr;
    }

    Bitmap* result = nullptr;
    D3DLOCKED_RECT locked;
    if (surface->LockRect(&locked, nullptr, D3DLOCK_READONLY) == D3D_OK) {
        result = ReadLockedBitmap(extent, native, locked);
        surface->UnlockRect();
    }
    surface->Release();
    staging->Release();
    source->Release();
    return result;
}

}
