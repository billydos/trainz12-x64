#define CINTERFACE
#include <d3d9.h>

#include "LocalVtable.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

using Word = std::uintptr_t;
static_assert(sizeof(Word) == 4);
using Constructor = void(__thiscall*)(void*);
using Copy = void*(__thiscall*)(void*, const void*);
using Method = void(__cdecl*)(void*);
using Getter = void*(__cdecl*)(const void*);
using Surface = IDirect3DSurface9*(__cdecl*)(const void*, unsigned, unsigned);
using Texture = std::array<Word, 0x6c / 4>;

HMODULE original, local, renderSystem;
unsigned checks;
std::vector<Word> trace;

void Require(bool condition, const char* label)
{
    ++checks;
    if (!condition) {
        std::printf("FAIL: %s\n", label);
        std::exit(1);
    }
}

template <class Function>
Function Proc(HMODULE module, const char* name)
{
    const auto address = GetProcAddress(module, name);
    Require(address != nullptr, name);
    if (module == local) Require(address != GetProcAddress(original, name), name);
    return reinterpret_cast<Function>(address);
}

template <class Function>
Function Slot(HMODULE module, const Texture& object, unsigned index, const char* name)
{
    const auto table = reinterpret_cast<void* const*>(object[0]);
    const Function entry = reinterpret_cast<Function>(table[index]);
    Require(entry == Proc<Function>(original, name), name);
    return module == original ? entry : Proc<Function>(module, name);
}

IDirect3D9Vtbl apiTable{};
IDirect3DDevice9Vtbl deviceTable{};
IDirect3DTexture9Vtbl textureTable{};
IDirect3DCubeTexture9Vtbl cubeTable{};
IDirect3DSurface9Vtbl surfaceTable{};
IDirect3D9 api{&apiTable};
IDirect3DDevice9 device{&deviceTable};
IDirect3DTexture9 color{&textureTable}, depth{&textureTable};
IDirect3DCubeTexture9 cube{&cubeTable};
IDirect3DSurface9 surface{&surfaceTable};
std::array<unsigned char, 160> pixels;
Word display[0x1be8 / 4]{};
void* displaySlots[144]{};
float maximum;
int failure;

bool __cdecl Query(const void*, int capability)
{
    trace.push_back(capability);
    return capability == 11 && failure != 4;
}

float __cdecl MaxAnisotropy(const void*)
{
    trace.push_back(10);
    const float result = maximum;
    maximum += 0.5f;
    return result;
}

template <class Interface>
ULONG WINAPI Release(Interface* resource)
{
    trace.push_back(reinterpret_cast<Word>(resource));
    return 0;
}

HRESULT WINAPI CreateTexture(IDirect3DDevice9*, UINT width, UINT height, UINT levels, DWORD usage,
                             D3DFORMAT format, D3DPOOL pool, IDirect3DTexture9** result, HANDLE* shared)
{
    trace.insert(trace.end(), {23, width, height, levels, usage, Word(format), Word(pool), Word(shared)});
    const bool isDepth = usage == D3DUSAGE_DEPTHSTENCIL;
    if (failure == (isDepth ? 2 : 1)) return E_FAIL;
    if (failure != 3) *result = isDepth ? &depth : &color;
    return S_FALSE;
}

HRESULT WINAPI CreateCube(IDirect3DDevice9*, UINT edge, UINT levels, DWORD usage, D3DFORMAT format,
                          D3DPOOL pool, IDirect3DCubeTexture9** result, HANDLE* shared)
{
    trace.insert(trace.end(), {25, edge, levels, usage, Word(format), Word(pool), Word(shared)});
    if (failure == 1) return E_FAIL;
    if (failure != 3) *result = &cube;
    return S_FALSE;
}

void PrepareDevice()
{
    apiTable.Release = Release<IDirect3D9>;
    apiTable.GetAdapterIdentifier = [](IDirect3D9*, UINT adapter, DWORD flags, D3DADAPTER_IDENTIFIER9* info) {
        trace.insert(trace.end(), {5, adapter, flags});
        *info = {};
        std::memcpy(info->Description, "Test adapter", sizeof("Test adapter"));
        return S_OK;
    };
    apiTable.CheckDeviceFormat = [](IDirect3D9*, UINT, D3DDEVTYPE, D3DFORMAT, DWORD, D3DRESOURCETYPE, D3DFORMAT) {
        return S_OK;
    };
    deviceTable.GetDirect3D = [](IDirect3DDevice9*, IDirect3D9** result) {
        trace.push_back(6);
        *result = &api;
        return S_OK;
    };
    deviceTable.GetDeviceCaps = [](IDirect3DDevice9*, D3DCAPS9* caps) {
        *caps = {};
        caps->TextureCaps = D3DPTEXTURECAPS_MIPCUBEMAP;
        return S_OK;
    };
    deviceTable.GetDisplayMode = [](IDirect3DDevice9*, UINT, D3DDISPLAYMODE* mode) {
        *mode = {640, 480, 60, D3DFMT_X8R8G8B8};
        return S_OK;
    };
    deviceTable.GetCreationParameters = [](IDirect3DDevice9*, D3DDEVICE_CREATION_PARAMETERS* parameters) {
        trace.push_back(9);
        *parameters = {3, D3DDEVTYPE_HAL, nullptr, 0};
        return S_OK;
    };
    deviceTable.CreateTexture = CreateTexture;
    deviceTable.CreateCubeTexture = CreateCube;
    textureTable.Release = Release<IDirect3DTexture9>;
    textureTable.GetSurfaceLevel = [](IDirect3DTexture9* buffer, UINT level, IDirect3DSurface9** result) {
        trace.insert(trace.end(), {Word(buffer), level});
        if (level == 7) return E_FAIL;
        *result = &surface;
        return S_OK;
    };
    cubeTable.Release = Release<IDirect3DCubeTexture9>;
    cubeTable.GetCubeMapSurface = [](IDirect3DCubeTexture9*, D3DCUBEMAP_FACES face, UINT level,
                                     IDirect3DSurface9** result) {
        trace.insert(trace.end(), {Word(&cube), Word(face), level});
        if (level == 7) return E_FAIL;
        *result = &surface;
        return S_OK;
    };
    surfaceTable.LockRect = [](IDirect3DSurface9*, D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) {
        trace.insert(trace.end(), {13, Word(area), flags});
        *locked = {37, pixels.data()};
        return S_OK;
    };
    surfaceTable.UnlockRect = [](IDirect3DSurface9*) {
        trace.push_back(14);
        return S_OK;
    };
    display[0] = Word(displaySlots);
    display[0xf04 / 4] = Word(&api);
    display[0xf08 / 4] = Word(&device);
    displaySlots[7] = reinterpret_cast<void*>(Query);
    displaySlots[10] = reinterpret_cast<void*>(MaxAnisotropy);
    const auto base = reinterpret_cast<unsigned char*>(original);
    Require(Proc<void*>(original, "??_7DisplayTextureDirectX9@Jet@@6B@") == base + 0x1448c, "61388 texture table");
    const auto slots = reinterpret_cast<void* const*>(base + 0x14dfc);
    Require(slots[143] == base + 0x95b0, "61388 InitializeFormats slot");
    displaySlots[143] = slots[143];
    using InitializeFormats = void(__cdecl*)(void*, const void*);
    reinterpret_cast<InitializeFormats>(displaySlots[143])(display, nullptr);
}

void Descriptor(HMODULE module)
{
    const auto table = Proc<void**>(module, "??_7DisplayDescriptorDirectX9@Jet@@6B@");
    const Constructor ctor = Proc<Constructor>(module, "??0DisplayDescriptorDirectX9@Jet@@QAE@XZ");
    const Constructor dtor = Proc<Constructor>(module, "??1DisplayDescriptorDirectX9@Jet@@UAE@XZ");
    const Copy assign = Proc<Copy>(module, "??4DisplayDescriptorDirectX9@Jet@@QAEAAV01@ABV01@@Z");
    const Method destroy = Proc<Method>(module, "?Destroy@DisplayDescriptorDirectX9@Jet@@QAAXXZ");
    using Initialize = void(__cdecl*)(void*, void*);
    const Initialize initialize = Proc<Initialize>(module, "?Initialize@DisplayDescriptorDirectX9@Jet@@QAAXPAVDisplayDirectX9@2@@Z");
    const auto cache = *Proc<int**>(GetModuleHandleA("KernelStandard_7c.dll"), "?cache@PString@Jet@@0PAVPStringCache@2@A");
    Require(cache != nullptr, "PString cache");
    const int refs = cache[1];
    Word source[9], copy[9], assigned[9];
    std::memset(source, 0xcd, sizeof(source));
    ctor(source);
    Require(source[0] == Word(table) && LocalVtableLength(module, table) == 1, "descriptor vptr");
    Require(source[1] == 5 && !source[7] && !source[8], "descriptor ctor");
    trace.insert(trace.end(), source + 1, source + 9);
    initialize(source, display);
    const auto text = [&](unsigned index) {
        return source[index] ? reinterpret_cast<const char*>(source[index]) + 0x18 : "";
    };
    Require(!std::strcmp(text(2), "DirectX") && !std::strcmp(text(3), "9.000000") &&
            !std::strcmp(text(5), "Unknown") && !std::strcmp(text(6), "Test adapter"), "descriptor strings");
    Require(source[4] == std::bit_cast<Word>(9.0f) && source[7] == Word(&api) && source[8] == Word(&device),
            "descriptor data");
    Proc<Copy>(module, "??0DisplayDescriptorDirectX9@Jet@@QAE@ABV01@@Z")(copy, source);
    ctor(assigned);
    Require(assign(assigned, source) == assigned, "descriptor assignment result");
    Require(!std::memcmp(copy, source, sizeof(source)) && !std::memcmp(assigned, source, sizeof(source)),
            "descriptor copies");
    trace.push_back(cache[1] - refs);
    using Delete = void*(__thiscall*)(void*, unsigned);
    reinterpret_cast<Delete>(*reinterpret_cast<void**>(copy[0]))(copy, 0);
    dtor(assigned);
    destroy(source);
    Require(!source[7] && !source[8], "descriptor release");
    destroy(source);
    dtor(source);
    Require(cache[1] == refs, "descriptor refs");
}

void Snapshot(const Texture& object)
{
    for (unsigned index = 0; index < object.size(); ++index)
        trace.push_back(index == 0x34 / 4 ? Word(object[index] != 0) : object[index]);
}

void RunTexture(HMODULE module, unsigned dimension, int formatId, int target, int fault, float requested)
{
    using Ctor = void(__thiscall*)(void*, void*);
    using Create = bool(__cdecl*)(void*, const int*, const void*, unsigned, unsigned, int, unsigned, float,
                                   int, int, int, int, int, int, const void*);
    using FormatCtor = void(__thiscall*)(void*, int);
    using TargetCtor = void(__thiscall*)(void*, int, bool, bool, bool, const void*);
    using CheckFormat = void*(__cdecl*)(void*, void*, void**, int*, int*, int*, int, int);
    using Upload = void(__cdecl*)(void*, IDirect3DSurface9*, void*, void*, int, int, int, int, int);
    using ReCreate = bool(__cdecl*)(void*, const void*);
    using Format = int(__cdecl*)(const void*);
    using Sampler = void(__cdecl*)(void*, void*);
    using Init = void(__cdecl*)(const void*, void*);
    const Ctor ctor = Proc<Ctor>(original, "??0DisplayTextureDirectX9@Jet@@QAE@PAVDisplay@1@@Z");
    const Constructor dtor = Proc<Constructor>(original, "??1DisplayTextureDirectX9@Jet@@UAE@XZ");
    const Method clear = Proc<Method>(module, "?DestroyD3DTextureBuffer@DisplayTextureDirectX9@Jet@@QAAXXZ");
    const Upload upload = Proc<Upload>(module, "?Upload@DisplayTextureDirectX9@Jet@@IAAXPAUIDirect3DSurface9@@PAVDirectXFormat@2@PAXHHHHH@Z");
    Texture source, other;
    source.fill(0xcdcdcdcd);
    other.fill(0xa5a5a5a5);
    ctor(source.data(), display);
    ctor(other.data(), display);
    const auto table = Proc<void**>(original, "??_7DisplayTextureDirectX9@Jet@@6B@");
    Require(source[0] == Word(table) && other[0] == Word(table) && LocalVtableLength(original, table) == 21,
            "texture vptr");
    Require(table[7] == Proc<void*>(original, "?Bind@DisplayTextureDirectX9@Jet@@UAA_NI_NMW4TextureWrap@2@1W4TextureFilter@2@22@Z") &&
            table[8] == Proc<void*>(original, "?Bind@DisplayTextureDirectX9@Jet@@UBA_NI@Z"), "Bind slot order");
    const Create create = Slot<Create>(original, source, 1, "?Create@DisplayTextureDirectX9@Jet@@UAA_NABUSize@2@ABVDisplayFormat@2@W4TextureDimension@2@IW4TextureAutoMip@2@IMW4TextureHint@2@W4TextureFilter@2@55W4TextureWrap@2@6ABVRenderTextureConstruct@2@@Z");
    const Format getFormat = Slot<Format>(module, source, 13, "?GetJetFormat@DisplayTextureDirectX9@Jet@@UBA?AW4DFormatId@2@XZ");
    const Sampler copySampler = Slot<Sampler>(module, other, 14, "?CopySamplerAttributesFrom@DisplayTextureDirectX9@Jet@@UAAXPAVDisplayTexture@2@@Z");
    const Method refresh = Slot<Method>(module, source, 15, "?RefreshFromChangedSettings@DisplayTextureDirectX9@Jet@@UAAXXZ");
    const Getter getApi = Slot<Getter>(module, source, 16, "?GetAPITexture@DisplayTextureDirectX9@Jet@@UBAPAXXZ");
    const Getter getBuffer = Slot<Getter>(module, source, 17, "?GetDXBuffer@DisplayTextureDirectX9@Jet@@UBAPAUIDirect3DTexture9@@XZ");
    const Getter getCube = Slot<Getter>(module, source, 18, "?GetDXCubeBuffer@DisplayTextureDirectX9@Jet@@UBAPAUIDirect3DCubeTexture9@@XZ");
    const Surface getSurface = Slot<Surface>(module, source, 19, "?GetSurface@DisplayTextureDirectX9@Jet@@UBAPAUIDirect3DSurface9@@II@Z");
    const Surface getDepth = Slot<Surface>(module, source, 20, "?GetDepthSurface@DisplayTextureDirectX9@Jet@@UBAPAUIDirect3DSurface9@@II@Z");
    Require(Proc<Getter>(module, "?GetDisplayDX9@DisplayTextureDirectX9@Jet@@IBAPAVDisplayDirectX9@2@XZ")(source.data()) == display, "display");
    Require(Proc<Getter>(module, "?GetDevice@DisplayTextureDirectX9@Jet@@IBAPAUIDirect3DDevice9@@XZ")(source.data()) == &device, "device");
    Word format[3]{}, construct[4]{};
    Proc<FormatCtor>(renderSystem, "??0DisplayFormat@Jet@@QAE@W4DFormatId@1@@Z")(format, formatId);
    Proc<TargetCtor>(renderSystem, "??0RenderTextureConstruct@Jet@@QAE@W4TextureTarget@1@_N11PBVSharedContext@1@@Z")(
        construct, target, false, false, false, nullptr);
    failure = 0;
    maximum = 6.0f;
    const int size[] = {16, 16};
    const bool created = create(source.data(), size, format, dimension, 3, 0, 1, requested,
                                0, 1, 0, 1, 2, 0, construct);
    Require(created == (dimension != 2), "retail texture setup");
    Require(getFormat(source.data()) == formatId, "Jet format");
    const Word renderTarget = source[0x34 / 4];
    Snapshot(source);
    copySampler(other.data(), nullptr);
    Snapshot(other);
    copySampler(other.data(), source.data());
    Snapshot(other);
    const Texture beforeInit = other;
    Proc<Init>(module, "?InitInstance@DisplayTextureDirectX9@Jet@@IBAXAAV12@@Z")(source.data(), other.data());
    Require(other == beforeInit, "InitInstance bare return");
    for (float limit : {4.0f, 0.25f, 16.0f}) {
        maximum = limit;
        refresh(source.data());
        Snapshot(source);
    }

    std::array<unsigned char, 64> input;
    for (unsigned index = 0; index < input.size(); ++index) input[index] = static_cast<unsigned char>(index + 1);
    void* data = input.data();
    int pitch = 6, offsetX = 0, offsetY = 0;
    const CheckFormat checkFormat = Proc<CheckFormat>(original, "?CheckFormat@DisplayTextureDirectX9@Jet@@IAAPAVDirectXFormat@2@AAVDisplayFormat@2@AAPAXAAH22HH@Z");
    void* native = checkFormat(source.data(), format, &data, &pitch, &offsetX, &offsetY, 3, 2);
    Require(native && data == input.data(), "retail format");
    pixels.fill(0xdc);
    for (int rows : {0, 2}) {
        upload(source.data(), &surface, native, data, 1, 1, 3, rows, pitch);
        trace.insert(trace.end(), pixels.begin(), pixels.end());
    }
    trace.insert(trace.end(), {Word(getApi(source.data())), Word(getBuffer(source.data())), Word(getCube(source.data()))});
    for (unsigned face = 0; face < 6; ++face) {
        const unsigned level = face == 5 ? 7 : face % 3;
        trace.push_back(Word(getSurface(source.data(), level, face)));
        trace.push_back(Word(getDepth(source.data(), level, face)));
    }
    const Copy assign = Proc<Copy>(module, "??4DisplayTextureDirectX9@Jet@@QAEAAV01@ABV01@@Z");
    if (!target) {
        Require(assign(other.data(), source.data()) == other.data(), "texture assignment");
        Snapshot(other);
    }
    clear(source.data());
    Snapshot(source);
    clear(source.data());
    if (!target) assign(other.data(), source.data());
    failure = fault;
    const Word creation[] = {64, 32, 4, 9, D3DUSAGE_RENDERTARGET, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, Word(source.data())};
    const ReCreate recreate = Proc<ReCreate>(module, "?ReCreateD3DTextureBuffer@DisplayTextureDirectX9@Jet@@QAA_NABUTextureCreationData@2@@Z");
    trace.push_back(recreate(source.data(), creation));
    Snapshot(source);
    clear(source.data());
    Snapshot(source);
    Require(source[0x34 / 4] == renderTarget, "render target ownership");
    dtor(other.data());
    dtor(source.data());
    Proc<Constructor>(renderSystem, "??1RenderTextureConstruct@Jet@@QAE@XZ")(construct);
    Require(!display[0x1be4 / 4], "texture unregistered");
}

template <class Run>
void Compare(const char* label, Run run)
{
    trace.clear();
    run(original);
    const auto expected = trace;
    trace.clear();
    run(local);
    if (trace != expected) {
        const auto diff = std::mismatch(trace.begin(), trace.end(), expected.begin(), expected.end());
        std::printf("%s: event %zu, lengths %zu/%zu\n", label, size_t(diff.first - trace.begin()),
                    trace.size(), expected.size());
        if (diff.first != trace.end() && diff.second != expected.end())
            std::printf("local %08x, original %08x\n", *diff.first, *diff.second);
    }
    Require(trace == expected, label);
}

}

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::printf("usage: diff_rdx9_texture <bin dir>\n");
        return 2;
    }
    SetDllDirectoryA(argv[1]);
    const std::string dir = argv[1];
    original = LoadLibraryA((dir + "\\RenderDirectX9_7c_orig.dll").c_str());
    local = LoadLibraryA((dir + "\\RenderDirectX9_7c.dll").c_str());
    renderSystem = GetModuleHandleA("RenderSystem_7c.dll");
    if (!original || !local || !renderSystem) {
        std::printf("cannot load the modules from %s (%lu)\n", argv[1], GetLastError());
        return 2;
    }
    PrepareDevice();
    Compare("descriptor", Descriptor);
    for (unsigned dimension : {0u, 1u, 2u, 3u}) {
        for (int target : {0, 3}) {
            for (int fault = 0; fault <= 4; ++fault) {
                const int formats[] = {1, 5, 8, 13, 10};
                const float requests[] = {8.0f, 0.5f, 4.0f, std::bit_cast<float>(0x7f800123u), 16.0f};
                char label[80];
                std::snprintf(label, sizeof(label), "dimension %u, target %d, format %d, fault %d",
                              dimension, target, formats[fault], fault);
                Compare(label, [&](HMODULE module) {
                    RunTexture(module, dimension, formats[fault], target, fault, requests[fault]);
                });
            }
        }
    }
    std::printf("%u checks, 0 mismatches\n", checks);
    return 0;
}
