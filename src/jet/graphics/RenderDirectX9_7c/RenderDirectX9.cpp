#include "RenderDirectX9.h"

#include "../../core/KernelStandard_7c/X87.h"
#include <jet/RenderSystem.h>
#include <jet/VCall.h>

#include <cstring>
#include <xmmintrin.h>

namespace Jet {

bool __cdecl Convert(const DisplayFormat& from, const DisplayFormat& to, void*& data, int& pitch,
                     int& left, int& top, int width, int height);

namespace {

using TextureRegistry = FastDynamicArray<TextureCreationData, 10>;
JET_LAYOUT32(sizeof(TextureRegistry::Chunk) == 0x14c);

template <class Value>
Value& DisplayField(Display* display, std::size_t offset)
{
    return *reinterpret_cast<Value*>(reinterpret_cast<unsigned char*>(display) + offset);
}

TextureRegistry& RegisteredTextures(Display* display)
{
    return DisplayField<TextureRegistry>(display, 0x1be4);
}

D3DTEXTUREADDRESS borderAddress = D3DTADDRESS_BORDER;
D3DTEXTUREFILTERTYPE linearMipFilter = D3DTEXF_LINEAR;
D3DTEXTUREFILTERTYPE qualityMipFilter = D3DTEXF_GAUSSIANQUAD;

template <D3DFORMAT Format, int PixelBytes, int BlockBytes = 0>
DirectXFormat* NativeFormat()
{
    static DirectXFormat entry{BlockBytes ? 3 : 1, BlockBytes, Format, PixelBytes, nullptr, {}};
    return &entry;
}

DirectXFormat* NativeFormat(unsigned id)
{
    switch (id) {
    case 1: return NativeFormat<D3DFMT_A8R8G8B8, 4>();
    case 2: return NativeFormat<D3DFMT_A8B8G8R8, 4>();
    case 3: return NativeFormat<D3DFMT_X8R8G8B8, 4>();
    case 4: return NativeFormat<D3DFMT_X8B8G8R8, 4>();
    case 5: return NativeFormat<D3DFMT_R8G8B8, 3>();
    case 7: return NativeFormat<D3DFMT_A4R4G4B4, 2>();
    case 8: return NativeFormat<D3DFMT_R5G6B5, 2>();
    case 9: return NativeFormat<D3DFMT_X1R5G5B5, 2>();
    case 10: return NativeFormat<D3DFMT_DXT1, 3, 8>();
    case 11: return NativeFormat<D3DFMT_DXT3, 4, 16>();
    case 12: return NativeFormat<D3DFMT_DXT5, 4, 16>();
    case 13: return NativeFormat<D3DFMT_L8, 1>();
    case 14: return NativeFormat<D3DFMT_L16, 2>();
    case 15: return NativeFormat<D3DFMT_A8L8, 2>();
    case 16: return NativeFormat<D3DFMT_A8, 1>();
    case 17: return NativeFormat<D3DFMT_D16, 2>();
    case 18: return NativeFormat<D3DFMT_D24X8, 4>();
    case 19: return NativeFormat<D3DFMT_D32, 4>();
    default: return nullptr;
    }
}

const DisplayFormat* ConversionTarget(Display* display, const DisplayFormat& format)
{
    return VCall<const DisplayFormat*>(display, 9 * sizeof(void*), &format);
}

bool ValidDimension(int value)
{
    return value >= 0 && (value & (value - 1)) == 0;
}

bool FitsMip(const Size& extent, const Rect& area)
{
    return area.x + area.w <= extent.w && area.y + area.h <= extent.h;
}

FARPROC D3DXProc(const char* name)
{
    static const HMODULE module = LoadLibraryExA("d3dx9_42.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module ? GetProcAddress(module, name) : nullptr;
}

constexpr DWORD filterNone = 1;

float AnisotropyToken()
{
#if defined(_WIN64)
    return TextureResource::ANISOTROPY_DEFAULT_TOKEN_VALUE;
#else
    static const auto* token = reinterpret_cast<const float*>(GetProcAddress(
        GetModuleHandleA("RenderSystem_7c.dll"), "?ANISOTROPY_DEFAULT_TOKEN_VALUE@TextureResource@Jet@@2MA"));
    return *token;
#endif
}

D3DTEXTUREFILTERTYPE Filter(TextureFilter filter)
{
    if (filter == 0) return D3DTEXF_POINT;
    if (filter == 1) return D3DTEXF_LINEAR;
    return static_cast<D3DTEXTUREFILTERTYPE>(0x80 + static_cast<int>(filter) - 2);
}

D3DTEXTUREADDRESS Address(TextureWrap wrap)
{
    if (wrap == 2) return D3DTADDRESS_WRAP;
    if (wrap == 0) return borderAddress;
    return D3DTADDRESS_CLAMP;
}

DWORD MaxAnisotropy(float value)
{
    const __m128 shifted = _mm_sub_ss(_mm_set_ss(value), _mm_set_ss(0.5f));
#if defined(_M_IX86)
    float input;
    _mm_store_ss(&input, shifted);
    int rounded;
    __asm {
        fld input
        fistp rounded
    }
    return static_cast<DWORD>(rounded);
#else
    return static_cast<DWORD>(_mm_cvtss_si32(shifted));
#endif
}

class TextureState {
public:
    TextureState(Display* owner, unsigned stage) : display(owner), unit(stage) {}

    void SetTexture(IDirect3DBaseTexture9* texture) const
    {
        auto& current = DisplayField<IDirect3DBaseTexture9*>(display, 0x1c14 + 0x1c04 + unit * sizeof(void*));
        if (!Forced() && current == texture) return;
        current = texture;
        Device()->SetTexture(unit, texture);
    }

    void SetSampler(D3DSAMPLERSTATETYPE type, DWORD value) const
    {
        auto& current = DisplayField<DWORD>(display, 0x1c14 + 0xc04 + (unit * 64 + type) * sizeof(DWORD));
        if (!Forced() && current == value) return;
        current = value;
        Device()->SetSamplerState(unit, type, value);
    }

private:
    bool Forced() const { return DisplayField<unsigned char>(display, 0x1c14 + 0x2a74) != 0; }
    IDirect3DDevice9* Device() const { return DisplayField<IDirect3DDevice9*>(display, 0x1c14 + 0x2a78); }

    Display* display;
    unsigned unit;
};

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

int DisplayTextureDirectX9::mipCubeMapSupport = -1;
int DisplayTextureDirectX9::mipVolumeMapSupport = -1;
bool DisplayTextureDirectX9::canAutoMip = false;

Size DisplayTextureDirectX9::MipExtent(unsigned level) const
{
#if defined(_WIN64)
    return GetMipLevelSize(size, level);
#else
    using MipSize = Size*(__cdecl*)(Size*, const Size&, unsigned);
    static const auto getSize = reinterpret_cast<MipSize>(GetProcAddress(
        GetModuleHandleA("RenderSystem_7c.dll"), "?GetMipLevelSize@DisplayTexture@Jet@@SA?AUSize@2@ABU32@I@Z"));
    Size extent;
    getSize(&extent, size, level);
    return extent;
#endif
}

HRESULT DisplayTextureDirectX9::CopySurface(IDirect3DSurface9* destination, const RECT* to, IDirect3DSurface9* source, const RECT* from)
{
    using LoadSurface = HRESULT(WINAPI*)(IDirect3DSurface9*, const PALETTEENTRY*, const RECT*, IDirect3DSurface9*,
                                        const PALETTEENTRY*, const RECT*, DWORD, D3DCOLOR);
    static const auto load = reinterpret_cast<LoadSurface>(D3DXProc("D3DXLoadSurfaceFromSurface"));
    if (!load) return E_FAIL;
    return load(destination, nullptr, to, source, nullptr, from, filterNone, 0);
}

DisplayTextureDirectX9::DisplayTextureDirectX9(Display* owner)
    : DisplayTexture(owner), unit(0), texture(nullptr), cube(nullptr), volume(nullptr), depthTexture(nullptr),
      firstLevel(-1), registered(false), minFilter(D3DTEXF_POINT), mipFilter(D3DTEXF_POINT),
      magFilter(D3DTEXF_POINT), addressU(D3DTADDRESS_CLAMP), addressV(D3DTADDRESS_CLAMP)
{
    if (mipCubeMapSupport != -1 && mipVolumeMapSupport != -1) return;
    D3DCAPS9 caps{};
    GetDevice()->GetDeviceCaps(&caps);
    mipCubeMapSupport = (caps.TextureCaps & D3DPTEXTURECAPS_MIPCUBEMAP) != 0;
    mipVolumeMapSupport = (caps.TextureCaps & D3DPTEXTURECAPS_MIPVOLUMEMAP) != 0;
    if (!(caps.TextureAddressCaps & D3DPTADDRESSCAPS_BORDER)) borderAddress = D3DTADDRESS_CLAMP;
    canAutoMip = (caps.Caps2 & D3DCAPS2_CANAUTOGENMIPMAP) != 0;
    if (!canAutoMip || !(caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFLINEAR))
        linearMipFilter = D3DTEXF_POINT;
    if (!canAutoMip)
        qualityMipFilter = D3DTEXF_POINT;
    else if (!(caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFGAUSSIANQUAD))
        qualityMipFilter = (caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFPYRAMIDALQUAD)
                               ? D3DTEXF_PYRAMIDALQUAD : linearMipFilter;
}

DisplayTextureDirectX9::DisplayTextureDirectX9(const DisplayTextureDirectX9& other) = default;

DisplayTextureDirectX9::~DisplayTextureDirectX9()
{
    DisplayTextureDirectX9::Destroy();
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

bool __cdecl DisplayTextureDirectX9::Create(const Size& dimensions, const DisplayFormat& format, TextureDimension kind,
                                           unsigned mips, TextureAutoMip automatic, unsigned depth, float level,
                                           TextureHint hint, TextureFilter min, TextureFilter mag, TextureFilter mip,
                                           TextureWrap wrapS, TextureWrap wrapT, const RenderTextureConstruct& target)
{
    const auto fail = [this] {
        state = 2;
        return false;
    };
    if (!ValidDimension(dimensions.w) || !ValidDimension(dimensions.h)) return fail();
    if (min == 2) min = TextureResource::GetDefaultMinFilter();
    if (mag == 2) mag = TextureResource::GetDefaultMagFilter();
    if (mip == 2) mip = static_cast<TextureFilter>(1);
    depthLevels = depth;
    dimension = kind;
    requestedAnisotropy = level;
    if (level == AnisotropyToken()) requestedAnisotropy = TextureResource::GetDefaultAnisotropyFilterLevel();
    DisplayTextureDirectX9::RefreshFromChangedSettings();
    size = dimensions;
    const TextureTarget renderType = target.GetRenderType();
    formatId = static_cast<DFormatId>(format.id);
    const auto* alternate = ConversionTarget(display, format);
    const auto* native = NativeFormat(alternate ? alternate->id : format.id);
    DWORD usage = 0;
    D3DPOOL pool = D3DPOOL_MANAGED;
    if (renderType != 0) {
        usage = D3DUSAGE_RENDERTARGET;
        pool = D3DPOOL_DEFAULT;
        void* storage = Alloc::New(sizeof(RenderTextureConstruct));
        construct = storage ? ::new (storage) RenderTextureConstruct(target) : nullptr;
        firstLevel = 0;
    }
    if ((kind == 1 && !mipCubeMapSupport) || (kind == 2 && !mipVolumeMapSupport) || hint == 1 || mips <= 1)
        mips = 1;
    mipLevels = mips;
    minFilter = Filter(min);
    mipFilter = mips > 1 ? Filter(mip) : D3DTEXF_NONE;
    flags = static_cast<unsigned char>((flags & ~2) | (mips > 1 ? 2 : 0));
    magFilter = Filter(mag);
    addressU = Address(wrapS);
    addressV = Address(wrapT);
    if (automatic != 0 && mips > 1 && canAutoMip) {
        usage |= D3DUSAGE_AUTOGENMIPMAP;
        autoMip = static_cast<char>(automatic);
        mips = 1;
    }
    if (kind == 2 || (kind == 1 && dimensions.w != dimensions.h)) return fail();
    if (static_cast<unsigned>(kind) <= 3) {
        const HRESULT result = kind == 1
            ? GetDevice()->CreateCubeTexture(dimensions.w, mips, usage, native->format, pool, &cube, nullptr)
            : GetDevice()->CreateTexture(dimensions.w, dimensions.h, mips, usage, native->format, pool, &texture, nullptr);
        if (renderType == 3 && VCall<bool>(display, 7 * sizeof(void*), 11))
            GetDevice()->CreateTexture(dimensions.w, dimensions.h, 1, D3DUSAGE_DEPTHSTENCIL, D3DFMT_D24S8,
                                       D3DPOOL_DEFAULT, &depthTexture, nullptr);
        if (result < 0) return fail();
    }
    if (!texture && !cube && !volume) return fail();
    if (autoMip) {
        const auto filter = autoMip == 3 ? qualityMipFilter : autoMip == 2 ? D3DTEXF_POINT : linearMipFilter;
        if (texture) texture->SetAutoGenFilterType(filter);
        if (cube) cube->SetAutoGenFilterType(filter);
        if (volume) volume->SetAutoGenFilterType(filter);
        if (depthTexture) depthTexture->SetAutoGenFilterType(filter);
    }
    if (pool != D3DPOOL_MANAGED) {
        RegisteredTextures(display).Add({dimensions, mips, depth, usage, native->format, pool, this});
        registered = true;
    }
    const unsigned pixels = static_cast<unsigned>(dimensions.w) * dimensions.h;
    if (native->flags & 2) {
        flags |= 1;
        memorySize = (pixels * native->blockBytes) >> 4;
    } else {
        memorySize = pixels * native->pixelBytes;
    }
    state = 1;
    return true;
}

DirectXFormat* __cdecl DisplayTextureDirectX9::CheckFormat(DisplayFormat& format, void*& data, int& pitch,
                                                          int& left, int& top, int width, int height)
{
    const auto* alternate = ConversionTarget(display, format);
    if (!alternate) return NativeFormat(format.id);
    auto* native = NativeFormat(alternate->id);
    if (!native || !Convert(format, *alternate, data, pitch, left, top, width, height)) return nullptr;
    return native;
}

void __cdecl DisplayTextureDirectX9::Destroy()
{
    if (!mipLevels) return;
    if (texture) texture->Release();
    if (cube) cube->Release();
    if (volume) volume->Release();
    if (depthTexture) depthTexture->Release();
    texture = nullptr;
    cube = nullptr;
    volume = nullptr;
    mipLevels = 0;
    unit = 0;
    firstLevel = -1;
    if (!registered) return;
    auto& textures = RegisteredTextures(display);
    for (auto entry = textures.First(); entry != textures.End(); ++entry) {
        if ((*entry).texture == this) {
            textures.Remove(entry);
            return;
        }
    }
}

bool __cdecl DisplayTextureDirectX9::Load(unsigned level, DisplayFormat& format, const Bitmap& bitmap, unsigned face)
{
    if (!CheckInitialized("Load")) return false;
    if (level >= mipLevels) return true;
    firstLevel = static_cast<int>(level);
    const Bitmap* volatile given = &bitmap;
    if (given) return UploadBitmap(level, face, nullptr, format, bitmap);
    flags &= ~4;
    return true;
}

bool __cdecl DisplayTextureDirectX9::SubLoad(unsigned level, const Rect& area, DisplayFormat& format,
                                            const Bitmap& bitmap, unsigned face)
{
    if (!CheckInitialized("SubLoad")) return false;
    if (level >= mipLevels) return true;
    if (!FitsMip(MipExtent(level), area)) return false;
    return UploadBitmap(level, face, &area, format, bitmap);
}

bool DisplayTextureDirectX9::UploadBitmap(unsigned level, unsigned face, const Rect* area, DisplayFormat& format,
                                         const Bitmap& bitmap)
{
    void* data = bitmap.GetPtr();
    int pitch = static_cast<int>(bitmap.GetPitch() / (static_cast<unsigned>(format.bits) >> 3));
    if (!pitch) pitch = bitmap.width;
    int left = 0, top = 0;
    const auto* native = CheckFormat(format, data, pitch, left, top, bitmap.width, bitmap.height);
    if (!native || (area && (native->flags & 2))) return false;
    IDirect3DSurface9* surface;
    if (!FetchSurface(dimension, level, face, surface)) return false;
    const RECT source{0, 0, bitmap.width, bitmap.height};
    RECT destination;
    if (area) destination = {area->x, area->y, area->x + area->w, area->y + area->h};
    const UINT rowBytes = (native->flags & 2) ? ((bitmap.width + 3) / 4) * native->blockBytes
                                             : pitch * native->pixelBytes;
    using LoadMemory = HRESULT(WINAPI*)(IDirect3DSurface9*, const PALETTEENTRY*, const RECT*, const void*,
                                       D3DFORMAT, UINT, const PALETTEENTRY*, const RECT*, DWORD, D3DCOLOR);
    static const auto load = reinterpret_cast<LoadMemory>(D3DXProc("D3DXLoadSurfaceFromMemory"));
    const HRESULT result = load ? load(surface, nullptr, area ? &destination : nullptr, data, native->format,
                                       rowBytes, nullptr, &source, filterNone, 0) : E_FAIL;
    surface->Release();
    if (result < 0) return false;
    flags &= ~4;
    return true;
}

bool __cdecl DisplayTextureDirectX9::SubloadFromFrame(unsigned level, const Point& at, const Rect& area,
                                                     unsigned face)
{
    if (!CheckInitialized("SubloadFromFrame") || !FitsMip(MipExtent(level), area)) return false;
    IDirect3DSurface9* surface;
    if (!FetchSurface(dimension, level, face, surface)) return false;
    int width = area.w, height = area.h;
    if (!width || !height) {
        D3DSURFACE_DESC description;
        surface->GetDesc(&description);
        width = description.Width;
        height = description.Height;
    }
    const int top = (DisplayField<unsigned char>(display, 0x1070) & 8)
        ? at.y : display->GetTargetSize().h - at.y - height;
    const RECT source{at.x, top, at.x + width, top + height};
    const RECT destination{area.x, area.y, area.x + width, area.y + height};
    IDirect3DSurface9* backBuffer = nullptr;
    GetDevice()->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer);
    D3DSURFACE_DESC frame;
    backBuffer->GetDesc(&frame);
    IDirect3DSurface9* staging = nullptr;
    GetDevice()->CreateOffscreenPlainSurface(frame.Width, frame.Height, frame.Format, D3DPOOL_SYSTEMMEM,
                                            &staging, nullptr);
    GetDevice()->GetRenderTargetData(backBuffer, staging);
    const HRESULT result = CopySurface(surface, &destination, staging, &source);
    surface->Release();
    staging->Release();
    if (result < 0) return false;
    backBuffer->Release();
    flags &= ~4;
    return true;
}

void __cdecl DisplayTextureDirectX9::CopyMipToMip(DisplayTexture* from, int fromLevel, DisplayTexture* to, int toLevel)
{
    auto* source = static_cast<DisplayTextureDirectX9*>(from);
    auto* destination = static_cast<DisplayTextureDirectX9*>(to);
    const unsigned faces = dimension == 1 ? 6 : dimension == 0 ? 1 : 0;
    for (unsigned face = 0; face < faces; ++face) {
        IDirect3DSurface9* input;
        IDirect3DSurface9* output;
        source->FetchSurface(dimension, fromLevel, face, input);
        destination->FetchSurface(dimension, toLevel, face, output);
        CopySurface(output, nullptr, input, nullptr);
        ReleaseBuffer(input);
        ReleaseBuffer(output);
    }
    if (destination->firstLevel == -1 || toLevel > destination->firstLevel)
        destination->firstLevel = toLevel;
}

bool __cdecl DisplayTextureDirectX9::Bind(unsigned stage) const
{
    if (!CheckInitialized("Bind")) return false;
    unit = stage;
    if (firstLevel == -1) {
        VCall<void>(display, 40 * sizeof(void*), stage);
        return true;
    }
    const TextureState cache(display, stage);
    if (dimension == 0 || dimension == 3)
        cache.SetTexture(texture);
    else if (dimension == 1)
        cache.SetTexture(cube);
    else if (dimension == 2)
        return false;
    const bool anisotropic = anisotropy != 1.0f;
    cache.SetSampler(D3DSAMP_MIPFILTER, mipFilter);
    cache.SetSampler(D3DSAMP_MAGFILTER, magFilter);
    cache.SetSampler(D3DSAMP_MINFILTER, anisotropic ? D3DTEXF_ANISOTROPIC : minFilter);
    if (anisotropic) cache.SetSampler(D3DSAMP_MAXANISOTROPY, MaxAnisotropy(anisotropy));
    cache.SetSampler(D3DSAMP_ADDRESSU, addressU);
    cache.SetSampler(D3DSAMP_ADDRESSV, addressV);
    return true;
}

bool __cdecl DisplayTextureDirectX9::Bind(unsigned stage, bool keep, float level, TextureWrap wrapS,
                                         TextureWrap wrapT, TextureFilter min, TextureFilter mag, TextureFilter mip)
{
    const auto newMip = (flags & 2) ? (mip == 2 ? mipFilter : Filter(mip)) : D3DTEXF_NONE;
    const auto newMin = min == 2 ? minFilter : Filter(min);
    const auto newMag = mag == 2 ? magFilter : Filter(mag);
    const auto newAddressU = Address(wrapS);
    const auto newAddressV = Address(wrapT);
    if (requestedAnisotropy == AnisotropyToken())
        requestedAnisotropy = TextureResource::GetDefaultAnisotropyFilterLevel();
    if (level < 0.0f)
        level = anisotropy;
    else if (level > VCall<float>(display, 10 * sizeof(void*)))
        level = VCall<float>(display, 10 * sizeof(void*));
    const auto oldMin = minFilter, oldMag = magFilter, oldMip = mipFilter;
    const auto oldAddressU = addressU, oldAddressV = addressV;
    const float oldLevel = anisotropy;
    minFilter = newMin;
    magFilter = newMag;
    mipFilter = newMip;
    addressU = newAddressU;
    addressV = newAddressV;
    anisotropy = level;
    const bool result = Bind(stage);
    if (!keep) {
        minFilter = oldMin;
        magFilter = oldMag;
        mipFilter = oldMip;
        addressU = oldAddressU;
        addressV = oldAddressV;
        anisotropy = oldLevel;
    }
    return result;
}

DisplayTexture* __cdecl DisplayTextureDirectX9::CreateInstance() const
{
    auto* instance = VCall<DisplayTextureDirectX9*>(display, 38 * sizeof(void*));
    const DisplayFormat format(formatId);
    const bool created = instance->Create(size, format, dimension, mipLevels, static_cast<TextureAutoMip>(autoMip),
                                          depthLevels, anisotropy, {}, {}, {}, {}, static_cast<TextureWrap>(2),
                                          static_cast<TextureWrap>(2), construct ? *construct : RenderTextureConstruct{});
    if (!created) {
        delete instance;
        return nullptr;
    }
    X87Copy(instance->requestedAnisotropy, requestedAnisotropy);
    X87Copy(instance->anisotropy, anisotropy);
    instance->minFilter = minFilter;
    instance->magFilter = magFilter;
    instance->mipFilter = mipFilter;
    instance->addressU = addressU;
    instance->addressV = addressV;
    instance->firstLevel = firstLevel;
    if (construct && construct->GetRenderType() != 0) return instance;

    const unsigned levels = autoMip ? 1 : mipLevels;
    const unsigned faces = dimension == 1 ? 6 : dimension == 0 || dimension == 3 ? 1 : 0;
    for (unsigned level = 0; level < levels; ++level) {
        for (unsigned face = 0; face < faces; ++face) {
            IDirect3DSurface9* input;
            IDirect3DSurface9* output;
            if (!FetchSurface(dimension, level, face, input)) break;
            if (!instance->FetchSurface(dimension, level, face, output)) {
                input->Release();
                break;
            }
            CopySurface(output, nullptr, input, nullptr);
            input->Release();
            output->Release();
        }
    }
    return instance;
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

bool DisplayTextureDirectX9::FetchSurface(TextureDimension kind, unsigned level, unsigned face,
                                         IDirect3DSurface9*& surface) const
{
    surface = nullptr;
    if (kind == 0 || kind == 3)
        return texture->GetSurfaceLevel(level, &surface) >= 0 && surface;
    if (kind == 1)
        return cube->GetCubeMapSurface(static_cast<D3DCUBEMAP_FACES>(face), level, &surface) >= 0 && surface;
    return false;
}

IDirect3DSurface9* __cdecl DisplayTextureDirectX9::GetSurface(unsigned level, unsigned face) const
{
    IDirect3DSurface9* surface;
    FetchSurface(dimension, level, face, surface);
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
