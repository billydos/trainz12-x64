#include "DisplayDX9.h"
#include "../../core/KernelStandard_7c/X87.h"
#include <jet/RenderSystem.h>
#include <jet/VCall.h>

#include <bit>

namespace Jet::DX9 {
namespace {

constexpr DWORD functions[] = {D3DCMP_NEVER, D3DCMP_LESS, D3DCMP_LESSEQUAL, D3DCMP_EQUAL,
                               D3DCMP_GREATEREQUAL, D3DCMP_GREATER, D3DCMP_NOTEQUAL, D3DCMP_ALWAYS};
constexpr DWORD operations[] = {D3DSTENCILOP_KEEP, D3DSTENCILOP_ZERO, D3DSTENCILOP_REPLACE, D3DSTENCILOP_INCRSAT,
                                D3DSTENCILOP_DECRSAT, D3DSTENCILOP_INCR, D3DSTENCILOP_DECR, D3DSTENCILOP_INVERT};
constexpr DWORD sources[] = {D3DBLEND_ZERO, D3DBLEND_ONE, D3DBLEND_DESTCOLOR, D3DBLEND_INVDESTCOLOR,
                             D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, D3DBLEND_DESTALPHA,
                             D3DBLEND_INVDESTALPHA, D3DBLEND_SRCALPHASAT};
constexpr DWORD destinations[] = {D3DBLEND_ZERO, D3DBLEND_ONE, D3DBLEND_SRCCOLOR, D3DBLEND_INVSRCCOLOR,
                                  D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, D3DBLEND_DESTALPHA, D3DBLEND_INVDESTALPHA};

bool __cdecl HasStencil(Display* d) { return Field<bool>(d, 0x1077); }

void __cdecl Clear(Display* d, DWORD mask)
{
    if (!Field<bool>(d, 0x49) || !Field<bool>(d, 0x1063)) return;
    mask &= HasStencil(d) ? 7 : 3;
    if (!mask) return;
    float depth;
    X87Copy(depth, Field<float>(d, 0x106c));
    Device(d)->Clear(0, nullptr, mask, Field<DWORD>(d, 0x1064), depth, Field<DWORD>(d, 0x1068));
}

// Unlike Display::ConvertColor, these conversions truncate before rounding to float and do not clamp.
DWORD Scale255(float value)
{
#if defined(_M_IX86)
    const float scale = 255.0f;
    unsigned short saved, truncate;
    __int64 result;
    __asm {
        fnstcw saved
        fld value
        fmul scale
        mov ax, saved
        or ax, 0xc00
        mov truncate, ax
        fldcw truncate
        fistp result
        fldcw saved
    }
    return static_cast<DWORD>(result);
#else
    return static_cast<DWORD>(static_cast<__int64>(static_cast<double>(value) * 255.0));
#endif
}

void __cdecl ClearColor(Display* d, const Color& c)
{
    DWORD argb = Scale255(c.a) << 24;
    argb |= (Scale255(c.r) & 255) << 16;
    argb |= (Scale255(c.g) & 255) << 8;
    Field<DWORD>(d, 0x1064) = argb | (Scale255(c.b) & 255);
}

void __cdecl ClearDepth(Display* d, float depth)
{
    Field<float>(d, 0x106c) = !(depth > 0) ? 0.0f : depth > 1 ? 1.0f : depth;
}

void __cdecl ClearStencil(Display* d, long value) { Field<long>(d, 0x1068) = value; }

void __cdecl ReleaseBindings(Display* d)
{
    auto& buffer = Field<IDirect3DVertexBuffer9*>(d, 0x38a4);
    auto& offset = Field<UINT>(d, 0x38a8);
    auto& stride = Field<UINT>(d, 0x38ac);
    if (Field<bool>(d, 0x4688) || buffer || offset || stride) {
        buffer = nullptr;
        offset = stride = 0;
        CachedDevice(d)->SetStreamSource(0, nullptr, 0, 0);
    }
    if (Changed<IDirect3DIndexBuffer9*>(d, 0x3964, nullptr)) CachedDevice(d)->SetIndices(nullptr);
    for (int i = 0; i < Field<int>(d, 0xfb0); ++i) {
        if (Changed<IDirect3DBaseTexture9*>(d, 0x3818 + i * 4, nullptr)) CachedDevice(d)->SetTexture(i, nullptr);
    }
}

void __cdecl Wireframe(Display* d, bool on) { RenderState(d, D3DRS_FILLMODE, on ? D3DFILL_WIREFRAME : D3DFILL_SOLID); }
void __cdecl DepthFunction(Display* d, DFunction fn) { RenderState(d, D3DRS_ZFUNC, functions[fn]); }
void __cdecl DepthTest(Display* d, bool on) { RenderState(d, D3DRS_ZENABLE, on); }
void __cdecl AntiAliasing(Display* d, bool on) { RenderState(d, D3DRS_MULTISAMPLEANTIALIAS, on); }
void __cdecl AlphaTest(Display* d, bool on) { RenderState(d, D3DRS_ALPHATESTENABLE, on); }
void __cdecl LocalViewer(Display* d, bool on) { RenderState(d, D3DRS_LOCALVIEWER, on); }
void __cdecl VertexWeight(Display* d, bool on) { RenderState(d, D3DRS_VERTEXBLEND, on ? D3DVBF_1WEIGHTS : D3DVBF_DISABLE); }

// Retail shares a bare return at RVA 0xa7f0 for depth clamp, separate specular and polygon offset values.
void __cdecl IgnoredToggle(Display*, bool) {}
void __cdecl IgnoredOffset(Display*, float, float) {}

void __cdecl PolygonOffset(Display* d, DPolygonOffsetMode, bool on)
{
    if (Field<bool>(d, 0x1072)) RenderState(d, D3DRS_DEPTHBIAS, std::bit_cast<DWORD>(on ? -0.00002f : 0.0f));
    if (Field<bool>(d, 0x1073)) RenderState(d, D3DRS_SLOPESCALEDEPTHBIAS, std::bit_cast<DWORD>(on ? 1.0f : 0.0f));
}

void __cdecl ZBias(Display* d, bool on)
{
    auto& enabled = Field<bool>(d, 0x68);
    if (enabled == on) return;
    enabled = on;
    VCall<void>(d, 0x238, 2, on);
}

bool __cdecl StencilTest(Display* d, bool on, bool twoSided)
{
    if (!HasStencil(d)) return false;
    RenderState(d, D3DRS_STENCILENABLE, on);
    RenderState(d, D3DRS_TWOSIDEDSTENCILMODE, on && twoSided);
    return true;
}

void __cdecl StencilWriteMask(Display* d, DFace, DWORD mask)
{
    if (HasStencil(d)) RenderState(d, D3DRS_STENCILWRITEMASK, mask);
}

void __cdecl StencilFunction(Display* d, DFace face, DFunction fn, int reference, DWORD mask)
{
    if (!HasStencil(d)) return;
    RenderState(d, face ? D3DRS_CCW_STENCILFUNC : D3DRS_STENCILFUNC, functions[fn]);
    RenderState(d, D3DRS_STENCILREF, reference);
    RenderState(d, D3DRS_STENCILMASK, mask);
}

void StencilOps(Display* d, DFace face, DOperation fail, DOperation depthFail, DOperation pass)
{
    RenderState(d, face ? D3DRS_CCW_STENCILFAIL : D3DRS_STENCILFAIL, operations[fail]);
    RenderState(d, face ? D3DRS_CCW_STENCILZFAIL : D3DRS_STENCILZFAIL, operations[depthFail]);
    RenderState(d, face ? D3DRS_CCW_STENCILPASS : D3DRS_STENCILPASS, operations[pass]);
}

void __cdecl StencilOperation(Display* d, DFace face, DOperation fail, DOperation depthFail, DOperation pass)
{
    if (HasStencil(d)) StencilOps(d, face, fail, depthFail, pass);
}

void __cdecl StencilSetup(Display* d, DFace face, DFunction fn, int reference, DWORD mask,
                          DOperation fail, DOperation depthFail, DOperation pass)
{
    if (!HasStencil(d)) return;
    RenderState(d, face ? D3DRS_CCW_STENCILFUNC : D3DRS_STENCILFUNC, functions[fn]);
    StencilOps(d, face, fail, depthFail, pass);
    RenderState(d, D3DRS_STENCILREF, reference);
    RenderState(d, D3DRS_STENCILMASK, mask);
    RenderState(d, D3DRS_STENCILWRITEMASK, mask);
}

void __cdecl CullMode(Display* d, DCull mode)
{
    constexpr DWORD cull[][3] = {{D3DCULL_NONE, D3DCULL_CW, D3DCULL_CCW}, {D3DCULL_NONE, D3DCULL_CCW, D3DCULL_CW}};
    RenderState(d, D3DRS_CULLMODE, cull[(Field<BYTE>(d, 0x1070) & 8) != 0][mode]);
}

void __cdecl Blend(Display* d, bool on)
{
    if (Field<BYTE>(d, 0x1070) & 4) RenderState(d, D3DRS_ALPHABLENDENABLE, on);
}

void __cdecl BlendFunction(Display* d, Src::Factor src, Dst::Factor dst)
{
    if (!(Field<BYTE>(d, 0x1070) & 4)) return;
    RenderState(d, D3DRS_SRCBLEND, sources[src]);
    RenderState(d, D3DRS_DESTBLEND, destinations[dst]);
}

void __cdecl BlendEquation(Display* d, DBlendEquation equation)
{
    RenderState(d, D3DRS_BLENDOP, D3DBLENDOP_ADD + static_cast<DWORD>(equation));
}

void __cdecl AlphaFunction(Display* d, DFunction fn, float reference)
{
    const DWORD value = Scale255(reference);
    RenderState(d, D3DRS_ALPHAFUNC, functions[fn]);
    RenderState(d, D3DRS_ALPHAREF, value);
}

void __cdecl WriteMask(Display* d, int target, DWORD mask)
{
    if (target == 2) RenderState(d, D3DRS_ZWRITEENABLE, mask != 0);
    if (target == 4 && HasStencil(d)) RenderState(d, D3DRS_STENCILWRITEMASK, mask);
    if (target != 1) return;
    if (Field<BYTE>(d, 0x1078) & 1) {
        RenderState(d, D3DRS_COLORWRITEENABLE, mask & 15);
        return;
    }
    // Without hardware masks, ZERO/ONE blending preserves the destination while writes are disabled.
    auto& flags = Field<BYTE>(d, 0x1070);
    if (mask && !(flags & 4)) {
        flags |= 4;
        RenderState(d, D3DRS_ALPHABLENDENABLE, d->State()[0xa1] & 1);
        RenderState(d, D3DRS_SRCBLEND, sources[Field<int>(Field<void*>(d, 0x54), 0x68)]);
        RenderState(d, D3DRS_DESTBLEND, destinations[Field<int>(Field<void*>(d, 0x54), 0x6c)]);
    } else if (!mask && (flags & 4)) {
        flags &= ~4;
        RenderState(d, D3DRS_ALPHABLENDENABLE, TRUE);
        RenderState(d, D3DRS_SRCBLEND, D3DBLEND_ZERO);
        RenderState(d, D3DRS_DESTBLEND, D3DBLEND_ONE);
    }
}

void __cdecl Lighting(Display* d, bool on)
{
    RenderState(d, D3DRS_LIGHTING, on);
    if (on) {
        const auto& specular = Field<Color>(Field<void*>(d, 0x54), 0x134);
        if (!(specular.b + specular.g + specular.r > 0)) return;
    }
    auto& active = Field<bool>(d, 0x1c0c);
    if (active == on) return;
    if (!Field<bool>(d, 0x1c0d)) RenderState(d, D3DRS_SPECULARENABLE, on);
    active = on;
}

void __cdecl FogMode(Display* d, DFogMode mode)
{
    constexpr DWORD modes[] = {D3DFOG_NONE, D3DFOG_LINEAR, D3DFOG_EXP, D3DFOG_EXP2};
    RenderState(d, D3DRS_FOGENABLE, mode != DFOG_NONE);
    if (mode != DFOG_NONE) RenderState(d, D3DRS_FOGTABLEMODE, modes[mode]);
}

void __cdecl FogDensity(Display* d, float density) { RenderState(d, D3DRS_FOGDENSITY, std::bit_cast<DWORD>(density)); }
void __cdecl FogColor(Display* d, const Color& color) { RenderState(d, D3DRS_FOGCOLOR, Display::ConvertColor(color)); }

void __cdecl FogRange(Display* d, float start, float end)
{
    RenderState(d, D3DRS_FOGSTART, std::bit_cast<DWORD>(start));
    RenderState(d, D3DRS_FOGEND, std::bit_cast<DWORD>(end));
}

void __cdecl ColorMaterial(Display* d, DColorMaterialTypes mode)
{
    if (mode >= 1 && mode <= 5) {
        RenderState(d, D3DRS_AMBIENTMATERIALSOURCE, mode == 1 || mode == 5);
        RenderState(d, D3DRS_DIFFUSEMATERIALSOURCE, mode == 2 || mode == 5);
        RenderState(d, D3DRS_SPECULARMATERIALSOURCE, mode == 3);
        RenderState(d, D3DRS_EMISSIVEMATERIALSOURCE, mode == 4);
    }
    RenderState(d, D3DRS_COLORVERTEX, mode != 0);
}

void __cdecl TextureMode(Display* d, bool on)
{
    if (!on) {
        StageState(d, 0, D3DTSS_COLOROP, D3DTOP_DISABLE);
    } else if (Field<bool>(d, 0x4a)) {
        StageState(d, 0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        StageState(d, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        StageState(d, 0, D3DTSS_COLORARG2, D3DTA_CURRENT);
        StageState(d, 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
        StageState(d, 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        StageState(d, 0, D3DTSS_ALPHAARG2, D3DTA_CURRENT);
    }
}

void __cdecl ProjectedTexture(Display* d, unsigned stage, bool on, bool alpha)
{
    if (on) {
        StageState(d, stage, D3DTSS_TEXTURETRANSFORMFLAGS,
                   Field<BYTE>(d, 0x1070) & 16 ? D3DTTFF_COUNT3 | D3DTTFF_PROJECTED : D3DTTFF_COUNT2);
        StageState(d, stage, D3DTSS_TEXCOORDINDEX, stage | D3DTSS_TCI_CAMERASPACEPOSITION);
    } else {
        StageState(d, stage, D3DTSS_TEXCOORDINDEX, stage);
        StageState(d, stage, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    }
    if (stage) return;
    VCall<void>(d, 0x1ec, on || (d->State()[0xa1] & 1));
    if (on) {
        VCall<void>(d, 0x1dc, alpha ? Src::SRC_SRC_ALPHA : Src::SRC_ONE, alpha ? Dst::DST_ONE_MINUS_SRC_ALPHA : Dst::DST_ONE);
    } else {
        auto* state = Field<void*>(d, 0x54);
        VCall<void>(d, 0x1dc, Field<Src::Factor>(state, 0x68), Field<Dst::Factor>(state, 0x6c));
    }
}

} // namespace

void InstallStates(void** slots)
{
    slots[52] = reinterpret_cast<void*>(Clear);
    slots[69] = reinterpret_cast<void*>(HasStencil);
    slots[88] = reinterpret_cast<void*>(ZBias);
    slots[91] = reinterpret_cast<void*>(ReleaseBindings);
    slots[99] = reinterpret_cast<void*>(Wireframe);
    slots[104] = reinterpret_cast<void*>(ClearColor);
    slots[105] = reinterpret_cast<void*>(ClearDepth);
    slots[106] = reinterpret_cast<void*>(ClearStencil);
    slots[107] = reinterpret_cast<void*>(WriteMask);
    slots[108] = reinterpret_cast<void*>(DepthFunction);
    slots[109] = reinterpret_cast<void*>(DepthTest);
    slots[110] = reinterpret_cast<void*>(IgnoredToggle);
    slots[111] = reinterpret_cast<void*>(StencilTest);
    slots[112] = reinterpret_cast<void*>(StencilWriteMask);
    slots[113] = reinterpret_cast<void*>(StencilFunction);
    slots[114] = reinterpret_cast<void*>(StencilOperation);
    slots[115] = reinterpret_cast<void*>(StencilSetup);
    slots[117] = reinterpret_cast<void*>(AntiAliasing);
    slots[118] = reinterpret_cast<void*>(CullMode);
    slots[119] = reinterpret_cast<void*>(BlendFunction);
    slots[120] = reinterpret_cast<void*>(BlendEquation);
    slots[121] = reinterpret_cast<void*>(AlphaTest);
    slots[122] = reinterpret_cast<void*>(AlphaFunction);
    slots[123] = reinterpret_cast<void*>(Blend);
    slots[124] = reinterpret_cast<void*>(Lighting);
    slots[125] = reinterpret_cast<void*>(IgnoredToggle);
    slots[126] = reinterpret_cast<void*>(LocalViewer);
    slots[127] = reinterpret_cast<void*>(FogMode);
    slots[128] = reinterpret_cast<void*>(FogDensity);
    slots[129] = reinterpret_cast<void*>(FogRange);
    slots[130] = reinterpret_cast<void*>(FogColor);
    slots[131] = reinterpret_cast<void*>(ColorMaterial);
    slots[132] = reinterpret_cast<void*>(VertexWeight);
    slots[133] = reinterpret_cast<void*>(TextureMode);
    slots[134] = reinterpret_cast<void*>(ProjectedTexture);
    slots[141] = reinterpret_cast<void*>(IgnoredOffset);
    slots[142] = reinterpret_cast<void*>(PolygonOffset);
}

} // namespace Jet::DX9
