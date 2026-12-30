#include "DisplayDX9.h"

#include <jet/Window.h>

#include <cstring>

namespace Jet::DX9 {
namespace {

// State IDs are also indices in the cache. Only these entries are replayed, in this order.
struct DefaultState {
    unsigned id;
    DWORD value;
};
constexpr DWORD one = 0x3f800000;
constexpr DWORD all = 0xffffffff;
constexpr DefaultState renderDefaults[] = {
    {7, 1}, {8, 3}, {9, 2}, {14, 1}, {15, 0}, {16, 0}, {19, 5}, {20, 6},
    {22, 3}, {23, 4}, {24, 0}, {25, 2}, {26, 1}, {27, 0}, {28, 0}, {29, 0},
    {34, 0xff0000}, {35, 0}, {36, 0}, {37, 0}, {38, 0}, {48, 0}, {52, 0},
    {53, 1}, {54, 1}, {55, 1}, {56, 8}, {57, 0}, {58, all}, {59, all}, {60, all},
    {128, 0}, {129, 0}, {130, 0}, {131, 0}, {132, 0}, {133, 0}, {134, 0}, {135, 0},
    {136, 1}, {137, 0}, {139, 0}, {140, 3}, {141, 0}, {142, 0}, {143, 0},
    {145, 0}, {146, 0}, {147, 0}, {148, 0}, {151, 0}, {152, 0}, {154, 0x40},
    {155, one}, {156, 0}, {157, 0}, {158, one}, {159, 0}, {160, 0}, {161, 0},
    {162, all}, {163, 0}, {165, 0}, {166, 0x42800000}, {167, 0}, {168, all},
    {170, 0}, {171, 1}, {172, 3}, {173, 1}, {174, 0}, {175, 0}, {176, 0},
    {178, one}, {179, one}, {180, 0}, {181, 0}, {182, one}, {183, 0}, {184, 0},
    {185, 0}, {186, 1}, {187, 1}, {188, 1}, {189, 8}, {190, 15}, {191, 15},
    {192, 15}, {193, all}, {194, 0}, {195, 0}, {198, 0}, {199, 0}, {200, 0},
    {201, 0}, {202, 0}, {203, 0}, {204, 0}, {205, 0}, {206, 0}, {207, 2}, {208, 1}, {209, 1}
};
constexpr unsigned stageOrder[] = {1, 26, 2, 3, 4, 27, 5, 6, 7, 8, 9, 10, 11, 22, 23, 24, 28, 32};

struct DeviceMode {
    D3DFORMAT color, depth;
    unsigned colorBits, depthBits, stencilBits, refresh, samples, flags;
};

bool __cdecl CreateDevice(Display* display, const DeviceMode* mode)
{
    auto& window = Field<Window*>(display, 0x40);
    auto& api = Field<IDirect3D9*>(display, 0xf04);
    auto& type = Field<D3DDEVTYPE>(display, 0xf14);
    auto& triple = Field<bool>(display, 0x1075);
    D3DPRESENT_PARAMETERS params{};
    params.BackBufferFormat = mode->color;
    params.BackBufferCount = triple ? 2 : 1;
    if (mode->samples > 1) params.MultiSampleType = static_cast<D3DMULTISAMPLE_TYPE>(mode->samples);
    params.SwapEffect = D3DSWAPEFFECT_DISCARD;
    params.hDeviceWindow = Field<HWND>(window, 0);
    params.Windowed = Field<int>(display, 0x22c) == 0;
    params.EnableAutoDepthStencil = TRUE;
    params.AutoDepthStencilFormat = mode->depth;
    if (params.Windowed) {
        params.BackBufferWidth = window->GetClientArea().w;
        params.BackBufferHeight = window->GetClientArea().h;
    } else {
        params.BackBufferWidth = Field<UINT>(display, 0x23c);
        params.BackBufferHeight = Field<UINT>(display, 0x240);
        params.FullScreen_RefreshRateInHz = Field<UINT>(display, 0x248);
    }
    const unsigned sync = Field<unsigned>(display, 0x1094);
    params.PresentationInterval = sync == 0 ? D3DPRESENT_INTERVAL_IMMEDIATE :
                                  sync > 3 ? D3DPRESENT_INTERVAL_FOUR : 1u << (sync - 1);

    DWORD flags = D3DCREATE_SOFTWARE_VERTEXPROCESSING;
    type = mode->flags & 1 ? D3DDEVTYPE_REF : D3DDEVTYPE_HAL;
    if (type == D3DDEVTYPE_HAL) {
        D3DCAPS9 caps;
        if (api->GetDeviceCaps(0, type, &caps) != D3D_OK) return false;
        if (caps.DevCaps & D3DDEVCAPS_PUREDEVICE)
            flags = D3DCREATE_PUREDEVICE | D3DCREATE_HARDWARE_VERTEXPROCESSING;
        else if (caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT)
            flags = D3DCREATE_MIXED_VERTEXPROCESSING;
    }
    flags |= D3DCREATE_FPU_PRESERVE;
    auto& os = Field<OS*>(display, 0x44);
    if (!os->GetOptions()->Get("DisableDXMutex")) flags |= D3DCREATE_MULTITHREADED;

    // Keep the requested values for Reset, even if CreateDevice modifies its in/out block.
    Field<D3DPRESENT_PARAMETERS>(display, 0x1998) = params;
    Field<UINT>(display, 0x19d4) = params.BackBufferWidth;
    Field<UINT>(display, 0x19d8) = params.BackBufferHeight;
    UINT adapter = 0;
    if (Field<bool>(display, 0x4690)) {
        for (UINT i = 0; i < api->GetAdapterCount(); ++i) {
            D3DADAPTER_IDENTIFIER9 id;
            api->GetAdapterIdentifier(i, 0, &id);
            if (std::strstr(id.Description, "PerfHUD")) {
                adapter = i;
                type = D3DDEVTYPE_REF;
                break;
            }
        }
    }
    auto& device = Field<IDirect3DDevice9*>(display, 0xf08);
    const auto create = [&](UINT index) {
        return api->CreateDevice(index, type, Field<HWND>(window, 0), flags, &params, &device);
    };
    if (FAILED(create(adapter)) && (!triple || FAILED(create(0)))) return false;

    Field<IDirect3DDevice9*>(display, 0x468c) = device;
    device->AddRef();
    ResetCache(display);
    if (static_cast<int>(params.MultiSampleType) >= 2)
        RenderState(display, D3DRS_MULTISAMPLEANTIALIAS, TRUE);
    const bool stencil = mode->stencilBits && !os->GetOptions()->Get("DisableStencil");
    Field<bool>(display, 0x1077) = stencil;
    Field<unsigned char>(Field<void*>(display, 0x54), 0xa0) &= 0xf7;
    Field<unsigned>(display, 0x4c) = stencil ? mode->stencilBits : 0;
    return true;
}

void __cdecl DefaultStateSetup(Display* display)
{
    ResetCache(display);
    Field<float>(Field<void*>(display, 0x54), 0x114) = 999.3f;
    D3DMATRIX view{};
    view._11 = view._22 = view._44 = 1.0f;
    view._33 = -1.0f;
    CachedDevice(display)->SetTransform(D3DTS_VIEW, &view);
    view._33 = 1.0f;
    for (unsigned i = 0; i < 8; ++i) Field<D3DMATRIX>(display, 0x19dc + i * 0x40) = view;
}

}

void ResetCache(Display* display)
{
    // Retail clears sixteen texture slots over eight bindings plus the shader and material
    // prefix, so the diffuse color ends up zero, not the initial white.
    auto* bytes = reinterpret_cast<unsigned char*>(display);
    std::memset(bytes + 0x1c18, 0, 0x4688 - 0x1c18);
    auto& render = Field<DWORD[256]>(display, 0x1c18);
    auto& stages = Field<DWORD[8][64]>(display, 0x2018);
    auto& samplers = Field<DWORD[16][64]>(display, 0x2818);
    auto& fvf = Field<DWORD>(display, 0x3844);
    fvf = D3DFVF_XYZ;
    for (auto state : renderDefaults) render[state.id] = state.value;
    for (unsigned i = 0; i < 8; ++i) {
        auto& stage = stages[i];
        stage[D3DTSS_COLOROP] = stage[D3DTSS_ALPHAOP] = D3DTOP_DISABLE;
        stage[D3DTSS_COLORARG1] = stage[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
        stage[D3DTSS_TEXCOORDINDEX] = i;
        stage[D3DTSS_RESULTARG] = D3DTA_CURRENT;
    }
    for (auto& sampler : samplers) {
        sampler[D3DSAMP_ADDRESSU] = sampler[D3DSAMP_ADDRESSV] = sampler[D3DSAMP_ADDRESSW] = D3DTADDRESS_WRAP;
        sampler[D3DSAMP_MAGFILTER] = sampler[D3DSAMP_MINFILTER] = D3DTEXF_POINT;
        sampler[D3DSAMP_MAXANISOTROPY] = 1;
    }
    for (auto& light : Field<D3DLIGHT9[32]>(display, 0x3968)) {
        light.Type = D3DLIGHT_DIRECTIONAL;
        light.Direction.z = 1.0f;
    }

    auto& replay = Field<bool>(display, 0x4688);
    replay = true;
    for (auto state : renderDefaults) RenderState(display, state.id, render[state.id]);
    for (unsigned i = 0; i < 8; ++i) {
        for (auto state : stageOrder) StageState(display, i, state, stages[i][state]);
        CachedDevice(display)->SetTexture(i, Field<IDirect3DBaseTexture9*>(display, 0x3818 + i * 4));
    }
    for (unsigned i = 0; i < 16; ++i)
        for (unsigned state = 1; state <= 13; ++state) SamplerState(display, i, state, samplers[i][state]);
    CachedDevice(display)->SetPixelShader(Field<IDirect3DPixelShader9*>(display, 0x3838));
    CachedDevice(display)->SetVertexShader(Field<IDirect3DVertexShader9*>(display, 0x383c));
    auto& declaration = Field<IDirect3DVertexDeclaration9*>(display, 0x3840);
    declaration = nullptr;
    CachedDevice(display)->SetFVF(fvf);
    fvf = 0;
    CachedDevice(display)->SetVertexDeclaration(declaration);
    replay = false;
}

void InstallDevice(void** slots)
{
    slots[151] = reinterpret_cast<void*>(CreateDevice);
    slots[154] = reinterpret_cast<void*>(DefaultStateSetup);
}

}
