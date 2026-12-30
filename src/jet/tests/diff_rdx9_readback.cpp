#define CINTERFACE
#include <d3d9.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

using Word = std::uintptr_t;
static_assert(sizeof(Word) == 4);
using Texture = std::array<Word, 0x6c / 4>;
using GetBitmap = Word*(__thiscall*)(const void*, unsigned, unsigned, void*, int);
using Destructor = void(__thiscall*)(void*);
using Delete = void(__cdecl*)(void*);
constexpr char symbol[] = "?GetBitmap@DisplayTextureDirectX9@Jet@@UBEPAVBitmap@2@IIAAVDisplayFormat@2@W4DFormatId@2@@Z";
GetBitmap original, local;
Destructor destroyBitmap;
Delete freeBitmap;

enum class Fault { None, NoSource, NoTexture, NoSurface, WithPointers, CopyError, CopyFalse, LockError, LockFalse };

struct Scenario {
    D3DFORMAT native = D3DFMT_A8R8G8B8;
    int as = 0;
    unsigned width = 8, height = 8;
    unsigned dimension = 0, level = 0, face = 0, depth = 0;
    int firstLevel = 2, target = -1;
    Fault fault = Fault::None;
};

IDirect3DDevice9Vtbl deviceTable{};
IDirect3DTexture9Vtbl textureTable{};
IDirect3DCubeTexture9Vtbl cubeTable{};
IDirect3DSurface9Vtbl surfaceTable{};
IDirect3DDevice9 device{&deviceTable};
IDirect3DTexture9 texture{&textureTable}, staging{&textureTable};
IDirect3DCubeTexture9 cube{&cubeTable};
IDirect3DSurface9 source{&surfaceTable}, destination{&surfaceTable};
D3DSURFACE_DESC sourceDesc, destinationDesc;
constexpr int sourcePitch = 80, destinationPitch = 64;
std::array<unsigned char, sourcePitch * 16> input;
std::array<unsigned char, destinationPitch * 16> output;
Word display[0xf0c / 4]{};
constexpr std::array<Word, 3> untouched{0xcdcdcdcd, 0x12345678, 0xabcdef01};
std::array<Word, 3> format;
std::vector<Word> trace;
Fault fault;
const char* scenario = "setup";
const char* side = "fixture";
unsigned cases;

void Require(bool condition, const char* message)
{
    if (!condition) {
        std::printf("FAIL: %s (%s): %s\n", scenario, side, message);
        std::exit(1);
    }
}

template <class Function>
Function Proc(HMODULE module, const char* name)
{
    const auto address = GetProcAddress(module, name);
    Require(address != nullptr, name);
    return reinterpret_cast<Function>(address);
}

template <class Interface>
ULONG WINAPI Release(Interface* resource)
{
    trace.insert(trace.end(), {2, Word(resource)});
    return 0;
}

HRESULT GetSurface(bool fromTexture, IDirect3DSurface9** result)
{
    if (fault == (fromTexture ? Fault::NoSource : Fault::NoSurface)) return S_OK;
    *result = fromTexture ? &source : &destination;
    return fault == Fault::WithPointers ? E_FAIL : S_OK;
}

void PrepareDevice()
{
    display[0xf08 / 4] = Word(&device);
    for (unsigned index = 0; index < input.size(); ++index)
        input[index] = static_cast<unsigned char>(index * 17 + index / sourcePitch);
    deviceTable.Release = Release<IDirect3DDevice9>;
    deviceTable.CreateTexture = [](IDirect3DDevice9*, UINT width, UINT height, UINT levels, DWORD usage,
                                   D3DFORMAT native, D3DPOOL pool, IDirect3DTexture9** result, HANDLE* shared) {
        trace.insert(trace.end(), {23, width, height, levels, usage, Word(native), Word(pool), Word(shared), format[0]});
        if (fault == Fault::NoTexture) return S_OK;
        if (fault == Fault::CopyError && destinationDesc.Width) return E_FAIL;
        Require(width <= 16 && height <= 16, "staging extent");
        destinationDesc = {native, D3DRTYPE_SURFACE, usage, pool, D3DMULTISAMPLE_NONE, 0, width, height};
        *result = &staging;
        return fault == Fault::WithPointers ? E_FAIL : S_OK;
    };
    deviceTable.GetRenderTargetData = [](IDirect3DDevice9*, IDirect3DSurface9* from, IDirect3DSurface9* to) {
        trace.insert(trace.end(), {32, Word(from), Word(to)});
        return S_FALSE;
    };
    textureTable.Release = Release<IDirect3DTexture9>;
    textureTable.GetSurfaceLevel = [](IDirect3DTexture9* buffer, UINT level, IDirect3DSurface9** result) {
        trace.insert(trace.end(), {18, Word(buffer), level});
        return GetSurface(buffer == &texture, result);
    };
    cubeTable.GetCubeMapSurface = [](IDirect3DCubeTexture9* buffer, D3DCUBEMAP_FACES face, UINT level,
                                     IDirect3DSurface9** result) {
        trace.insert(trace.end(), {18, Word(buffer), Word(face), level});
        return GetSurface(true, result);
    };
    surfaceTable.AddRef = [](IDirect3DSurface9* surface) {
        trace.insert(trace.end(), {1, Word(surface)});
        return 2ul;
    };
    surfaceTable.Release = Release<IDirect3DSurface9>;
    surfaceTable.GetDevice = [](IDirect3DSurface9* surface, IDirect3DDevice9** result) {
        trace.insert(trace.end(), {3, Word(surface)});
        *result = &device;
        return S_OK;
    };
    surfaceTable.GetDesc = [](IDirect3DSurface9* surface, D3DSURFACE_DESC* desc) {
        trace.insert(trace.end(), {12, Word(surface), format[0]});
        *desc = surface == &source ? sourceDesc : destinationDesc;
        return fault == Fault::WithPointers ? E_FAIL : S_OK;
    };
    surfaceTable.LockRect = [](IDirect3DSurface9* surface, D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) {
        trace.insert(trace.end(), {13, Word(surface), flags, Word(area != nullptr)});
        Require(!area, "whole-surface lock");
        if (surface == &source) {
            if (fault == Fault::CopyError) return E_FAIL;
            *locked = {sourcePitch, input.data()};
        } else {
            *locked = {destinationPitch, output.data()};
            if (flags == D3DLOCK_READONLY) {
                if (fault == Fault::LockError) return E_FAIL;
                if (fault == Fault::LockFalse) return S_FALSE;
            }
        }
        return S_OK;
    };
    surfaceTable.UnlockRect = [](IDirect3DSurface9* surface) {
        trace.insert(trace.end(), {14, Word(surface)});
        return S_OK;
    };
}

void CheckBitmap(Word* bitmap, unsigned id)
{
    const unsigned width = bitmap[0], height = bitmap[1], bytes = bitmap[0x40 / 4];
    Require(width == sourceDesc.Width && height == sourceDesc.Height, "bitmap extent");
    Require(!bitmap[2] && bitmap[3] && (bitmap[7] & 0xff) == 1, "owned bitmap without palette");
    const auto* pixels = reinterpret_cast<const unsigned char*>(bitmap[3]);
    if (id == 1) {
        Require(bitmap[4] == width * 4 && bitmap[5] == 4 && bitmap[6] == 2 && bytes == width * 4 * height,
                "ARGB bitmap layout");
        for (unsigned row = 0; row < height; ++row) {
            const auto* line = pixels + row * bitmap[4];
            Require(!std::memcmp(line, output.data() + row * destinationPitch, width * 4), "padded staging row");
            if (sourceDesc.Format == D3DFMT_A8R8G8B8)
                Require(!std::memcmp(line, input.data() + row * sourcePitch, width * 4), "ARGB source row");
        }
    } else {
        const unsigned blockBytes = id == 10 ? 8 : 16;
        const unsigned blocks = (std::max)(1u, width / 4) * (std::max)(1u, height / 4);
        Require(!bitmap[4] && !bitmap[5] && bitmap[6] == 5 && bytes == blocks * blockBytes, "DXT bitmap layout");
        Require(!std::memcmp(pixels, output.data(), bytes), "contiguous DXT copy including padding");
    }
    trace.insert(trace.end(), pixels, pixels + bytes);
    destroyBitmap(bitmap);
    freeBitmap(bitmap);
}

void Run(GetBitmap read, const Scenario& test, unsigned id)
{
    side = read == original ? "original" : "local";
    trace.clear();
    format = untouched;
    fault = test.fault;
    output.fill(0xdc);
    const bool renderTarget = fault == Fault::CopyFalse;
    sourceDesc = {test.native, D3DRTYPE_SURFACE, renderTarget ? D3DUSAGE_RENDERTARGET : 0u,
                  renderTarget ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED, D3DMULTISAMPLE_NONE, 0,
                  (std::max)(1u, test.width >> test.level), (std::max)(1u, test.height >> test.level)};
    destinationDesc = {};
    Word construct[4]{0, Word(test.target)};
    Texture object{};
    object[0x0c / 4] = Word(display);
    object[0x10 / 4] = test.width;
    object[0x14 / 4] = test.height;
    object[0x18 / 4] = test.dimension;
    object[0x1c / 4] = test.depth;
    object[0x20 / 4] = 4;
    object[0x2c / 4] = 4;
    object[0x34 / 4] = test.target < 0 ? 0 : Word(construct);
    object[0x3c / 4] = Word(&texture);
    object[0x40 / 4] = Word(&cube);
    object[0x4c / 4] = Word(test.firstLevel);
    const Texture before = object;
    Word* bitmap = read(object.data(), test.level, test.face, format.data(), test.as);
    Require(object == before, "texture state changed");
    Require(id ? (format[0] & 0xff) == id : format == untouched, "output format");
    Require(bool(bitmap) == (id && (fault == Fault::None || fault == Fault::WithPointers)), "bitmap result");
    trace.insert(trace.end(), format.begin(), format.end());
    if (bitmap) CheckBitmap(bitmap, id);
}

void Compare(const char* label, const Scenario& test, unsigned id = 1)
{
    scenario = label;
    Run(original, test, id);
    const auto expected = trace;
    Run(local, test, id);
    if (trace != expected) {
        const auto diff = std::mismatch(trace.begin(), trace.end(), expected.begin(), expected.end());
        std::printf("First difference at %zu, lengths %zu/%zu\n", size_t(diff.first - trace.begin()),
                    trace.size(), expected.size());
        if (diff.first != trace.end() && diff.second != expected.end())
            std::printf("local %08x, original %08x\n", *diff.first, *diff.second);
        Require(false, "COM trace, format or pixels");
    }
    ++cases;
}

}

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::printf("usage: diff_rdx9_readback <bin dir>\n");
        return 2;
    }
    Require(LoadLibraryExA("d3dx9_42.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32) != nullptr, "system D3DX9");
    SetDllDirectoryA(argv[1]);
    const std::string dir = argv[1];
    const HMODULE reference = LoadLibraryA((dir + "\\RenderDirectX9_7c_orig.dll").c_str());
    const HMODULE replacement = LoadLibraryA((dir + "\\RenderDirectX9_7c.dll").c_str());
    const HMODULE kernel = GetModuleHandleA("KernelStandard_7c.dll");
    Require(reference && replacement && kernel, "fixture modules");
    original = Proc<GetBitmap>(reference, symbol);
    local = Proc<GetBitmap>(replacement, symbol);
    Require(Word(original) == Word(reference) + 0xf080, "61388 GetBitmap RVA");
    MEMORY_BASIC_INFORMATION region{};
    Require(VirtualQuery(reinterpret_cast<const void*>(local), &region, sizeof(region)) &&
            region.AllocationBase == replacement, "GetBitmap must be local");
    destroyBitmap = Proc<Destructor>(kernel, "??1Bitmap@Jet@@QAE@XZ");
    freeBitmap = Proc<Delete>(kernel, "?Delete@Alloc@Jet@@SAXPAX@Z");
    PrepareDevice();
    Compare("unloaded", {.firstLevel = -1}, 0);
    Compare("mip limit", {.level = 4}, 0);
    Compare("depth limit", {.face = 2, .depth = 2}, 0);
    Compare("render target", {.target = 3}, 0);
    Compare("volume", {.dimension = 2}, 0);
    Compare("cube face limit", {.dimension = 1, .face = 6}, 0);
    Compare("null source", {.fault = Fault::NoSource}, 0);
    Compare("padded ARGB", {.as = 1, .face = 9});
    Compare("non-square mip", {.width = 16, .level = 1, .target = 0});
    Compare("1D mip", {.height = 1, .dimension = 3, .level = 2});
    Compare("last cube face", {.dimension = 1, .level = 1, .face = 5, .depth = 6});
    Compare("RGB565 to ARGB", {.native = D3DFMT_R5G6B5, .as = 10});
    Compare("forced ARGB", {.native = D3DFMT_DXT5, .as = 1});
    Compare("DXT1", {.native = D3DFMT_DXT1}, 10);
    Compare("DXT2 requests ARGB staging", {.native = D3DFMT_DXT2, .fault = Fault::NoTexture});
    Compare("DXT3 cube", {.native = D3DFMT_DXT3, .as = 12, .dimension = 1, .face = 3}, 11);
    Compare("DXT5", {.native = D3DFMT_DXT5}, 12);
    Compare("small DXT1 mip", {.native = D3DFMT_DXT1, .level = 2}, 10);
    Compare("ignore HRESULT with outputs", {.native = D3DFMT_DXT3, .fault = Fault::WithPointers}, 11);
    Compare("null staging texture", {.native = D3DFMT_DXT5, .fault = Fault::NoTexture}, 12);
    Compare("null staging surface", {.fault = Fault::NoSurface});
    Compare("D3DX error", {.fault = Fault::CopyError});
    Compare("D3DX S_FALSE", {.fault = Fault::CopyFalse});
    Compare("lock error", {.fault = Fault::LockError});
    Compare("lock S_FALSE", {.fault = Fault::LockFalse});
    std::printf("%u readback cases, 0 mismatches\n", cases);
    return 0;
}
