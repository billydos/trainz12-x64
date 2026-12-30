#define CINTERFACE
#include <jet/DynamicArray.h>
#include <jet/Window.h>
#include <d3d9.h>
#include "rdx9_private.h"

#include <array>
#include <cstdlib>
#include <vector>

namespace {
using namespace Jet;
using Mode = std::array<unsigned, 4>;
using Format = std::array<unsigned, 8>;
using Table = void* const*;

struct Case {
    unsigned slot, screen = 0, sync = 3;
    bool failReset = false, hiddenWindow = false;
    unsigned bits = 32, hz = 60;
    Rect area{10, 20, 640, 480};
    D3DFORMAT desktop = D3DFMT_X8R8G8B8;
    HRESULT status = D3D_OK;
    unsigned devices = 0x0101;
    bool pure = true;
};

unsigned checks;
const Case* input;
std::vector<unsigned> trace;

void Require(bool ok, const char* message)
{
    if (!ok) {
        std::printf("DX9 modes case %u: %s\n", checks, message);
        std::exit(1);
    }
}

template<class... T>
void Record(T... values)
{
    trace.insert(trace.end(), {static_cast<unsigned>(values)...});
}

UINT WINAPI Count(IDirect3D9*, UINT adapter, D3DFORMAT format)
{
    Record(6, adapter, format);
    return input->status == E_FAIL ? 0 : 7;
}

HRESULT WINAPI Enumerate(IDirect3D9*, UINT adapter, D3DFORMAT format, UINT index, D3DDISPLAYMODE* mode)
{
    Record(7, adapter, format, index);
    *mode = {1280, 720, 60, format};
    if (index == 1) mode->RefreshRate = 75;
    if (index == 2) mode->Format = D3DFMT_UNKNOWN;
    if (index == 3) mode->Width += format;
    if (index == 4) mode->Height += format;
    if (index == 5) mode->Format = D3DFMT_X8R8G8B8;
    return index == 6 ? E_FAIL : S_OK;
}

HRESULT WINAPI Desktop(IDirect3D9*, UINT adapter, D3DDISPLAYMODE* mode)
{
    Record(8, adapter);
    *mode = {1024, 768, 72, input->desktop};
    return input->status;
}

HRESULT WINAPI DeviceType(IDirect3D9*, UINT adapter, D3DDEVTYPE type, D3DFORMAT screen, D3DFORMAT color, BOOL windowed)
{
    Record(9, adapter, type, screen, color, windowed);
    return color == D3DFMT_A4R4G4B4 ? D3DERR_NOTAVAILABLE : S_OK;
}

HRESULT WINAPI DeviceFormat(IDirect3D9*, UINT adapter, D3DDEVTYPE type, D3DFORMAT screen, DWORD usage,
                            D3DRESOURCETYPE resource, D3DFORMAT depth)
{
    Record(10, adapter, type, screen, usage, resource, depth);
    return type == D3DDEVTYPE_REF && depth == D3DFMT_D32 ? S_FALSE : S_OK;
}

HRESULT WINAPI Samples(IDirect3D9*, UINT adapter, D3DDEVTYPE type, D3DFORMAT format, BOOL windowed,
                       D3DMULTISAMPLE_TYPE samples, DWORD* quality)
{
    Record(11, adapter, type, format, windowed, samples, quality != nullptr);
    if (samples == 16) return S_FALSE;
    return samples % 3 == format % 3 ? E_FAIL : S_OK;
}

HRESULT WINAPI DepthMatch(IDirect3D9*, UINT adapter, D3DDEVTYPE type, D3DFORMAT screen, D3DFORMAT color, D3DFORMAT depth)
{
    Record(12, adapter, type, screen, color, depth);
    return type == D3DDEVTYPE_REF && depth == D3DFMT_D16 ? E_FAIL : S_OK;
}

HRESULT WINAPI Caps(IDirect3D9*, UINT adapter, D3DDEVTYPE type, D3DCAPS9* caps)
{
    Record(14, adapter, type);
    *caps = {};
    caps->DevCaps = input->pure ? D3DDEVCAPS_PUREDEVICE : 0;
    return input->screen && input->status == S_FALSE ? S_FALSE : S_OK;
}

struct DisplayImage {
    alignas(8) unsigned char bytes[0x4690]{};

    template<class T>
    T& at(unsigned offset) { return *reinterpret_cast<T*>(bytes + offset); }
};

bool __cdecl Reset(DisplayImage* display, bool force)
{
    const auto& params = display->at<D3DPRESENT_PARAMETERS>(0x1998);
    auto& current = display->at<Size>(0x19d4);
    const auto& size = display->at<Size>(0x28c);
    Record(152, force, params.Windowed, params.FullScreen_RefreshRateInHz, params.PresentationInterval,
           size.w, size.h, current.w, current.h, display->at<unsigned>(0x1094));
    current = size;
    return !input->failReset;
}

template<class T>
void Capture(Array<T, 20>& entries)
{
    Record(entries.Count(), entries.Capacity());
    for (unsigned i = 0; i < entries.Count(); ++i)
        trace.insert(trace.end(), entries[i].begin(), entries[i].end());
    entries.~Array();
}

std::vector<unsigned> Run(Table slots, const Case& c)
{
    input = &c;
    trace.clear();
    IDirect3D9Vtbl methods{};
    methods.GetAdapterModeCount = Count;
    methods.EnumAdapterModes = Enumerate;
    methods.GetAdapterDisplayMode = Desktop;
    methods.CheckDeviceType = DeviceType;
    methods.CheckDeviceFormat = DeviceFormat;
    methods.CheckDeviceMultiSampleType = Samples;
    methods.CheckDepthStencilMatch = DepthMatch;
    methods.GetDeviceCaps = Caps;
    IDirect3D9 api{&methods};
    void* callbacks[155]{};
    callbacks[152] = reinterpret_cast<void*>(Reset);
    Window window(nullptr);
    if (c.hiddenWindow) {
        window.Show(false);
        window.SetHandle(CreateWindowExA(WS_EX_NOACTIVATE, "STATIC", "", WS_POPUP, 0, 0, 1, 1, nullptr,
                                         nullptr, GetModuleHandleA(nullptr), nullptr));
        Require(window.Handle() != nullptr, "hidden window");
    }
    DisplayImage image;
    image.at<void**>(0) = callbacks;
    image.at<Window*>(0x40) = &window;
    image.at<unsigned char>(0x49) = 1;
    image.at<unsigned>(0x22c) = c.screen;
    image.at<Mode>(0x23c) = {1280, 720, c.bits, c.hz};
    image.at<Mode>(0x24c) = {1920, 1080, 32, 75};
    image.at<Size>(0x28c) = {910, 610};
    image.at<IDirect3D9*>(0xf04) = &api;
    image.at<unsigned char>(0x1061) = static_cast<unsigned char>(c.devices);
    image.at<unsigned char>(0x1062) = static_cast<unsigned char>(c.devices >> 8);
    image.at<unsigned>(0x1094) = c.sync;
    auto& params = image.at<D3DPRESENT_PARAMETERS>(0x1998);
    params.Windowed = c.screen != 2;
    params.FullScreen_RefreshRateInHz = 85;
    params.PresentationInterval = 17;
    image.at<Size>(0x19d4) = {700, 500};
    const Mode requested{800, 600, 32, 50};
    auto fn = slots[c.slot];
    Require(fn != nullptr, "missing display slot");
    bool result;
    switch (c.slot) {
    case 2: result = reinterpret_cast<bool(__cdecl*)(void*, Rect)>(fn)(&image, c.area); break;
    case 3:
    case 150: result = reinterpret_cast<bool(__cdecl*)(void*, const Mode&)>(fn)(&image, requested); break;
    case 4: result = reinterpret_cast<bool(__cdecl*)(void*, unsigned)>(fn)(&image, c.sync); break;
    default:
        if (c.slot == 148) (new (image.bytes + 0x230) Array<Mode, 20>)->Add(requested);
        if (c.slot == 149) (new (image.bytes + 0x25c) Array<Format, 20>)->Add(Format{});
        result = reinterpret_cast<bool(__cdecl*)(void*)>(fn)(&image);
        if (c.slot == 148) Capture(image.at<Array<Mode, 20>>(0x230));
        if (c.slot == 149) Capture(image.at<Array<Format, 20>>(0x25c));
    }
    Record(result, window.GetHostState(), image.at<unsigned>(0x22c), image.at<unsigned>(0x1094),
           params.Windowed, params.FullScreen_RefreshRateInHz, params.PresentationInterval);
    for (auto offset : {0x23c, 0x24c}) {
        const auto& mode = image.at<Mode>(offset);
        trace.insert(trace.end(), mode.begin(), mode.end());
    }
    for (auto offset : {0x28c, 0x19d4}) {
        const auto& size = image.at<Size>(offset);
        Record(size.w, size.h);
    }
    if (c.hiddenWindow) {
        RECT rect;
        Require(GetWindowRect(window.Handle(), &rect), "window placement");
        Record(rect.left, rect.top, rect.right, rect.bottom);
    }
    return std::move(trace);
}
}

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    SetDllDirectoryA(argv[1]);
    auto local = LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c.dll").c_str());
    auto retail = LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c_orig.dll").c_str());
    Require(local && retail, "load DLLs");
    const auto* base = reinterpret_cast<unsigned char*>(retail);
    const auto original = reinterpret_cast<Table>(base + 0x14dfc);
    Require(original[2] == base + 0xb270 && original[149] == base + 0xac00, "61388 display table");
    void* slots[155]{};
    auto install = reinterpret_cast<void(__cdecl*)(void**)>(DX9Private(argv[1], "?DX9InstallDisplaySlots@Jet@@"));
    Require(install != nullptr, "matching local map");
    install(slots);
    auto compare = [&](Case c) {
        ++checks;
        const auto expected = Run(original, c);
        const auto actual = Run(slots, c);
        if (actual != expected) std::printf("slot %u screen %u sync %u\n", c.slot, c.screen, c.sync);
        Require(actual == expected, "call sequence, return or state mismatch");
    };
    for (auto format : {D3DFMT_UNKNOWN, D3DFMT_R5G6B5, D3DFMT_X8R8G8B8, D3DFMT_A1R5G5B5, D3DFMT_R8G8B8}) {
        compare({.slot = 147, .desktop = format});
        compare({.slot = 149, .desktop = format});
    }
    compare({.slot = 147, .status = E_FAIL});
    compare({148});
    compare({.slot = 148, .status = E_FAIL});
    compare({.slot = 149, .status = E_FAIL});
    compare({.slot = 149, .screen = 2, .status = S_FALSE});
    compare({.slot = 149, .screen = 1, .devices = 0x0202});
    for (unsigned bits : {16, 24, 32})
        for (unsigned hz : {0, 60, 75, 120})
            compare({.slot = 149, .screen = 2, .bits = bits, .hz = hz, .pure = false});
    compare({150});
    for (unsigned screen : {0, 1, 2}) {
        for (bool fail : {false, true}) {
            for (unsigned sync = 0; sync <= 5; ++sync) compare({4, screen, sync, fail});
            for (bool hidden : {false, true}) {
                compare({2, screen, 2, fail, hidden});
                compare({3, screen, 4, fail, hidden});
            }
        }
        compare({.slot = 2, .screen = screen, .area = {-2000, 0, 300, 400}});
        compare({.slot = 2, .screen = screen, .area = {0, 0, 1920, 1080}});
        compare({.slot = 3, .screen = screen, .bits = 16});
    }
    std::printf("DX9 modes: %u scenarios, 0 mismatches\n", checks);
    FreeLibrary(retail);
    FreeLibrary(local);
    return 0;
}
