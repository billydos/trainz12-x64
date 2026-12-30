#define CINTERFACE
#include "../graphics/RenderDirectX9_7c/DisplayCaps.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace {
using namespace Jet;
using Image = std::array<unsigned char, 0x46a0>;
static_assert(sizeof(void*) == 4 && sizeof(D3DCAPS9) == 0x130);

struct Call {
    Image display;
    unsigned slot;
    UINT index;
    D3DDEVTYPE type;
    D3DFORMAT adapter;
    DWORD usage;
    D3DRESOURCETYPE resource;
    D3DFORMAT format;
    bool operator==(const Call&) const = default;
};

struct Results {
    HRESULT atoc, color, depth;
};

IDirect3D9Vtbl apiTable{};
IDirect3DDevice9Vtbl deviceTable{};
IDirect3D9 api{&apiTable};
IDirect3DDevice9 device{&deviceTable};
alignas(8) Image image;
D3DCAPS9 caps{};
Results results;
std::vector<Call> trace;
const void* retail;
unsigned pass, calls;
void* const* slots;
unsigned queries;
bool reuseCaps;

void Require(bool condition, const char* label)
{
    if (!condition) {
        std::printf("FAIL: case %u, call %zu, %s\n", pass, trace.size(), label);
        std::exit(1);
    }
}

bool RetailInitialize(Display* display, const Options* options)
{
    bool result;
    __asm {
        mov esi, display
        push options
        call dword ptr [retail]
        add esp, 4
        mov result, al
    }
    return result;
}

HRESULT WINAPI GetDeviceCaps(IDirect3DDevice9* self, D3DCAPS9* output)
{
    Require(self == &device && output == reinterpret_cast<D3DCAPS9*>(image.data() + 0xf18), "resident caps");
    trace.push_back({image, 7});
    if (reuseCaps) return E_FAIL;
    *output = caps;
    return pass % 5 ? S_OK : E_FAIL;
}

HRESULT WINAPI GetDisplayMode(IDirect3DDevice9* self, UINT chain, D3DDISPLAYMODE* mode)
{
    Require(self == &device && !chain, "display mode");
    trace.push_back({image, 8, chain});
    *mode = {1024, 768, 60, pass % 2 ? D3DFMT_X8R8G8B8 : D3DFMT_R5G6B5};
    return pass % 3 ? S_OK : E_FAIL;
}

HRESULT WINAPI GetCreationParameters(IDirect3DDevice9* self, D3DDEVICE_CREATION_PARAMETERS* parameters)
{
    Require(self == &device, "creation parameters");
    trace.push_back({image, 9});
    *parameters = {pass + 1, pass % 2 ? D3DDEVTYPE_REF : D3DDEVTYPE_HAL, nullptr, 0};
    return pass % 4 ? S_OK : E_FAIL;
}

HRESULT WINAPI CheckDeviceFormat(IDirect3D9* self, UINT index, D3DDEVTYPE type, D3DFORMAT adapter, DWORD usage,
                                 D3DRESOURCETYPE resource, D3DFORMAT format)
{
    Require(self == &api, "format API");
    trace.push_back({image, 10, index, type, adapter, usage, resource, format});
    if (format == D3DFMT_A8R8G8B8) return results.color;
    if (format == D3DFMT_D24S8) return results.depth;
    return results.atoc;
}

void CompareExtensions(Display* display)
{
    const auto check = reinterpret_cast<decltype(&DX9CheckExtension)>(slots[7]);
    for (int id = -1; id <= 33; ++id) {
        if (check(display, id) != DX9CheckExtension(display, id)) {
            std::printf("extension %d: ", id);
            Require(false, "extension response");
        }
        ++queries;
    }
}

void Compare(const char* command = "", Results response = {}, bool reuse = false)
{
    ++pass;
    OS os("caps", "", nullptr, nullptr);
    auto* options = os.GetOptions();
    if (*command) options->ProcessRaw(command);
    results = response;
    reuseCaps = reuse;
    if (!reuse) image.fill(pass % 2 ? 0x5a : 0xa5);
    *reinterpret_cast<OS**>(image.data() + 0x44) = &os;
    image[0x1077] = pass & 1;
    *reinterpret_cast<IDirect3D9**>(image.data() + 0xf04) = &api;
    *reinterpret_cast<IDirect3DDevice9**>(image.data() + 0xf08) = &device;
    auto* display = reinterpret_cast<Display*>(image.data());
    const Image initial = image;
    trace.clear();
    Require(RetailInitialize(display, options), "retail return");
    Require(trace.size() == 5 || trace.size() == 6, "retail call count");
    const auto expectedCalls = trace;
    const Image expected = image;
    image = initial;
    trace.clear();
    Require(DX9InitializeCaps(display, options), "local return");
    if (image != expected) {
        for (unsigned offset = 0; offset < image.size(); ++offset) {
            if (image[offset] != expected[offset])
                std::printf("display+0x%x: retail %02x, local %02x\n", offset, expected[offset], image[offset]);
        }
        Require(false, "display bytes");
    }
    Require(trace == expectedCalls, "COM order, arguments and display state at each call");
    calls += static_cast<unsigned>(trace.size());
    CompareExtensions(display);
}

void CompareLimits()
{
    Compare();
    caps.TextureOpCaps = 0xfbfe;
    Compare();
    for (unsigned bit = 0; bit < 32; ++bit) {
        caps.TextureOpCaps = ~(1u << bit);
        Compare();
    }
    for (DWORD lights : {0u, 1u, 31u, 32u, 33u, 0x7fffffffu, 0x80000000u, ~0u}) {
        caps.MaxActiveLights = lights;
        caps.MaxStreams = lights;
        caps.MaxTextureBlendStages = lights;
        caps.MaxSimultaneousTextures = 32;
        Compare();
        caps.MaxTextureBlendStages = 32;
        caps.MaxSimultaneousTextures = lights;
        Compare();
    }
    for (DWORD bits = 0; bits < 32; ++bits) {
        caps.MaxVertexBlendMatrices = 3 + (bits & 1);
        caps.MaxVertexBlendMatrixIndex = bits & 2 ? 48 : 47;
        caps.MaxVertexShaderConst = bits & 4 ? 96 : 95;
        caps.VertexShaderVersion = bits & 8 ? D3DVS_VERSION(1, 1) : D3DVS_VERSION(1, 0);
        caps.PixelShaderVersion = bits & 16 ? D3DPS_VERSION(1, 1) : D3DPS_VERSION(1, 0);
        Compare();
    }
}

void CompareAnisotropy()
{
    caps.RasterCaps = D3DPRASTERCAPS_ANISOTROPY;
    caps.MaxAnisotropy = 16;
    Compare("-maxAnisotropy=3.25");
    Require(*reinterpret_cast<const float*>(image.data() + 0x1bdc) == 3.25f &&
            *reinterpret_cast<const float*>(image.data() + 0x1be0) == 16.0f, "fractional option below device limit");
    Compare("", {}, true);
    Require(*reinterpret_cast<const float*>(image.data() + 0x1bdc) == 16.0f, "reuse caps without option");
    const auto set = reinterpret_cast<decltype(&DX9SetMaxAnisotropy)>(slots[11]);
    const auto get = reinterpret_cast<decltype(&DX9MaxAnisotropy)>(slots[10]);
    auto* display = reinterpret_cast<Display*>(image.data());
    for (float level : {-1.0f, 0.0f, 1.0f, 3.25f, 16.0f, 16.01f, std::numeric_limits<float>::infinity(),
                        std::numeric_limits<float>::quiet_NaN()}) {
        const Image initial = image;
        set(display, level);
        const Image expected = image;
        const float value = get(display);
        image = initial;
        DX9SetMaxAnisotropy(display, level);
        Require(image == expected && DX9MaxAnisotropy(display) == value, "anisotropy setter and getter");
    }
    for (DWORD raster : {0L, D3DPRASTERCAPS_ANISOTROPY}) {
        caps.RasterCaps = raster;
        for (DWORD maximum : {0u, 1u, 2u, 16u, 0x1000001u, 0x80000081u, ~0u}) {
            caps.MaxAnisotropy = maximum;
            for (const char* command : {"", "-maxAnisotropy=bad", "-maxAnisotropy=-1", "-maxAnisotropy=0.999",
                                        "-maxAnisotropy=1", "-maxAnisotropy=1.5", "-maxAnisotropy=15.999",
                                        "-maxAnisotropy=16", "-maxAnisotropy=32"})
                Compare(command);
        }
    }
    unsigned short original;
    __asm fnstcw original
    for (unsigned short mode : {0x400, 0x800, 0xc00}) {
        const unsigned short control = (original & ~0xc00) | mode;
        __asm fldcw control
        for (DWORD maximum : {0x1000001u, 0x7fffffffu, 0x80000081u, ~0u}) {
            caps.MaxAnisotropy = maximum;
            Compare();
        }
    }
    __asm fldcw original
}

void CompareProbes()
{
    Compare("-DisableDXMutex");
    Compare("-NoConcurrentContexts");
    for (DWORD version : {0x102u, 0x103u, 0x104u, 0x1ffu, 0x200u, 0x2ffu, 0x300u}) {
        caps.VertexShaderVersion = version;
        caps.PixelShaderVersion = version;
        Compare();
    }
    constexpr HRESULT codes[] = {S_OK, S_FALSE, D3DERR_NOTAVAILABLE};
    for (DWORD version : {0x300u, 0xfffe02ffu, 0xfffe0300u, 0xffff0100u, ~0u}) {
        caps.PixelShaderVersion = version;
        for (HRESULT atoc : codes)
            for (HRESULT color : codes)
                for (HRESULT depth : codes) {
                    Compare("", {atoc, color, depth});
                    Compare("", {S_OK, depth, color}, true);
                }
    }
    std::mt19937 next(61388);
    for (unsigned index = 0; index < 512; ++index) {
        caps.PrimitiveMiscCaps = next();
        caps.Caps2 = next();
        caps.StencilCaps = next();
        caps.TextureOpCaps = next();
        caps.RasterCaps = next();
        caps.TextureCaps = next();
        caps.VertexProcessingCaps = next();
        caps.DevCaps2 = next();
        caps.MaxStreams = next();
        caps.MaxActiveLights = next();
        caps.MaxTextureBlendStages = next();
        caps.MaxSimultaneousTextures = next();
        caps.MaxVertexBlendMatrices = next();
        caps.MaxVertexBlendMatrixIndex = next();
        caps.VertexShaderVersion = next();
        caps.MaxVertexShaderConst = next();
        caps.PixelShaderVersion = index % 2 ? next() : D3DPS_VERSION(2, 0);
        caps.MaxAnisotropy = next();
        Compare("-maxAnisotropy=4.25", {codes[next() % 3], codes[next() % 3], codes[next() % 3]});
    }
}

}

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::printf("usage: diff_rdx9_caps <bin dir>\n");
        return 2;
    }
    SetDllDirectoryA(argv[1]);
    HMODULE module = LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c_orig.dll").c_str());
    if (!module) {
        std::printf("cannot load retail RenderDirectX9 from %s (%lu)\n", argv[1], GetLastError());
        return 2;
    }
    const auto* base = reinterpret_cast<const unsigned char*>(module);
    Require(reinterpret_cast<const void*>(GetProcAddress(module, "??_7DisplayTextureDirectX9@Jet@@6B@"))
                == base + 0x1448c, "61388 texture vtable");
    Require(!std::memcmp(base + 0xbd54, "\x8b\xf1\x57\xe8\x84\x91\xff\xff\x83\xc4\x04\x84\xc0", 13) &&
            !std::memcmp(base + 0x5225, "\xb0\x01\x83\xc4\x28\xc3", 6), "61388 caps call and return");
    retail = base + 0x4ee0;
    slots = reinterpret_cast<void* const*>(base + 0x14dfc);
    Require(slots[7] == base + 0x5b20 && slots[10] == base + 0xdad0 && slots[11] == base + 0xc5f0,
            "61388 extension and anisotropy slots");
    deviceTable.GetDeviceCaps = GetDeviceCaps;
    deviceTable.GetDisplayMode = GetDisplayMode;
    deviceTable.GetCreationParameters = GetCreationParameters;
    apiTable.CheckDeviceFormat = CheckDeviceFormat;
    trace.reserve(6);
    CompareLimits();
    CompareAnisotropy();
    CompareProbes();
    FreeLibrary(module);
    std::printf("DX9 caps: %u initializations, %u COM calls, %u extension queries, 0 mismatches\n",
                pass, calls, queries);
    return 0;
}
