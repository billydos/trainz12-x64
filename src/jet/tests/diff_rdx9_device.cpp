#define CINTERFACE
#include <jet/Texture.h>
#include <d3d9.h>
#include "rdx9_private.h"

#include <array>
#include <cstdlib>
#include <vector>

namespace {
using namespace Jet;
using Image = std::array<unsigned char, 0x46a0>;
using Mode = std::array<unsigned, 8>;
using Create = bool(__cdecl*)(Display*, const Mode*);
using Defaults = void(__cdecl*)(Display*);
static_assert(sizeof(void*) == 4 && sizeof(D3DPRESENT_PARAMETERS) == 56);

struct Scenario {
    DWORD caps;
    unsigned sync, samples, failures;
    bool triple, windowed, reference;
    int perfAdapter;
    HRESULT capsResult;
    const char* options;
};

IDirect3D9Vtbl apiTable{};
IDirect3DDevice9Vtbl deviceTable{};
IDirect3D9 api{&apiTable};
IDirect3DDevice9 device{&deviceTable};
alignas(8) Image image;
alignas(8) std::array<unsigned char, 0x120> state;
HWND window;
Scenario scenario;
unsigned pass, attempts, calls;
std::vector<DWORD> trace;

void Require(bool condition, const char* label)
{
    if (!condition) {
        std::printf("FAIL: DX9 device case %u, word %zu: %s\n", pass, trace.size(), label);
        std::exit(1);
    }
}

template <class T>
T& At(unsigned offset)
{
    return *reinterpret_cast<T*>(image.data() + offset);
}

void Record(unsigned slot, DWORD a = 0, DWORD b = 0, DWORD c = 0)
{
    ++calls;
    trace.insert(trace.end(), {slot, a, b, c, image[0x4688], At<DWORD>(0x3844)});
}

void Append(const void* data, size_t size)
{
    const auto offset = trace.size();
    trace.resize(offset + size / sizeof(DWORD));
    std::memcpy(trace.data() + offset, data, size);
}

HRESULT WINAPI CreateDevice(IDirect3D9* self, UINT index, D3DDEVTYPE type, HWND handle, DWORD flags,
                            D3DPRESENT_PARAMETERS* params, IDirect3DDevice9** result)
{
    Require(self == &api && handle == window && result == &At<IDirect3DDevice9*>(0xf08), "create arguments");
    Record(16, index, type, flags);
    Append(params, sizeof(*params));
    Append(image.data() + 0x1998, 0x44);
    if (++attempts <= scenario.failures) {
        params->BackBufferCount = 1;
        params->BackBufferWidth += 3;
        return D3DERR_NOTAVAILABLE;
    }
    if (scenario.samples == 8) params->MultiSampleType = D3DMULTISAMPLE_NONE;
    *result = &device;
    return S_FALSE;
}

void SetCallbacks()
{
    apiTable.GetDeviceCaps = [](IDirect3D9*, UINT adapter, D3DDEVTYPE type, D3DCAPS9* caps) {
        Record(14, adapter, type);
        caps->DevCaps = scenario.caps;
        return scenario.capsResult;
    };
    apiTable.GetAdapterCount = [](IDirect3D9*) { Record(4); return 3u; };
    apiTable.GetAdapterIdentifier = [](IDirect3D9*, UINT i, DWORD flags, D3DADAPTER_IDENTIFIER9* id) {
        Record(5, i, flags);
        std::strcpy(id->Description, i == scenario.perfAdapter ? "NVIDIA PerfHUD adapter" : "display");
        return S_OK;
    };
    apiTable.CreateDevice = CreateDevice;
    deviceTable.AddRef = [](IDirect3DDevice9* self) {
        Require(self == &device && At<IDirect3DDevice9*>(0x468c) == self, "cached device before AddRef");
        Record(1);
        return 2ul;
    };
    deviceTable.SetRenderState = [](IDirect3DDevice9*, D3DRENDERSTATETYPE id, DWORD value) {
        Record(57, id, value);
        if (id == D3DRS_ZENABLE) Append(image.data() + 0x1c18, 0x4688 - 0x1c18);
        return E_FAIL;
    };
    deviceTable.SetTextureStageState = [](IDirect3DDevice9*, DWORD i, D3DTEXTURESTAGESTATETYPE id, DWORD value) {
        Record(67, i, id, value);
        return S_OK;
    };
    deviceTable.SetSamplerState = [](IDirect3DDevice9*, DWORD i, D3DSAMPLERSTATETYPE id, DWORD value) {
        Record(69, i, id, value);
        return S_OK;
    };
    deviceTable.SetTexture = [](IDirect3DDevice9*, DWORD i, IDirect3DBaseTexture9* texture) {
        Record(65, i, reinterpret_cast<DWORD>(texture));
        return S_OK;
    };
    deviceTable.SetPixelShader = [](IDirect3DDevice9*, IDirect3DPixelShader9* shader) {
        Record(107, reinterpret_cast<DWORD>(shader));
        return S_OK;
    };
    deviceTable.SetVertexShader = [](IDirect3DDevice9*, IDirect3DVertexShader9* shader) {
        Record(92, reinterpret_cast<DWORD>(shader));
        return S_OK;
    };
    deviceTable.SetFVF = [](IDirect3DDevice9*, DWORD fvf) { Record(89, fvf); return S_OK; };
    deviceTable.SetVertexDeclaration = [](IDirect3DDevice9*, IDirect3DVertexDeclaration9* decl) {
        Record(87, reinterpret_cast<DWORD>(decl));
        return S_OK;
    };
    deviceTable.SetTransform = [](IDirect3DDevice9*, D3DTRANSFORMSTATETYPE type, const D3DMATRIX* matrix) {
        Record(44, type);
        Append(matrix, sizeof(*matrix));
        Append(state.data() + 0x114, sizeof(float));
        return E_FAIL;
    };
}

void Compare(void* const* retail, void* const* local, const Scenario& input, bool defaults = false)
{
    ++pass;
    scenario = input;
    OS os("device", "", nullptr, nullptr);
    if (input.options) os.GetOptions()->ProcessRaw(input.options);
    Mode mode{D3DFMT_X8R8G8B8, D3DFMT_D24S8, 32, 24, input.reference ? 0u : 8u, 60, input.samples, input.reference};
    auto run = [&](void* const* slots) {
        image.fill(0xa5);
        state.fill(0xff);
        attempts = 0;
        trace.clear();
        At<HWND*>(0x40) = &window;
        At<OS*>(0x44) = &os;
        At<void*>(0x54) = state.data();
        At<int>(0x22c) = input.windowed ? 0 : 1;
        At<unsigned>(0x23c) = 1280;
        At<unsigned>(0x240) = 720;
        At<unsigned>(0x248) = 75;
        At<IDirect3D9*>(0xf04) = &api;
        At<IDirect3DDevice9*>(0xf08) = nullptr;
        At<bool>(0x1075) = input.triple;
        At<unsigned>(0x1094) = input.sync;
        At<IDirect3DDevice9*>(0x468c) = defaults ? &device : nullptr;
        At<bool>(0x4690) = input.perfAdapter >= 0;
        auto* display = reinterpret_cast<Display*>(image.data());
        if (defaults) reinterpret_cast<Defaults>(slots[154])(display);
        else trace.push_back(reinterpret_cast<Create>(slots[151])(display, &mode));
    };
    run(retail);
    const auto expected = trace;
    const auto expectedImage = image;
    const auto expectedState = state;
    run(local);
    Require(trace == expected, "COM order, arguments, cache or result");
    Require(image == expectedImage, "display bytes");
    Require(state == expectedState, "render state bytes");
}
}

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    SetDllDirectoryA(argv[1]);
    const std::string path = std::string(argv[1]) + "\\RenderDirectX9_7c";
    auto original = LoadLibraryA((path + "_orig.dll").c_str());
    auto module = LoadLibraryA((path + ".dll").c_str());
    Require(original && module, "load both renderers");
    auto* base = reinterpret_cast<unsigned char*>(original);
    auto* retail = reinterpret_cast<void* const*>(base + 0x14dfc);
    Require(retail[151] == base + 0xb950 && retail[154] == base + 0x53a0, "61388 device slots");
    auto install = reinterpret_cast<void(__cdecl*)(void**)>(DX9Private(argv[1], "?DX9InstallDisplaySlots@Jet@@"));
    Require(install != nullptr, "local renderer map");
    void* local[155]{};
    install(local);
    Require(local[151] && local[154], "local device slots");
    window = GetDesktopWindow();
    SetCallbacks();
    Compare(retail, local, {}, true);
    Compare(retail, local, {0, 0, 0, 0, false, false, false, -1, S_FALSE});
    Compare(retail, local, {0, 1, 1, 1, false, true, false, -1});
    Compare(retail, local, {0, 2, 4, 2, true, false, false, 1});
    Compare(retail, local, {D3DDEVCAPS_PUREDEVICE, 3, 4, 1, true, false, false, 2});
    Compare(retail, local, {D3DDEVCAPS_HWTRANSFORMANDLIGHT, 4, 8, 0, false, true, false, 3,
                            S_OK, "-DisableStencil -DisableDXMutex"});
    Compare(retail, local, {0, 0, 1, 0, false, false, true, -1});
    Compare(retail, local, {0, 1, 2, 0, true, true, false, -1});
    FreeLibrary(module);
    FreeLibrary(original);
    std::printf("DX9 device: %u cases, %u COM calls compared, 0 mismatches\n", pass, calls / 2);
    return 0;
}
