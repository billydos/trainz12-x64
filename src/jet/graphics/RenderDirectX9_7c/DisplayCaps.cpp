#include "DisplayCaps.h"

#include "../../core/KernelStandard_7c/X87.h"

#include <algorithm>

namespace Jet {
namespace {

constexpr DWORD kCombinerOps =
    D3DTEXOPCAPS_SELECTARG1 | D3DTEXOPCAPS_SELECTARG2 | D3DTEXOPCAPS_MODULATE |
    D3DTEXOPCAPS_MODULATE2X | D3DTEXOPCAPS_MODULATE4X | D3DTEXOPCAPS_ADD |
    D3DTEXOPCAPS_ADDSIGNED | D3DTEXOPCAPS_ADDSIGNED2X | D3DTEXOPCAPS_SUBTRACT |
    D3DTEXOPCAPS_BLENDDIFFUSEALPHA | D3DTEXOPCAPS_BLENDTEXTUREALPHA | D3DTEXOPCAPS_BLENDFACTORALPHA |
    D3DTEXOPCAPS_BLENDTEXTUREALPHAPM | D3DTEXOPCAPS_BLENDCURRENTALPHA;

void SetFlag(unsigned char& flags, unsigned char mask, bool enabled)
{
    flags = static_cast<unsigned char>(enabled ? flags | mask : flags & ~mask);
}

void StoreAnisotropyLimit(float& limit, DWORD maximum)
{
#if defined(_M_IX86)
    constexpr float bias = 4294967296.0f;
    __asm {
        mov eax, limit
        fild dword ptr [maximum]
        cmp maximum, 0
        jge converted
        fadd dword ptr [bias]
    converted:
        fst dword ptr [eax]
        fld1
        fcomip st, st(1)
        fstp st(0)
        jbe done
        fld1
        fstp dword ptr [eax]
    done:
    }
#else
    limit = maximum ? static_cast<float>(maximum) : 1.0f;
#endif
}

}

bool __cdecl DX9InitializeCaps(Display* display, const Options* options)
{
    auto* bytes = reinterpret_cast<unsigned char*>(display);
    auto& api = *reinterpret_cast<IDirect3D9**>(bytes + 0xf04);
    auto& device = *reinterpret_cast<IDirect3DDevice9**>(bytes + 0xf08);
    auto& caps = *reinterpret_cast<D3DCAPS9*>(bytes + 0xf18);
    D3DDISPLAYMODE mode{};
    D3DDEVICE_CREATION_PARAMETERS parameters{};
    device->GetDeviceCaps(&caps);
    device->GetDisplayMode(0, &mode);
    device->GetCreationParameters(&parameters);

    *reinterpret_cast<DWORD*>(bytes + 0x107c) = caps.MaxStreams;
    bytes[0x1079] = (caps.TextureOpCaps & kCombinerOps) == kCombinerOps;
    SetFlag(bytes[0x1078], 1, (caps.PrimitiveMiscCaps & D3DPMISCCAPS_COLORWRITEENABLE) != 0);
    const int lights = static_cast<int>(caps.MaxActiveLights);
    *reinterpret_cast<int*>(bytes + 0x50) = lights < 0 ? 8 : lights > 32 ? 32 : lights;
    bytes[0x211] = 1;
    bytes[0x220] = caps.MaxVertexShaderConst >= 96 && LOWORD(caps.VertexShaderVersion) >= 0x101;
    bytes[0x210] = caps.MaxVertexBlendMatrixIndex >= 48 && caps.MaxVertexBlendMatrices >= 4;
    bytes[0x212] = LOWORD(caps.PixelShaderVersion) >= 0x101;
    const DWORD stages = (std::min)(caps.MaxTextureBlendStages, caps.MaxSimultaneousTextures);
    *reinterpret_cast<DWORD*>(bytes + 0x214) = stages;
    *reinterpret_cast<DWORD*>(bytes + 0x21c) = stages;
    *reinterpret_cast<DWORD*>(bytes + 0x218) = caps.MaxSimultaneousTextures;
    bytes[0x213] = (caps.DevCaps2 & D3DDEVCAPS2_STREAMOFFSET) != 0;
    auto& flags = bytes[0x1070];
    SetFlag(flags, 0x10, (caps.TextureCaps & D3DPTEXTURECAPS_PROJECTED) != 0);
    SetFlag(flags, 0x20, (caps.RasterCaps & D3DPRASTERCAPS_SCISSORTEST) != 0);
    SetFlag(flags, 0x40, (caps.VertexProcessingCaps & D3DVTXPCAPS_TEXGEN_SPHEREMAP) != 0);

    auto& anisotropy = *reinterpret_cast<float*>(bytes + 0x1bdc);
    auto& limit = *reinterpret_cast<float*>(bytes + 0x1be0);
    if (caps.RasterCaps & D3DPRASTERCAPS_ANISOTROPY) StoreAnisotropyLimit(limit, caps.MaxAnisotropy);
    else limit = 1.0f;
    anisotropy = limit;
    float requested, fallback;
    X87Copy(fallback, limit);
    if (options->Get("maxAnisotropy", requested, fallback) && requested >= 1.0f && requested < limit)
        anisotropy = requested;

    const auto check = [&](DWORD usage, D3DRESOURCETYPE resource, D3DFORMAT format) {
        return api->CheckDeviceFormat(parameters.AdapterOrdinal, parameters.DeviceType, mode.Format,
                                      usage, resource, format);
    };
    if (caps.PixelShaderVersion >= D3DVS_VERSION(3, 0)) {
        constexpr auto atoc = static_cast<D3DFORMAT>(MAKEFOURCC('A', 'T', 'O', 'C'));
        if (check(0, D3DRTYPE_SURFACE, atoc) != D3D_OK) bytes[0x1071] |= 1;
        flags |= 0x80;
    }
    bytes[0x1072] = (caps.RasterCaps & D3DPRASTERCAPS_DEPTHBIAS) != 0;
    bytes[0x1073] = (caps.RasterCaps & D3DPRASTERCAPS_SLOPESCALEDEPTHBIAS) != 0;
    SetFlag(bytes[0x1074], 1, SUCCEEDED(check(D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, D3DFMT_A8R8G8B8)));
    SetFlag(bytes[0x1074], 2, SUCCEEDED(check(D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, D3DFMT_D24S8)));
    return true;
}

// Display slot 7, RVA 0x5b20. Jet's extension IDs are not D3D capability bits.
bool __cdecl DX9CheckExtension(const Display* display, int id)
{
    const auto* bytes = reinterpret_cast<const unsigned char*>(display);
    const auto& caps = *reinterpret_cast<const D3DCAPS9*>(bytes + 0xf18);
    switch (id) {
    case 0:
    case 1: return bytes[0x1079] != 0;
    case 3: return (caps.TextureOpCaps & D3DTEXOPCAPS_MULTIPLYADD) != 0;
    case 5: return (caps.Caps2 & D3DCAPS2_CANAUTOGENMIPMAP) != 0;
    case 6: return (bytes[0x1070] & 0x80) != 0;
    case 7: return (bytes[0x1071] & 1) != 0;
    case 8: return (bytes[0x1074] & 1) != 0;
    case 9: return true;
    case 10: return bytes[0x1077] != 0;
    case 11: return (bytes[0x1074] & 2) != 0;
    case 12: return (caps.StencilCaps & D3DSTENCILCAPS_TWOSIDED) != 0;
    case 13: return (caps.StencilCaps & D3DSTENCILCAPS_INCR) && (caps.StencilCaps & D3DSTENCILCAPS_DECR);
    case 17:
    case 18: return D3DSHADER_VERSION_MAJOR(caps.VertexShaderVersion) >= 1;
    case 19: return D3DSHADER_VERSION_MAJOR(caps.VertexShaderVersion) >= 2;
    case 20: return D3DSHADER_VERSION_MAJOR(caps.VertexShaderVersion) >= 3;
    case 21: return LOWORD(caps.PixelShaderVersion) >= 0x101;
    case 22: return LOWORD(caps.PixelShaderVersion) >= 0x103;
    case 23: return LOWORD(caps.PixelShaderVersion) >= 0x104;
    case 24:
    case 25: return D3DSHADER_VERSION_MAJOR(caps.PixelShaderVersion) >= 2;
    case 26: return (bytes[0x1070] & 0x40) != 0;
    case 27: return (caps.TextureCaps & D3DPTEXTURECAPS_CUBEMAP) != 0;
    case 28: return (caps.TextureOpCaps & D3DTEXOPCAPS_DOTPRODUCT3) != 0;
    case 29:
    case 30: return bytes[0x220] != 0;
    case 31: {
        const auto* os = *reinterpret_cast<OS* const*>(bytes + 0x44);
        return !os->GetOptions()->Get("DisableDXMutex") && !os->GetOptions()->Get("NoConcurrentContexts");
    }
    case 32: return (caps.PrimitiveMiscCaps & D3DPMISCCAPS_BLENDOP) != 0;
    default: return false;
    }
}

float __cdecl DX9MaxAnisotropy(const Display* display)
{
    return *reinterpret_cast<const float*>(reinterpret_cast<const unsigned char*>(display) + 0x1bdc);
}

void __cdecl DX9SetMaxAnisotropy(Display* display, float requested)
{
    auto* bytes = reinterpret_cast<unsigned char*>(display);
    const auto limit = *reinterpret_cast<const float*>(bytes + 0x1be0);
    const float value = requested > 1.0f ? requested : 1.0f;
    *reinterpret_cast<float*>(bytes + 0x1bdc) = value > limit ? limit : value;
}

}
