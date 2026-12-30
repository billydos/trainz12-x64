#include "DisplayDX9.h"

#include <jet/VCall.h>
#include <jet/Window.h>

namespace Jet::DX9 {
namespace {

struct VideoMode {
    unsigned width, height, colorBits, frequency;
    bool operator==(const VideoMode&) const = default;
};

struct VideoFormat {
    D3DFORMAT color, depth;
    unsigned colorBits, depthBits, stencilBits, alphaBits, samples, flags;
};

struct ColorFormat {
    D3DFORMAT format, withAlpha, adapter;
    unsigned alphaBits, colorBits;
};

constexpr ColorFormat colors[] = {
    {D3DFMT_A8R8G8B8, D3DFMT_A8R8G8B8, D3DFMT_X8R8G8B8, 8, 32},
    {D3DFMT_X8R8G8B8, D3DFMT_A8R8G8B8, D3DFMT_X8R8G8B8, 0, 32},
    {D3DFMT_R8G8B8, D3DFMT_R8G8B8, D3DFMT_R8G8B8, 0, 24},
    {D3DFMT_R5G6B5, D3DFMT_R5G6B5, D3DFMT_R5G6B5, 0, 16},
    {D3DFMT_X1R5G5B5, D3DFMT_A1R5G5B5, D3DFMT_X1R5G5B5, 0, 16},
    {D3DFMT_A1R5G5B5, D3DFMT_A1R5G5B5, D3DFMT_X1R5G5B5, 1, 16},
    {D3DFMT_A4R4G4B4, D3DFMT_A4R4G4B4, D3DFMT_X4R4G4B4, 4, 16},
    {D3DFMT_X4R4G4B4, D3DFMT_A4R4G4B4, D3DFMT_X4R4G4B4, 0, 16},
};

constexpr struct DepthFormat {
    D3DFORMAT format;
    unsigned depthBits, stencilBits;
} depths[] = {
    {D3DFMT_D32, 32, 0}, {D3DFMT_D24S8, 24, 8}, {D3DFMT_D24X4S4, 24, 4},
    {D3DFMT_D24X8, 24, 0}, {D3DFMT_D15S1, 15, 1}, {D3DFMT_D16, 16, 0},
    {D3DFMT_D16_LOCKABLE, 16, 0},
};

const ColorFormat* FindColor(D3DFORMAT format)
{
    for (const auto& color : colors)
        if (color.format == format) return &color;
    return nullptr;
}

template<class T, unsigned N>
void AddUnique(Array<T, N>& list, const T& entry)
{
    for (unsigned i = 0; i < list.Count(); ++i)
        if (list[i] == entry) return;
    list.Add(entry);
}

bool __cdecl GetDesktopMode(Display* display)
{
    auto& desktop = Field<VideoMode>(display, 0x24c);
    D3DDISPLAYMODE mode;
    if (Field<IDirect3D9*>(display, 0xf04)->GetAdapterDisplayMode(0, &mode) == D3D_OK) {
        desktop.width = mode.Width;
        desktop.height = mode.Height;
        desktop.frequency = mode.RefreshRate;
        if (const auto* color = FindColor(mode.Format)) {
            desktop.colorBits = color->colorBits;
            return true;
        }
    }
    HWND window = GetDesktopWindow();
    if (!window) return false;
    HDC dc = GetDC(window);
    if (!dc) return false;
    desktop.width = GetDeviceCaps(dc, HORZRES);
    desktop.height = GetDeviceCaps(dc, VERTRES);
    desktop.colorBits = GetDeviceCaps(dc, BITSPIXEL);
    desktop.frequency = GetVersion() < 0x80000000u ? GetDeviceCaps(dc, VREFRESH) : 0;
    ReleaseDC(window, dc);
    return true;
}

template<class Visit>
void VisitModes(IDirect3D9*& api, Visit visit)
{
    for (const auto& color : colors) {
        const UINT count = api->GetAdapterModeCount(0, color.format);
        for (UINT i = 0; i < count; ++i) {
            D3DDISPLAYMODE mode;
            if (api->EnumAdapterModes(0, color.format, i, &mode) != D3D_OK) continue;
            if (const auto* actual = FindColor(mode.Format)) visit(mode, *actual);
        }
    }
}

bool __cdecl EnumerateModes(Display* display)
{
    auto& modes = Field<Array<VideoMode, 20>>(display, 0x230);
    modes.RemoveAll();
    VisitModes(Field<IDirect3D9*>(display, 0xf04), [&](const D3DDISPLAYMODE& mode, const ColorFormat& color) {
        AddUnique(modes, VideoMode{mode.Width, mode.Height, color.colorBits, mode.RefreshRate});
    });
    return !modes.IsEmpty();
}

bool __cdecl EnumerateFormats(Display* display)
{
    auto& api = Field<IDirect3D9*>(display, 0xf04);
    auto& formats = Field<Array<VideoFormat, 20>>(display, 0x25c);
    formats.RemoveAll();
    const BOOL windowed = Field<int>(display, 0x22c) == 0;
    Array<D3DFORMAT, 128> candidates;
    const auto add = [&](const ColorFormat& color) {
        AddUnique(candidates, color.format);
        AddUnique(candidates, color.withAlpha);
    };
    if (windowed) {
        D3DDISPLAYMODE mode;
        if (api->GetAdapterDisplayMode(0, &mode) == D3D_OK)
            if (const auto* color = FindColor(mode.Format)) add(*color);
    } else {
        const auto& selected = Field<VideoMode>(display, 0x23c);
        VisitModes(api, [&](const D3DDISPLAYMODE& mode, const ColorFormat& color) {
            if (mode.Width == selected.width && mode.Height == selected.height &&
                (!selected.frequency || mode.RefreshRate == selected.frequency) && color.colorBits == selected.colorBits)
                add(color);
        });
    }

    constexpr D3DDEVTYPE types[] = {D3DDEVTYPE_HAL, D3DDEVTYPE_REF};
    for (const auto type : types) {
        if (Field<unsigned char>(display, 0x1060 + type) != 1) continue;
        D3DCAPS9 caps;
        if (api->GetDeviceCaps(0, type, &caps) != D3D_OK) continue;
        const unsigned flags = type == D3DDEVTYPE_REF ? 1 : (caps.DevCaps & D3DDEVCAPS_PUREDEVICE) ? 4 : 2;
        for (unsigned i = 0; i < candidates.Count(); ++i) {
            const auto& color = *FindColor(candidates[i]);
            if (api->CheckDeviceType(0, type, color.adapter, color.format, windowed) != D3D_OK) continue;
            for (const auto& depth : depths) {
                if (api->CheckDeviceFormat(0, type, color.adapter, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_SURFACE,
                                           depth.format) != D3D_OK ||
                    api->CheckDepthStencilMatch(0, type, color.adapter, color.format, depth.format) != D3D_OK) continue;
                VideoFormat format{color.format, depth.format, color.colorBits, depth.depthBits, depth.stencilBits,
                                   color.alphaBits, 0, flags};
                formats.Add(format);
                for (unsigned samples = 2; samples <= 16; ++samples) {
                    const auto ms = static_cast<D3DMULTISAMPLE_TYPE>(samples);
                    if (FAILED(api->CheckDeviceMultiSampleType(0, type, color.format, windowed, ms, nullptr)) ||
                        FAILED(api->CheckDeviceMultiSampleType(0, type, depth.format, windowed, ms, nullptr))) continue;
                    format.samples = samples;
                    formats.Add(format);
                }
            }
        }
    }
    return !formats.IsEmpty();
}

// The device reset applies the requested mode; the base display's separate switch hook always succeeds.
bool __cdecl SwitchMode(Display*, const VideoMode&) { return true; }

UINT PresentationInterval(unsigned sync)
{
    if (!sync) return D3DPRESENT_INTERVAL_IMMEDIATE;
    return sync < 4 ? 1u << (sync - 1) : D3DPRESENT_INTERVAL_FOUR;
}

bool ResetSize(Display* display)
{
    Field<Size>(display, 0x19d4) = {};
    return VCall<bool>(display, 0x260, false);
}

bool __cdecl SetSync(Display* display, unsigned sync)
{
    if (sync > 4 || Field<unsigned>(display, 0x22c) <= 1) return false;
    auto& interval = Field<D3DPRESENT_PARAMETERS>(display, 0x1998).PresentationInterval;
    const auto previous = interval;
    interval = PresentationInterval(sync);
    if (!ResetSize(display)) {
        interval = previous;
        ResetSize(display);
        return false;
    }
    Field<unsigned>(display, 0x1094) = sync;
    return true;
}

struct ModeChange {
    Display* display;
    Size& size = Field<Size>(display, 0x28c);
    D3DPRESENT_PARAMETERS& params = Field<D3DPRESENT_PARAMETERS>(display, 0x1998);
    Size oldSize = size;
    BOOL oldWindowed = params.Windowed;
    UINT oldFrequency = params.FullScreen_RefreshRateInHz;

    void Restore()
    {
        // Unlike SetSync, fullscreen rollback leaves the attempted presentation interval in place.
        size = oldSize;
        params.Windowed = oldWindowed;
        params.FullScreen_RefreshRateInHz = oldFrequency;
        ResetSize(display);
    }
};

bool CanChangeMode(Display* display, Window* window)
{
    return window && !window->GetParent() && Field<unsigned char>(display, 0x49);
}

bool __cdecl SetWindowed(Display* display, Rect area)
{
    auto& window = Field<Window*>(display, 0x40);
    auto& screen = Field<int>(display, 0x22c);
    auto& selected = Field<VideoMode>(display, 0x23c);
    const auto& desktop = Field<VideoMode>(display, 0x24c);
    if (!CanChangeMode(display, window) || (screen == 2 && desktop.colorBits != selected.colorBits)) return false;
    const Size client{area.w, area.h};
    const Size outer = window->CalculateWindowArea(client, true);
    const int width = static_cast<int>(desktop.width), height = static_cast<int>(desktop.height);
    if (outer.w > width || outer.h > height || area.x >= width || area.y >= height ||
        static_cast<int>(unsigned(area.x) + outer.w) < 1 || static_cast<int>(unsigned(area.y) + outer.h) < 1) return false;

    ModeChange change{display};
    if (screen == 2) {
        if (desktop.colorBits < 16) return false;
        change.size = client;
        change.params.Windowed = TRUE;
        change.params.FullScreen_RefreshRateInHz = 0;
        if (!ResetSize(display)) {
            change.Restore();
            return false;
        }
    }
    if ((screen == 1 || screen == 2) && !window->SetHostState(false)) {
        if (screen == 2) change.Restore();
        return false;
    }
    if (!window->Move(area, true)) {
        if (screen == 2) change.Restore();
        if (screen == 1 || screen == 2) window->SetHostState(true);
        return false;
    }
    Field<Size>(display, 0x19d4) = {};
    screen = 0;
    selected = desktop;
    return true;
}

bool __cdecl SetFullscreen(Display* display, const VideoMode& mode)
{
    auto& window = Field<Window*>(display, 0x40);
    auto& screen = Field<int>(display, 0x22c);
    auto& selected = Field<VideoMode>(display, 0x23c);
    if (!CanChangeMode(display, window) || mode.colorBits != selected.colorBits) return false;
    ModeChange change{display};
    change.size = {int(mode.width), int(mode.height)};
    change.params.Windowed = FALSE;
    change.params.FullScreen_RefreshRateInHz = mode.frequency;
    change.params.PresentationInterval = PresentationInterval(Field<unsigned>(display, 0x1094));
    if (!ResetSize(display) || (screen == 0 && !window->SetHostState(true))) {
        change.Restore();
        return false;
    }
    if (!window->Move({0, 0, int(mode.width), int(mode.height)}, true)) {
        if (screen == 0) window->SetHostState(false);
        change.Restore();
        return false;
    }
    Field<Size>(display, 0x19d4) = {};
    screen = 2;
    selected = mode;
    change.size = {int(mode.width), int(mode.height)};
    return true;
}

}

void InstallModes(void** slots)
{
    slots[2] = reinterpret_cast<void*>(SetWindowed);
    slots[3] = reinterpret_cast<void*>(SetFullscreen);
    slots[4] = reinterpret_cast<void*>(SetSync);
    slots[147] = reinterpret_cast<void*>(GetDesktopMode);
    slots[148] = reinterpret_cast<void*>(EnumerateModes);
    slots[149] = reinterpret_cast<void*>(EnumerateFormats);
    slots[150] = reinterpret_cast<void*>(SwitchMode);
}

}
