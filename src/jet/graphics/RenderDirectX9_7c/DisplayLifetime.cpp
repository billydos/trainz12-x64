#include "DisplayDX9.h"
#include "DisplayCaps.h"
#include "DisplayFormats.h"
#include "DisplayResources.h"
#include "../DisplayRtti.h"
#include <jet/RenderSystem.h>
#include <jet/Plugin.h>
#include <jet/VCall.h>
#include <jet/Window.h>
#include <algorithm>
#include <array>
#include <new>

using Jet::Alloc;

class StateManagerD3D9 final {
public:
    JET_HEAP_OBJECT
    virtual ~StateManagerD3D9() { if (device) device->Release(); }

    unsigned char state[0x2a74];
    IDirect3DDevice9* device = nullptr;
};
JET_LAYOUT32(sizeof(StateManagerD3D9) == 0x2a7c);

namespace Jet {
void __cdecl DX9InstallDisplaySlots(void** slots);

class DisplayDirectX9 {
public:
    static Display* Create();
};

namespace DX9 {
namespace {
using namespace DisplayRtti;

// Win32 virtual base layout: PluginInstance at +4, vtordisp at +4694, ReferenceCount at +4698.
constexpr unsigned reference = 0x4698;
constexpr int vbtable[] = {0, reference - 4};

extern const Hierarchy referenceClass, pluginClass, displayClass, dxClass;
const Base referenceBase{&typeid(ReferenceCount), 0, 0, -1, 0, 0x40, &referenceClass};
const Base pluginBase{&typeid(PluginInstance), 1, 0, -1, 0, 0x40, &pluginClass};
const Base pluginReference{&typeid(ReferenceCount), 0, 0, 0, 4, 0x50, &referenceClass};
const Base displayBase{&typeid(Display), 2, 0, -1, 0, 0x40, &displayClass};
const Base displayPlugin{&typeid(PluginInstance), 1, 4, -1, 0, 0x40, &pluginClass};
const Base displayReference{&typeid(ReferenceCount), 0, 0, 4, 4, 0x50, &referenceClass};
const Base dxBase{&typeid(DisplayDirectX9), 3, 0, -1, 0, 0x40, &dxClass};
const Base* const refBases[] = {&referenceBase};
const Base* const pluginBases[] = {&pluginBase, &pluginReference};
const Base* const bases[] = {&dxBase, &displayBase, &displayPlugin, &displayReference};
const Hierarchy referenceClass{0, 0, 1, refBases}, pluginClass{0, 0, 2, pluginBases};
const Hierarchy displayClass{0, 0, 3, bases + 1}, dxClass{0, 0, 4, bases};
const Locator primary{0, 0, 0, dxBase.type, &dxClass}, secondary{0, reference, 4, dxBase.type, &dxClass};

using Constructor = Display*(__thiscall*)(void*, bool, int);
using Destructor = void(__thiscall*)(void*);
using Init = bool(__cdecl*)(Display*, OS*);
using Open = bool(__cdecl*)(Display*, const Options*, bool);
extern "C" Constructor DX9DisplayCtor;
extern "C" Destructor DX9DisplayDtor, DX9ReferenceDtor;
extern "C" Init DX9BaseInit;
extern "C" Open DX9BaseOpen;
extern "C" void (__cdecl* DX9DeletePlugin)(void*);
extern "C" int* DX9ColorFormat;
#pragma comment(linker, "/alternatename:_DX9DisplayCtor=__imp_??0Display@Jet@@IAE@_N@Z")
#pragma comment(linker, "/alternatename:_DX9DisplayDtor=__imp_??1Display@Jet@@MAE@XZ")
#pragma comment(linker, "/alternatename:_DX9ReferenceDtor=__imp_??1ReferenceCount@Jet@@MAE@XZ")
#pragma comment(linker, "/alternatename:_DX9BaseInit=__imp_?Init@Display@Jet@@UAA_NPAVOS@2@@Z")
#pragma comment(linker, "/alternatename:_DX9BaseOpen=__imp_?Open@Display@Jet@@UAA_NPBVOptions@2@_N@Z")
#pragma comment(linker, "/alternatename:_DX9DeletePlugin=__imp_?DeleteThis@PluginInstance@Jet@@MBAXXZ")
#pragma comment(linker, "/alternatename:_DX9ColorFormat=__imp_?internalColorFormat@Display@Jet@@1W4DFormatId@2@A")

bool __cdecl Initialize(Display* d, OS* os)
{
    if (!DX9BaseInit(d, os)) return false;
    auto& library = Field<DynamicLibrary*>(d, 0xf00);
    library = os->CreateDynamicLibrary();
    if (!library->Open("d3d9")) {
        delete library;
        library = nullptr;
        return false;
    }
    void* create;
    if (!library->Import(&create, "Direct3DCreate9")) return false;
    Field<IDirect3D9*>(d, 0xf04) = reinterpret_cast<IDirect3D9*(WINAPI*)(UINT)>(create)(D3D_SDK_VERSION);
    return Field<IDirect3D9*>(d, 0xf04) != nullptr;
}

bool __fastcall WindowHook(void* self, void* event, int&)
{
    auto& msg = *static_cast<MSG*>(event);
    const auto mode = Field<int>(self, 0x22c);
    if (msg.message == WM_ACTIVATE) {
        if (LOWORD(msg.wParam)) ShowWindow(msg.hwnd, SW_RESTORE);
        else if (mode == 1 || mode == 2) VCall<bool>(self, 0x264);
    } else if (msg.message == WM_SIZE) {
        if (msg.wParam != SIZE_MINIMIZED && (Field<bool>(self, 0x49) || mode == 0)) {
            const auto area = Field<Window*>(self, 0x40)->GetClientArea();
            Field<Size>(self, 0x28c) = {area.w, area.h};
        }
        VCall<bool>(self, 0x260, false);
    }
    return false;
}

void ReadOptions(Display* d, const Options* options)
{
    if (!options) return;
    options->Get("AllowHardwareRender", Field<bool>(d, 0x1061), true);
    options->Get("AllowSoftwareRender", Field<bool>(d, 0x1062), false);
    options->Get("TripleBuffering", Field<bool>(d, 0x1075), false);
    auto& sync = Field<int>(d, 0x1094);
    if (options->Get("vSync", sync, sync)) {
        String value;
        options->Get("vSync", value);
        if (!value.Length()) sync = 1;
    }
    Field<bool>(d, 0x1076) = !options->Get("noHwTnL");
    options->Get("AllowProfiling", Field<bool>(d, 0x4690), false);
}

bool FillWhite(IDirect3DSurface9* surface, D3DFORMAT format)
{
    using Load = HRESULT(WINAPI*)(IDirect3DSurface9*, const PALETTEENTRY*, const RECT*, const void*, D3DFORMAT,
                                 UINT, const PALETTEENTRY*, const RECT*, DWORD, D3DCOLOR);
    static auto load = reinterpret_cast<Load>(D3DXProc("D3DXLoadSurfaceFromMemory"));
    const RECT area{0, 0, 1, 1};
    const DWORD white = 0xffffffff;
    const bool ok = load && SUCCEEDED(load(surface, nullptr, nullptr, &white, format, 4, nullptr, &area, 1, 0));
    surface->Release();
    return ok;
}

bool CreateDefaults(Display* d)
{
    const auto* entry = DX9FormatEntry(1);
    if (!(entry->flags & 1)) entry = entry->fallback;
    if (!entry) return false;
    auto& texture = Field<IDirect3DTexture9*>(d, 0xf0c);
    auto& cube = Field<IDirect3DCubeTexture9*>(d, 0xf10);
    IDirect3DSurface9* surface;
    const auto format = entry->format;
    if (FAILED(Device(d)->CreateTexture(1, 1, 0, 0, format, D3DPOOL_MANAGED, &texture, nullptr)) ||
        FAILED(texture->GetSurfaceLevel(0, &surface)) || !FillWhite(surface, format)) return false;
    if (FAILED(Device(d)->CreateCubeTexture(1, 0, 0, format, D3DPOOL_MANAGED, &cube, nullptr))) return false;
    for (int face = 0; face != 6; ++face)
        if (FAILED(cube->GetCubeMapSurface(static_cast<D3DCUBEMAP_FACES>(face), 0, &surface)) ||
            !FillWhite(surface, format)) return false;
    return true;
}

bool __cdecl OpenDisplay(Display* d, const Options* options, bool)
{
    ReadOptions(d, options);
    if (!DX9BaseOpen(d, options, false)) return false;
    auto* window = Field<Window*>(d, 0x40);
    window->RegisterWindowHook(WindowHook, d);
    if (window->GetVisible()) window->Show(true);
    if (!DX9InitializeCaps(d, options)) return false;
    auto& streams = Field<int>(d, 0x1080);
    streams = (std::min)(streams, Field<int>(d, 0x107c));
    auto* manager = Field<void*>(d, 0x20c) = CreateBufferManager(streams);
    if (!manager || !VCall<bool>(manager, 4, d, options)) return false;
    Field<bool>(d, 0x49) = Field<bool>(d, 0x1063) = true;
    Field<DisplayDescriptorDirectX9>(d, 0x1be8).Initialize(reinterpret_cast<DisplayDirectX9*>(d));
    VCall<bool>(d, 0x174, Field<void*>(d, 0x54), true, true, options);
    VCall<void>(d, 0x268);
    auto size = Field<Size>(d, 0x28c);
    Rect viewport{0, 0, size.w, size.h};
    VCall<void>(d, 0x190, &viewport);
    StageState(d, 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    D3DMATRIX view{};
    view._11 = view._22 = view._44 = 1;
    view._33 = -1;
    CachedDevice(d)->SetTransform(D3DTS_VIEW, &view);
    Field<D3DMATRIX>(d, 0x1098) = view;
    view._33 = 1;
    Field<D3DMATRIX>(d, 0x1958) = view;
    if (!CreateDefaults(d)) return false;
    for (int i = 0; i < 3; ++i) {
        VCall<void>(d, 0xd0, 1);
        VCall<bool>(d, 0x4c, 0.0f);
    }
    return true;
}

void Release(void* d, unsigned offset)
{
    auto& object = Field<IUnknown*>(d, offset);
    if (object) object->Release();
    object = nullptr;
}

bool ReleaseDevice(Display* d)
{
    Field<DisplayDescriptorDirectX9>(d, 0x1be8).Destroy();
    if (Device(d)) {
        if (Changed(d, 0x3818, 0u)) CachedDevice(d)->SetTexture(0, nullptr);
        if (Changed(d, 0x3964, 0u)) CachedDevice(d)->SetIndices(nullptr);
        auto& stream = Field<std::array<unsigned, 3>>(d, 0x38a4);
        if (Field<bool>(d, 0x4688) || stream[0] || stream[1] || stream[2]) {
            stream = {};
            CachedDevice(d)->SetStreamSource(0, nullptr, 0, 0);
        }
        Release(d, 0x468c);
        // A live child still needs the module. Retail keeps both the API and its DLL loaded here.
        if (Device(d)->Release()) return false;
        Field<IDirect3DDevice9*>(d, 0xf08) = nullptr;
    }
    Release(d, 0xf04);
    return true;
}

void __cdecl DeleteInstance(unsigned char* base)
{
    DX9DeletePlugin(base - 0x4688 - Field<int>(base - 4, 0));
}

void* __fastcall DeleteDisplay(unsigned char* base, void*, unsigned flags)
{
    base -= Field<int>(base - 4, 0);
    auto* d = reinterpret_cast<Display*>(base - reference);
    Field<bool>(d, 0x49) = Field<bool>(d, 0x1063) = false;
    VCall<void>(d, 0x30);
    Release(d, 0xf0c);
    Release(d, 0xf10);
    if (auto* window = Field<Window*>(d, 0x40)) {
        window->Show(false);
        Field<bool>(d, 0x49) = Field<bool>(d, 0x1063) = false;
        window->ClearWindowHook(d);
    }
    if (ReleaseDevice(d)) delete Field<DynamicLibrary*>(d, 0xf00);
    Field<StateManagerD3D9>(d, 0x1c14).~StateManagerD3D9();
    Field<DisplayDescriptorDirectX9>(d, 0x1be8).~DisplayDescriptorDirectX9();
    DX9RegisteredTextures(d).~DX9TextureRegistry();
    DX9DisplayDtor(base - 0x3794);
    DX9ReferenceDtor(base);
    if (flags & 1) Alloc::Delete(d);
    return d;
}

}
}

Display* DisplayDirectX9::Create()
{
    using namespace DX9;
    auto* bytes = static_cast<unsigned char*>(Alloc::New(0x46a0));
    if (!bytes) return nullptr;
    Field<const int*>(bytes, 4) = vbtable;
    Field<int>(bytes, reference + 4) = 1;
    auto* d = DX9DisplayCtor(bytes, true, 0);
    static const auto table = [d] {
        Table<155> result{&primary};
        std::copy_n(Field<void**>(d, 0), 151, result.slots);
        DX9InstallDisplaySlots(result.slots);
        return result;
    }();
    static const Table<2> references{&secondary,
        {reinterpret_cast<void*>(DeleteInstance), reinterpret_cast<void*>(DeleteDisplay)}};
    Field<void* const*>(d, 0) = table.slots;
    Field<int>(d, reference - 4) = 0;
    Field<void* const*>(d, reference) = references.slots;
    ::new (bytes + 0x1be4) DX9TextureRegistry;
    ::new (bytes + 0x1be8) DisplayDescriptorDirectX9;
    ::new (bytes + 0x1c14) StateManagerD3D9;
    std::memset(bytes + 0x38a4, 0, 16 * 12);
    Field<unsigned>(d, 0x3964) = 0;
    *DX9ColorFormat = 1;
    Field<bool>(d, 0x49) = false;
    for (auto offset : {0x1071, 0x1074, 0x1078}) bytes[offset] &= ~1;
    std::memset(bytes + 0xf00, 0, 0x14);
    Field<unsigned>(d, 0xf14) = 1;
    Field<D3DVIEWPORT9>(d, 0x1048) = {0, 0, 1, 1, 0, 1};
    Field<unsigned>(d, 0x1060) = 0x100;
    Field<unsigned>(d, 0x1064) = Field<unsigned>(d, 0x1068) = 0;
    Field<float>(d, 0x106c) = 1;
    bytes[0x1070] = 6;
    bytes[0x1072] = bytes[0x1073] = bytes[0x1075] = bytes[0x1077] = bytes[0x1079] = bytes[0x107a] = 0;
    bytes[0x1076] = 1;
    std::memset(bytes + 0x107c, 0, 0x1c);
    Field<int>(d, 0x1080) = 1;
    Field<unsigned>(d, 0x19d0) = 0;
    Field<float>(d, 0x1bdc) = Field<float>(d, 0x1be0) = 1;
    bytes[0x1c0c] = bytes[0x1c0d] = bytes[0x4690] = 0;
    Field<unsigned>(d, 0x1c10) = 0;
    return d;
}

template<>
Display* __cdecl PluginFactoryOf<DisplayDirectX9, Display>::CreateInstance() const
{
    auto* display = DisplayDirectX9::Create();
    if (display) AssignFactory(reinterpret_cast<PluginInstance*>(reinterpret_cast<unsigned char*>(display) + 4));
    return display;
}

namespace DX9 {
namespace {

bool __cdecl Available() { return true; }
bool __cdecl Unsupported() { return false; }
const char* __cdecl Name() { return "DirectX9"; }
DisplayDescriptorDirectX9* __cdecl Descriptor(Display* d) { return &Field<DisplayDescriptorDirectX9>(d, 0x1be8); }

}

void InstallLifetime(void** slots)
{
    slots[0] = reinterpret_cast<void*>(Initialize);
    slots[1] = reinterpret_cast<void*>(Available);
    slots[5] = reinterpret_cast<void*>(Unsupported);
    slots[6] = reinterpret_cast<void*>(Name);
    slots[13] = reinterpret_cast<void*>(OpenDisplay);
    slots[84] = reinterpret_cast<void*>(Descriptor);
}

}

extern "C" void __cdecl JetGetPluginsRenderDirectX9()
{
    new PluginFactoryOf<DisplayDirectX9, Display>(PString("DirectX9"),
        UId("052FEC1E-3F30-483a-AC6A-7E2285AF3D95"), UId("FA4A2250-6BCC-4642-ADE6-FCDA23A80123"));
}

}
