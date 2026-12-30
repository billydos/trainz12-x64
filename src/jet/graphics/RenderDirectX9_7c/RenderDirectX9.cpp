#include "RenderDirectX9.h"

#include "../../core/KernelStandard_7c/X87.h"
#include <jet/VCall.h>

#include <cstring>

namespace Jet {
namespace {

IDirect3DDevice9* DisplayDevice(const DisplayDirectX9* display)
{
    return *reinterpret_cast<IDirect3DDevice9* const*>(reinterpret_cast<const unsigned char*>(display) + 0xf08);
}

template <class Interface>
void ReleaseBuffer(Interface*& buffer)
{
    if (buffer) {
        buffer->Release();
        buffer = nullptr;
    }
}

}

DisplayDescriptorDirectX9::DisplayDescriptorDirectX9()
    : DisplayDescriptor(static_cast<APIType>(5)), direct3D(nullptr), device(nullptr)
{
}

DisplayDescriptorDirectX9::DisplayDescriptorDirectX9(const DisplayDescriptorDirectX9& other) = default;
DisplayDescriptorDirectX9::~DisplayDescriptorDirectX9() = default;
DisplayDescriptorDirectX9& DisplayDescriptorDirectX9::operator=(const DisplayDescriptorDirectX9& other) = default;

void __cdecl DisplayDescriptorDirectX9::Initialize(DisplayDirectX9* display)
{
    device = DisplayDevice(display);
    device->GetDirect3D(&direct3D);
    D3DDEVICE_CREATION_PARAMETERS parameters;
    device->GetCreationParameters(&parameters);
    D3DADAPTER_IDENTIFIER9 adapter;
    direct3D->GetAdapterIdentifier(parameters.AdapterOrdinal, 0, &adapter);
    PString version;
    version.Setf("%f", 9.0);
    const PString card(adapter.Description);
    const PString vendor("Unknown");
    const PString api("DirectX");
    SetData(api, version, vendor, card, 9.0f);
}

void __cdecl DisplayDescriptorDirectX9::Destroy()
{
    device = nullptr;
    ReleaseBuffer(direct3D);
}

DisplayTextureDirectX9& DisplayTextureDirectX9::operator=(const DisplayTextureDirectX9& other)
{
    DisplayTexture::operator=(other);
    unit = other.unit;
    texture = other.texture;
    cube = other.cube;
    volume = other.volume;
    depthTexture = other.depthTexture;
    firstLevel = other.firstLevel;
    registered = other.registered;
    formatId = other.formatId;
    minFilter = other.minFilter;
    mipFilter = other.mipFilter;
    magFilter = other.magFilter;
    addressU = other.addressU;
    addressV = other.addressV;
    return *this;
}

DFormatId __cdecl DisplayTextureDirectX9::GetJetFormat() const { return formatId; }
void* __cdecl DisplayTextureDirectX9::GetAPITexture() const { return texture; }
IDirect3DTexture9* __cdecl DisplayTextureDirectX9::GetDXBuffer() const { return texture; }
IDirect3DCubeTexture9* __cdecl DisplayTextureDirectX9::GetDXCubeBuffer() const { return cube; }
DisplayDirectX9* __cdecl DisplayTextureDirectX9::GetDisplayDX9() const
{
    return reinterpret_cast<DisplayDirectX9*>(display);
}
IDirect3DDevice9* __cdecl DisplayTextureDirectX9::GetDevice() const { return DisplayDevice(GetDisplayDX9()); }
void __cdecl DisplayTextureDirectX9::InitInstance(DisplayTextureDirectX9&) const {}

IDirect3DSurface9* __cdecl DisplayTextureDirectX9::GetSurface(unsigned level, unsigned face) const
{
    IDirect3DSurface9* surface = nullptr;
    if (dimension == 0 || dimension == 3)
        texture->GetSurfaceLevel(level, &surface);
    else if (dimension == 1)
        cube->GetCubeMapSurface(static_cast<D3DCUBEMAP_FACES>(face), level, &surface);
    return surface;
}

IDirect3DSurface9* __cdecl DisplayTextureDirectX9::GetDepthSurface(unsigned level, unsigned) const
{
    IDirect3DSurface9* surface = nullptr;
    if ((dimension == 0 || dimension == 1 || dimension == 3) && depthTexture)
        depthTexture->GetSurfaceLevel(level, &surface);
    return surface;
}

void __cdecl DisplayTextureDirectX9::Upload(IDirect3DSurface9* surface, DirectXFormat* format, void* data,
                                           int left, int top, int width, int height, int pitch)
{
    if (!CheckInitialized("Upload")) return;
    D3DLOCKED_RECT locked;
    surface->LockRect(&locked, nullptr, 0);
    const int bytes = format->pixelBytes;
    auto* destination = static_cast<unsigned char*>(locked.pBits) + top * locked.Pitch + left * bytes;
    auto* source = static_cast<const unsigned char*>(data);
    for (int row = 0; row < height; ++row) {
        std::memcpy(destination, source, width * bytes);
        destination += locked.Pitch;
        source += pitch * bytes;
    }
    surface->UnlockRect();
}

void __cdecl DisplayTextureDirectX9::DestroyD3DTextureBuffer()
{
    ReleaseBuffer(texture);
    ReleaseBuffer(depthTexture);
    ReleaseBuffer(cube);
    ReleaseBuffer(volume);
}

bool __cdecl DisplayTextureDirectX9::ReCreateD3DTextureBuffer(const TextureCreationData& data)
{
    const TextureTarget target = GetRenderTargetType();
    if (dimension == 2) return false;
    HRESULT result = D3D_OK;
    if (static_cast<unsigned>(dimension) <= 3) {
        if (dimension == 1)
            result = GetDevice()->CreateCubeTexture(data.size.w, data.levels, data.usage, data.format,
                                                    data.pool, &cube, nullptr);
        else
            result = GetDevice()->CreateTexture(data.size.w, data.size.h, data.levels, data.usage, data.format,
                                                data.pool, &texture, nullptr);
        if (target == 3 && result >= 0 && VCall<bool>(display, 7 * sizeof(void*), 11))
            result = GetDevice()->CreateTexture(data.size.w, data.size.h, 1, D3DUSAGE_DEPTHSTENCIL, D3DFMT_D24S8,
                                                D3DPOOL_DEFAULT, &depthTexture, nullptr);
    }
    if (result < 0 || (!texture && !cube && !volume)) {
        state = 2;
        return false;
    }
    flags |= 4;
    return true;
}

void __cdecl DisplayTextureDirectX9::CopySamplerAttributesFrom(DisplayTexture* from)
{
    auto* source = dynamic_cast<DisplayTextureDirectX9*>(from);
    if (!source) return;
    minFilter = source->minFilter;
    magFilter = source->magFilter;
    mipFilter = source->mipFilter;
    X87Copy(requestedAnisotropy, source->requestedAnisotropy);
    X87Copy(anisotropy, source->anisotropy);
    addressU = source->addressU;
    addressV = source->addressV;
}

void __cdecl DisplayTextureDirectX9::RefreshFromChangedSettings()
{
    X87Copy(anisotropy, requestedAnisotropy);
    if (anisotropy > VCall<float>(display, 10 * sizeof(void*)))
        anisotropy = VCall<float>(display, 10 * sizeof(void*));
    if (anisotropy < 1.0f) anisotropy = 1.0f;
}

}
