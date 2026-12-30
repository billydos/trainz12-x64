#define CINTERFACE
#include <d3d9.h>

#include "LocalVtable.h"
#include "rdx9_private.h"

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
using Ctor = void(__thiscall*)(void*, void*);
using Create = bool(__cdecl*)(void*, const int*, const void*, unsigned, unsigned, int, unsigned, float,
                              int, int, int, int, int, int, const void*);
using FormatCtor = void(__thiscall*)(void*, int);
using TargetCtor = void(__thiscall*)(void*, int, bool, bool, bool, const void*);
using CheckFormat = void*(__cdecl*)(void*, void*, void**, int*, int*, int*, int, int);
constexpr char createName[] = "?Create@DisplayTextureDirectX9@Jet@@UAA_NABUSize@2@ABVDisplayFormat@2@W4TextureDimension@2@IW4TextureAutoMip@2@IMW4TextureHint@2@W4TextureFilter@2@55W4TextureWrap@2@6ABVRenderTextureConstruct@2@@Z";
constexpr char checkName[] = "?CheckFormat@DisplayTextureDirectX9@Jet@@IAAPAVDirectXFormat@2@AAVDisplayFormat@2@AAPAXAAH22HH@Z";

HMODULE original, local, renderSystem;
HMODULE active;
unsigned capsQueries;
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
    Require(entry == Proc<Function>(module, name), name);
    return entry;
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
IDirect3DTexture9 sourceTexture{&textureTable};
IDirect3DCubeTexture9 sourceCube{&cubeTable};
IDirect3DSurface9 sourceSurface{&surfaceTable}, backBuffer{&surfaceTable}, staging{&surfaceTable};
constexpr int surfacePitch = 64;
std::array<unsigned char, surfacePitch * 10> inputBytes, outputBytes;
D3DFORMAT surfaceFormat;
std::array<unsigned char, 160> pixels;
Word display[0x4690 / 4]{};
void* displaySlots[144]{};
D3DCAPS9 deviceCaps{};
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

void __cdecl Unbind(const void*, unsigned stage)
{
    trace.insert(trace.end(), {40, stage});
}

template <class Interface>
HRESULT WINAPI SetAutoFilter(Interface* resource, D3DTEXTUREFILTERTYPE filter)
{
    trace.insert(trace.end(), {14, Word(resource), Word(filter)});
    return E_FAIL;
}

HRESULT SurfaceResult(bool source, UINT level, IDirect3DSurface9** result)
{
    if (level == 7) return E_FAIL;
    if (failure == 5) return S_FALSE;
    *result = source ? &sourceSurface : &surface;
    return failure == 6 ? E_FAIL : S_OK;
}

void PrepareDevice(bool autogen)
{
    deviceCaps.TextureCaps = D3DPTEXTURECAPS_MIPCUBEMAP;
    if (autogen) {
        deviceCaps.Caps2 = D3DCAPS2_CANAUTOGENMIPMAP;
        deviceCaps.TextureCaps = D3DPTEXTURECAPS_MIPVOLUMEMAP;
        deviceCaps.TextureFilterCaps = D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MINFPYRAMIDALQUAD;
        deviceCaps.TextureAddressCaps = D3DPTADDRESSCAPS_BORDER;
    }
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
        ++capsQueries;
        *caps = deviceCaps;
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
    deviceTable.SetTexture = [](IDirect3DDevice9*, DWORD stage, IDirect3DBaseTexture9* buffer) {
        trace.insert(trace.end(), {65, stage, Word(buffer)});
        return E_FAIL;
    };
    deviceTable.SetSamplerState = [](IDirect3DDevice9*, DWORD stage, D3DSAMPLERSTATETYPE type, DWORD value) {
        trace.insert(trace.end(), {69, stage, Word(type), value});
        return E_FAIL;
    };
    textureTable.Release = Release<IDirect3DTexture9>;
    textureTable.SetAutoGenFilterType = SetAutoFilter<IDirect3DTexture9>;
    textureTable.GetSurfaceLevel = [](IDirect3DTexture9* buffer, UINT level, IDirect3DSurface9** result) {
        trace.insert(trace.end(), {Word(buffer), level});
        return SurfaceResult(buffer == &sourceTexture, level, result);
    };
    cubeTable.Release = Release<IDirect3DCubeTexture9>;
    cubeTable.SetAutoGenFilterType = SetAutoFilter<IDirect3DCubeTexture9>;
    cubeTable.GetCubeMapSurface = [](IDirect3DCubeTexture9* buffer, D3DCUBEMAP_FACES face, UINT level,
                                     IDirect3DSurface9** result) {
        trace.insert(trace.end(), {Word(buffer), Word(face), level});
        return SurfaceResult(buffer == &sourceCube, level, result);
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
    std::memcpy(display + 0xf18 / 4, &deviceCaps, sizeof(deviceCaps));
    displaySlots[7] = reinterpret_cast<void*>(Query);
    displaySlots[10] = reinterpret_cast<void*>(MaxAnisotropy);
    displaySlots[40] = reinterpret_cast<void*>(Unbind);
    const auto base = reinterpret_cast<unsigned char*>(original);
    Require(Proc<void*>(original, "??_7DisplayTextureDirectX9@Jet@@6B@") == base + 0x1448c, "61388 texture table");
    const auto slots = reinterpret_cast<void* const*>(base + 0x14dfc);
    Require(slots[9] == base + 0x5e10, "61388 conversion target slot");
    displaySlots[9] = slots[9];
    Require(slots[143] == base + 0x95b0, "61388 InitializeFormats slot");
    displaySlots[143] = slots[143];
    using InitializeFormats = void(__cdecl*)(void*, const void*);
    reinterpret_cast<InitializeFormats>(displaySlots[143])(display, nullptr);
}

void PrepareTransfers()
{
    for (unsigned index = 0; index < inputBytes.size(); ++index)
        inputBytes[index] = static_cast<unsigned char>(index * 17 + index / surfacePitch);
    display[0x28c / 4] = 12;
    display[0x290 / 4] = 10;
    deviceTable.Release = Release<IDirect3DDevice9>;
    deviceTable.GetBackBuffer = [](IDirect3DDevice9*, UINT chain, UINT index, D3DBACKBUFFER_TYPE type,
                                   IDirect3DSurface9** result) {
        trace.insert(trace.end(), {18, chain, index, Word(type)});
        *result = &backBuffer;
        return S_OK;
    };
    deviceTable.CreateOffscreenPlainSurface = [](IDirect3DDevice9*, UINT width, UINT height, D3DFORMAT format,
                                                 D3DPOOL pool, IDirect3DSurface9** result, HANDLE* shared) {
        trace.insert(trace.end(), {36, width, height, Word(format), Word(pool), Word(shared)});
        *result = &staging;
        return S_OK;
    };
    deviceTable.GetRenderTargetData = [](IDirect3DDevice9*, IDirect3DSurface9* from, IDirect3DSurface9* to) {
        trace.insert(trace.end(), {32, Word(from), Word(to)});
        return failure == 8 ? E_FAIL : S_OK;
    };
    surfaceTable.AddRef = [](IDirect3DSurface9* buffer) {
        trace.insert(trace.end(), {1, Word(buffer)});
        return 2ul;
    };
    surfaceTable.Release = Release<IDirect3DSurface9>;
    surfaceTable.GetDevice = [](IDirect3DSurface9* buffer, IDirect3DDevice9** result) {
        trace.insert(trace.end(), {3, Word(buffer)});
        *result = &device;
        return S_OK;
    };
    surfaceTable.GetDesc = [](IDirect3DSurface9* buffer, D3DSURFACE_DESC* desc) {
        trace.insert(trace.end(), {12, Word(buffer)});
        const bool frame = buffer == &backBuffer || buffer == &staging;
        const auto pool = buffer == &backBuffer ? D3DPOOL_DEFAULT
                        : buffer == &staging ? D3DPOOL_SYSTEMMEM : D3DPOOL_MANAGED;
        *desc = {surfaceFormat, D3DRTYPE_SURFACE, 0, pool, D3DMULTISAMPLE_NONE, 0,
                 frame ? 12u : 8u, frame ? 10u : 8u};
        return S_OK;
    };
    surfaceTable.LockRect = [](IDirect3DSurface9* buffer, D3DLOCKED_RECT* locked, const RECT* area, DWORD flags) {
        trace.insert(trace.end(), {13, Word(buffer), flags, Word(area != nullptr)});
        auto* data = buffer == &surface ? outputBytes.data() : inputBytes.data();
        if (area) {
            trace.insert(trace.end(), {Word(area->left), Word(area->top), Word(area->right), Word(area->bottom)});
            data += surfacePitch * area->top + 4 * area->left;
        }
        *locked = {surfacePitch, data};
        return S_OK;
    };
    surfaceTable.UnlockRect = [](IDirect3DSurface9* buffer) {
        trace.insert(trace.end(), {14, Word(buffer)});
        return S_OK;
    };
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
    Require(object[0] == Word(Proc<void*>(active, "??_7DisplayTextureDirectX9@Jet@@6B@")), "module texture vptr");
    for (unsigned index = 1; index < object.size(); ++index)
        trace.push_back(index == 0x34 / 4 ? Word(object[index] != 0) : object[index]);
}

void Lifetime(HMODULE module)
{
    const auto ctor = Proc<Ctor>(module, "??0DisplayTextureDirectX9@Jet@@QAE@PAVDisplay@1@@Z");
    const auto copy = Proc<Copy>(module, "??0DisplayTextureDirectX9@Jet@@QAE@ABV01@@Z");
    const auto destroy = Proc<Constructor>(module, "??1DisplayTextureDirectX9@Jet@@UAE@XZ");
    const auto cubeSupport = Proc<int*>(module, "?mipCubeMapSupport@DisplayTextureDirectX9@Jet@@1HA");
    const auto volumeSupport = Proc<int*>(module, "?mipVolumeMapSupport@DisplayTextureDirectX9@Jet@@1HA");
    const auto autoSupport = Proc<bool*>(module, "?canAutoMip@DisplayTextureDirectX9@Jet@@1_NA");
    Require(*cubeSupport == -1 && *volumeSupport == -1 && !*autoSupport, "uninitialized capabilities");
    Texture source, other, clone;
    source.fill(0xcdcdcdcd);
    other.fill(0xabcdabcd);
    clone.fill(0x12121212);
    capsQueries = 0;
    ctor(source.data(), display);
    Require(capsQueries == 1, "first texture queries the device");
    Require(*cubeSupport == !!(deviceCaps.TextureCaps & D3DPTEXTURECAPS_MIPCUBEMAP) &&
            *volumeSupport == !!(deviceCaps.TextureCaps & D3DPTEXTURECAPS_MIPVOLUMEMAP) &&
            *autoSupport == !!(deviceCaps.Caps2 & D3DCAPS2_CANAUTOGENMIPMAP), "capability exports");
    Snapshot(source);
    ctor(other.data(), display);
    Snapshot(other);
    copy(clone.data(), source.data());
    Snapshot(clone);
    Require(capsQueries == 1, "cached capabilities");
    destroy(clone.data());
    destroy(other.data());
    destroy(source.data());
}

void BindTexture(HMODULE module, Texture& source)
{
    using ShortBind = bool(__cdecl*)(const void*, unsigned);
    using LongBind = bool(__cdecl*)(void*, unsigned, bool, float, int, int, int, int, int);
    const LongBind settings = Slot<LongBind>(module, source, 7, "?Bind@DisplayTextureDirectX9@Jet@@UAA_NI_NMW4TextureWrap@2@1W4TextureFilter@2@22@Z");
    const ShortBind bind = Slot<ShortBind>(module, source, 8, "?Bind@DisplayTextureDirectX9@Jet@@UBA_NI@Z");
    Word* cache = display + 0x1c14 / 4;
    std::fill_n(cache, 0x2a78 / 4, 0);
    cache[0x2a78 / 4] = Word(&device);
    maximum = 5.0f;
    for (Word force : {0u, 0u, 1u}) {
        cache[0x2a74 / 4] = force;
        trace.push_back(bind(source.data(), 3));
        Snapshot(source);
    }
    cache[0x2a74 / 4] = 0;
    for (bool keep : {false, true}) {
        for (float level : {-1.0f, 0.0f, 1.0f, 3.0f, 6.25f, 20.0f, std::bit_cast<float>(0x7fc01234u)}) {
            trace.push_back(settings(source.data(), 1, keep, level, 0, 2, 0, 1, 0));
            Snapshot(source);
            trace.push_back(bind(source.data(), 1));
        }
        trace.push_back(settings(source.data(), 2, keep, 1.0f, 1, 0, 2, 2, 2));
        Snapshot(source);
        trace.push_back(settings(source.data(), 2, keep, -1.0f, 2, 1, 3, 4, 5));
        Snapshot(source);
    }
    trace.insert(trace.end(), cache + 0xc04 / 4, cache + 0x1c04 / 4 + 16);
}

void RunTexture(HMODULE module, unsigned dimension, int formatId, int target, int fault, float requested)
{
    using Upload = void(__cdecl*)(void*, IDirect3DSurface9*, void*, void*, int, int, int, int, int);
    using ReCreate = bool(__cdecl*)(void*, const void*);
    using Format = int(__cdecl*)(const void*);
    using Sampler = void(__cdecl*)(void*, void*);
    using Init = void(__cdecl*)(const void*, void*);
    const Ctor ctor = Proc<Ctor>(module, "??0DisplayTextureDirectX9@Jet@@QAE@PAVDisplay@1@@Z");
    const Constructor dtor = Proc<Constructor>(module, "??1DisplayTextureDirectX9@Jet@@UAE@XZ");
    const Method clear = Proc<Method>(module, "?DestroyD3DTextureBuffer@DisplayTextureDirectX9@Jet@@QAAXXZ");
    const Upload upload = Proc<Upload>(module, "?Upload@DisplayTextureDirectX9@Jet@@IAAXPAUIDirect3DSurface9@@PAVDirectXFormat@2@PAXHHHHH@Z");
    Texture source, other;
    source.fill(0xcdcdcdcd);
    other.fill(0xa5a5a5a5);
    ctor(source.data(), display);
    ctor(other.data(), display);
    const auto table = Proc<void**>(module, "??_7DisplayTextureDirectX9@Jet@@6B@");
    Require(source[0] == Word(table) && other[0] == Word(table) && LocalVtableLength(module, table) == 21,
            "texture vptr");
    Require(table[7] == Proc<void*>(module, "?Bind@DisplayTextureDirectX9@Jet@@UAA_NI_NMW4TextureWrap@2@1W4TextureFilter@2@22@Z") &&
            table[8] == Proc<void*>(module, "?Bind@DisplayTextureDirectX9@Jet@@UBA_NI@Z"), "Bind slot order");
    const Create create = Slot<Create>(module, source, 1, createName);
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
    const CheckFormat checkFormat = Proc<CheckFormat>(module, checkName);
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
    BindTexture(module, source);
    dtor(other.data());
    dtor(source.data());
    Proc<Constructor>(renderSystem, "??1RenderTextureConstruct@Jet@@QAE@XZ")(construct);
    Require(!display[0x1be4 / 4], "texture unregistered");
}

void Formats(HMODULE module)
{
    Texture source{};
    Proc<Ctor>(module, "??0DisplayTextureDirectX9@Jet@@QAE@PAVDisplay@1@@Z")(source.data(), display);
    const CheckFormat check = Proc<CheckFormat>(module, checkName);
    const FormatCtor init = Proc<FormatCtor>(renderSystem, "??0DisplayFormat@Jet@@QAE@W4DFormatId@1@@Z");
    for (int id = 0; id <= 28; ++id) {
        Word format[3]{};
        init(format, id ? id : 1);
        if (!id) format[0] &= ~0xffu;
        std::array<unsigned char, 64> input;
        for (unsigned index = 0; index < input.size(); ++index) input[index] = static_cast<unsigned char>(index * 17);
        void* data = input.data();
        int pitch = 6, left = 2, top = 1;
        const auto* native = static_cast<const Word*>(check(source.data(), format, &data, &pitch, &left, &top, 4, 2));
        trace.insert(trace.end(), {format[0], format[1], format[2], Word(pitch), Word(left), Word(top),
                                   Word(data != input.data()), Word(native != nullptr)});
        if (native) trace.insert(trace.end(), native, native + 8);
        if (native && data != input.data()) {
            const auto* converted = static_cast<const unsigned char*>(data);
            trace.insert(trace.end(), converted, converted + 8 * native[3]);
        }
    }
    Proc<void(__cdecl*)()>(renderSystem, "?FlushScratchBuffer@Jet@@YAXXZ")();
    Proc<Constructor>(module, "??1DisplayTextureDirectX9@Jet@@UAE@XZ")(source.data());
}

Texture* __cdecl CreateInstanceTexture(void* owner)
{
    const auto allocate = Proc<void*(__cdecl*)(unsigned)>(GetModuleHandleA("KernelStandard_7c.dll"),
                                                         "?New@Alloc@Jet@@SAPAXI@Z");
    auto* texture = static_cast<Texture*>(allocate(sizeof(Texture)));
    texture->fill(0xcacacaca);
    Proc<Ctor>(active, "??0DisplayTextureDirectX9@Jet@@QAE@PAVDisplay@1@@Z")(texture, owner);
    return texture;
}

void CheckInstance(HMODULE module, Texture& source)
{
    using Instance = Texture*(__cdecl*)(const void*);
    using Delete = void*(__thiscall*)(void*, unsigned);
    displaySlots[38] = reinterpret_cast<void*>(CreateInstanceTexture);
    const auto make = Slot<Instance>(module, source, 10,
        "?CreateInstance@DisplayTextureDirectX9@Jet@@UBAPAVDisplayTexture@2@XZ");
    const Texture before = source;
    for (int fault : {0, 1, 5, 6}) {
        failure = fault;
        outputBytes.fill(0xdc);
        Texture* instance = make(source.data());
        Require((instance != nullptr) == (fault != 1), "instance creation result");
        if (instance) {
            Snapshot(*instance);
            trace.insert(trace.end(), outputBytes.begin(), outputBytes.end());
            const auto dispose = reinterpret_cast<Delete*>(instance->front())[0];
            dispose(instance, 1);
        }
        Require(before == source, "CreateInstance preserves source");
    }
    failure = 0;
}

void Transfers(HMODULE module, unsigned dimension)
{
    using Load = bool(__cdecl*)(void*, unsigned, void*, const void*, unsigned);
    using SubLoad = bool(__cdecl*)(void*, unsigned, const int*, void*, const void*, unsigned);
    using Frame = bool(__cdecl*)(void*, unsigned, const int*, const int*, unsigned);
    using CopyMip = void(__cdecl*)(void*, void*, int, void*, int);
    Texture target{};
    void* object = target.data();
    Proc<Ctor>(module, "??0DisplayTextureDirectX9@Jet@@QAE@PAVDisplay@1@@Z")(object, display);
    const Load load = Slot<Load>(module, target, 3, "?Load@DisplayTextureDirectX9@Jet@@UAA_NIAAVDisplayFormat@2@ABVBitmap@2@I@Z");
    const SubLoad sub = Slot<SubLoad>(module, target, 4, "?SubLoad@DisplayTextureDirectX9@Jet@@UAA_NIABURect@2@AAVDisplayFormat@2@ABVBitmap@2@I@Z");
    const Frame frame = Slot<Frame>(module, target, 5, "?SubloadFromFrame@DisplayTextureDirectX9@Jet@@UAA_NIABUPoint@2@ABURect@2@I@Z");
    const CopyMip copy = Slot<CopyMip>(module, target, 9, "?CopyMipToMip@DisplayTextureDirectX9@Jet@@UAAXPAVDisplayTexture@2@H0H@Z");
    const FormatCtor init = Proc<FormatCtor>(renderSystem, "??0DisplayFormat@Jet@@QAE@W4DFormatId@1@@Z");
    Word format[3]{}, construct[4]{};
    init(format, 1);
    Proc<TargetCtor>(renderSystem, "??0RenderTextureConstruct@Jet@@QAE@W4TextureTarget@1@_N11PBVSharedContext@1@@Z")(
        construct, 0, false, false, false, nullptr);
    const int size[] = {8, 8}, point[] = {2, 1}, area[] = {1, 2, 3, 2}, outside[] = {2, 1, 3, 4};
    Word bitmap[0x44 / 4]{8, 8, 0, Word(inputBytes.data()), 40};
    Word tile[0x44 / 4]{3, 2, 0, Word(inputBytes.data()), 16};
    const auto observe = [&](bool result) {
        trace.insert(trace.end(), {Word(result), format[0], format[1], format[2]});
        Snapshot(target);
        trace.insert(trace.end(), outputBytes.begin(), outputBytes.end());
        outputBytes.fill(0xdc);
        target[0x2c / 4] |= 4;
    };
    outputBytes.fill(0xdc);
    surfaceFormat = D3DFMT_A8R8G8B8;
    failure = 0;
    maximum = 6.0f;
    observe(load(object, 0, format, bitmap, 0));
    observe(sub(object, 0, area, format, tile, 0));
    observe(frame(object, 0, point, area, 0));
    const Create create = Slot<Create>(module, target, 1, createName);
    Require(create(object, size, format, dimension, 4, 1, 1, 1.0f, 0, 1, 0, 1, 2, 0, construct), "transfer setup");
    observe(load(object, 4, format, nullptr, 2));
    observe(sub(object, 4, outside, format, nullptr, 2));
    observe(load(object, 1, format, nullptr, 3));
    const bool loaded = load(object, 0, format, bitmap, 4);
    Require(loaded && !std::memcmp(outputBytes.data() + surfacePitch, inputBytes.data() + 40, 32),
            "D3DX padded bitmap row");
    observe(loaded);
    bitmap[4] = 0;
    observe(load(object, 0, format, bitmap, 5));
    bitmap[3] = 0;
    observe(load(object, 1, format, bitmap, 1));
    bitmap[3] = Word(inputBytes.data());
    observe(sub(object, 1, outside, format, tile, 2));
    observe(sub(object, 1, area, format, tile, 2));
    const unsigned offset = area[1] * surfacePitch + area[0] * 4;
    const bool updated = sub(object, 0, area, format, tile, 5);
    Require(updated && !std::memcmp(outputBytes.data() + offset + surfacePitch, inputBytes.data() + 16, 12),
            "D3DX subrectangle row");
    observe(updated);
    const int negative[] = {-1, 0, 3, 2};
    observe(sub(object, 0, negative, format, tile, 1));
    for (int fault : {5, 6}) {
        failure = fault;
        observe(load(object, 0, format, bitmap, 1));
        observe(sub(object, 0, area, format, tile, 3));
        observe(frame(object, 0, point, area, 4));
    }
    failure = 0;
    init(format, 6);
    bitmap[4] = 24;
    observe(load(object, 0, format, bitmap, 0));
    Proc<void(__cdecl*)()>(renderSystem, "?FlushScratchBuffer@Jet@@YAXXZ")();
    for (int id : {10, 12}) {
        init(format, id);
        surfaceFormat = id == 10 ? D3DFMT_DXT1 : D3DFMT_DXT5;
        observe(load(object, 0, format, bitmap, 2));
        observe(sub(object, 0, area, format, tile, 3));
    }
    init(format, 1);
    surfaceFormat = D3DFMT_A8R8G8B8;
    const int full[] = {0, 0, 0, 2}, offscreen[] = {11, 1};
    for (Word orientation : {0u, 8u}) {
        display[0x1070 / 4] = orientation;
        const bool copied = frame(object, 0, point, area, 2);
        const int row = orientation ? point[1] : 10 - point[1] - area[3];
        Require(copied && !std::memcmp(outputBytes.data() + offset, inputBytes.data() + row * surfacePitch + 8, 12),
                "D3DX frame orientation");
        observe(copied);
        observe(frame(object, 0, point, full, 3));
        observe(frame(object, 1, point, outside, 4));
        observe(frame(object, 0, offscreen, area, 5));
    }
    failure = 8;
    observe(frame(object, 1, point, area, 1));
    failure = 0;
    display[0x1070 / 4] = 0;
    Texture source = target;
    if (dimension == 1) source[0x40 / 4] = Word(&sourceCube);
    else source[0x3c / 4] = Word(&sourceTexture);
    CheckInstance(module, source);
    target[0x4c / 4] = Word(-1);
    for (int level : {2, 0, 3, 7}) {
        outputBytes.fill(0xdc);
        copy(source.data(), source.data(), level == 3 ? 7 : 1, object, level);
        if (level == 2 && dimension != 3)
            Require(!std::memcmp(outputBytes.data(), inputBytes.data(), 32), "D3DX mip direction");
        Snapshot(source);
        Snapshot(target);
        trace.insert(trace.end(), outputBytes.begin(), outputBytes.end());
    }
    Proc<Constructor>(module, "??1DisplayTextureDirectX9@Jet@@UAE@XZ")(object);
    Proc<Constructor>(renderSystem, "??1RenderTextureConstruct@Jet@@QAE@XZ")(construct);
}

void Registry(const std::vector<Texture>& textures)
{
    const auto* head = reinterpret_cast<const Word*>(display[0x1be4 / 4]);
    const auto* chunk = head;
    unsigned seen = 0;
    if (chunk) {
        do {
            const auto* next = reinterpret_cast<const Word*>(chunk[0]);
            Require(next[1] == Word(chunk) && chunk[2] && chunk[2] <= 10, "registry links and count");
            trace.push_back(chunk[2]);
            for (unsigned item = 0; item < chunk[2]; ++item) {
                const Word* entry = chunk + 3 + item * 8;
                const auto owner = std::find_if(textures.begin(), textures.end(), [entry](const Texture& object) {
                    return entry[7] == Word(object.data());
                });
                ++seen;
                Require(owner != textures.end() && seen <= textures.size(), "registry owner");
                trace.insert(trace.end(), entry, entry + 7);
                trace.push_back(Word(owner - textures.begin()));
            }
            chunk = next;
        } while (chunk != head);
    }
    trace.push_back(seen);
}

void Resources(HMODULE module, unsigned dimension, int target, int fault, unsigned count)
{
    const Ctor ctor = Proc<Ctor>(module, "??0DisplayTextureDirectX9@Jet@@QAE@PAVDisplay@1@@Z");
    const Constructor dtor = Proc<Constructor>(module, "??1DisplayTextureDirectX9@Jet@@UAE@XZ");
    const FormatCtor init = Proc<FormatCtor>(renderSystem, "??0DisplayFormat@Jet@@QAE@W4DFormatId@1@@Z");
    Word construct[4]{};
    Proc<TargetCtor>(renderSystem, "??0RenderTextureConstruct@Jet@@QAE@W4TextureTarget@1@_N11PBVSharedContext@1@@Z")(
        construct, target, false, false, false, nullptr);
    std::vector<Texture> textures(count);
    maximum = 5.0f;
    failure = fault;
    for (unsigned index = 0; index < count; ++index) {
        Texture& source = textures[index];
        source.fill(0xcdcdcdcd);
        ctor(source.data(), display);
        const Create create = Slot<Create>(module, source, 1, createName);
        Word format[3]{};
        const int id = index % 20;
        init(format, id ? id : 1);
        if (!id) format[0] &= ~0xffu;
        const int size[] = {index == 25 ? 13 : 16, index == 24 ? 8 : 16};
        const float levels[] = {0.0f, 0.5f, 1.0f, 7.0f, std::bit_cast<float>(0x7f800123u)};
        const bool ok = create(source.data(), size, format, dimension, index % 5, index % 4, 7,
                               levels[index % 5], index == 8, 2, 2, 2, index % 3, (index + 1) % 3, construct);
        trace.insert(trace.end(), {Word(ok), format[0]});
        Snapshot(source);
        if (index == 0 || index == 3 || index == 7) BindTexture(module, source);
    }
    Registry(textures);
    for (unsigned remaining = count; remaining; --remaining) {
        const unsigned index = remaining % 2 ? remaining / 2 : count - remaining / 2;
        Texture& source = textures[index];
        const Method destroy = Slot<Method>(module, source, 2, "?Destroy@DisplayTextureDirectX9@Jet@@UAAXXZ");
        destroy(source.data());
        Snapshot(source);
        Registry(textures);
        destroy(source.data());
        Snapshot(source);
        dtor(source.data());
    }
    Proc<Constructor>(renderSystem, "??1RenderTextureConstruct@Jet@@QAE@XZ")(construct);
    Require(!display[0x1be4 / 4], "empty registry");
}

template <class Run>
void Compare(const char* label, Run run)
{
    trace.clear();
    active = original;
    run(original);
    const auto expected = trace;
    trace.clear();
    active = local;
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
        std::printf("usage: diff_rdx9_texture <bin dir> [autogen]\n");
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
    PrepareDevice(argc > 2 && std::strcmp(argv[2], "autogen") == 0);
    Require(InitializeLocalDX9Formats(argv[1], display), "local InitializeFormats (matching linker map)");
    Compare("descriptor", Descriptor);
    Compare("texture lifetime", Lifetime);
    std::memset(display + 0xf18 / 4, 0, sizeof(deviceCaps));
    Compare("format conversion", Formats);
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
                std::snprintf(label, sizeof(label), "resources: dimension %u, target %d, fault %d",
                              dimension, target, fault);
                Compare(label, [&](HMODULE module) {
                    Resources(module, dimension, target, fault, fault ? 4 : 26);
                });
            }
        }
    }
    PrepareTransfers();
    for (unsigned dimension : {0u, 1u, 3u}) {
        char label[48];
        std::snprintf(label, sizeof(label), "surface transfers: dimension %u", dimension);
        Compare(label, [&](HMODULE module) { Transfers(module, dimension); });
    }
    std::printf("%u checks, 0 mismatches\n", checks);
    return 0;
}
