// 61388: bootstrap WGL pixel format enumeration without committing the host's pixel format.
#include "DisplayInterfaceWGL.h"
#include "OpenGLExtensions.h"

#include <jet/Window.h>

namespace Jet {
namespace {

struct ProbeWindow {
    HINSTANCE instance = GetModuleHandleA(nullptr);
    ATOM atom = 0;
    HWND window = nullptr;
    HDC dc = nullptr;
    HGLRC rc = nullptr;
    HDC previousDC = wglGetCurrentDC();
    HGLRC previousRC = wglGetCurrentContext();

    bool Open(HWND parent)
    {
        WNDCLASSA wc{};
        wc.style = CS_OWNDC;
        wc.lpfnWndProc = DefWindowProcA;
        wc.hInstance = instance;
        wc.lpszClassName = "PixelFormatWindow";
        atom = RegisterClassA(&wc);
        if (!atom) return false;
        const DWORD style = parent ? WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN : WS_POPUP;
        window = CreateWindowExA(0, wc.lpszClassName, "", style, 0, 0, 1, 1, parent, nullptr, instance, nullptr);
        if (!window) return false;
        dc = GetDC(window);
        if (!dc) return false;
        PIXELFORMATDESCRIPTOR request{};
        request.nSize = sizeof request;
        request.nVersion = 1;
        request.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        request.iPixelType = PFD_TYPE_RGBA;
        request.cColorBits = 32;
        request.cDepthBits = 24;
        request.cAlphaBits = 8;
        const int id = ChoosePixelFormat(dc, &request);
        if (!id || !SetPixelFormat(dc, id, &request)) return false;
        rc = wglCreateContext(dc);
        return rc && wglMakeCurrent(dc, rc);
    }

    ~ProbeWindow()
    {
        if (rc) {
            wglMakeCurrent(previousDC, previousRC);
            wglDeleteContext(rc);
        }
        if (dc) ReleaseDC(window, dc);
        if (window) DestroyWindow(window);
        if (atom) UnregisterClassA(MAKEINTATOM(atom), instance);
    }
};

// Keep fallback formats only until the first preferred swap method appears.
struct Candidates {
    GL::Formats& formats;
    bool preferred = false;

    void Add(bool prefer, const GL::VideoFormat& format)
    {
        if (!prefer && preferred) return;
        if (prefer && !preferred) {
            formats.RemoveAll();
            preferred = true;
        }
        formats.Add(format);
    }
};

void EnumerateARB(HWND host, GL::Formats& formats, bool hardware, bool software)
{
    ProbeWindow probe;
    if (!probe.Open(host)) return;
    auto get = reinterpret_cast<GL::GetPixelFormatAttribivARB>(wglGetProcAddress("wglGetPixelFormatAttribivARB"));
    if (!get || !wglGetProcAddress("wglGetPixelFormatAttribfvARB") || !wglGetProcAddress("wglChoosePixelFormatARB"))
        return;
    const int number = 0x2000;  // WGL_NUMBER_PIXEL_FORMATS_ARB
    int count;
    if (!get(probe.dc, 0, 0, 1, &number, &count)) return;

    enum { Type, Colour, Alpha, Depth, Stencil, SampleBuffers, Samples, Window, DoubleBuffer, Stereo,
           Acceleration, Palette, SystemPalette, Swap, OpenGL, AttrCount };
    const int attributes[AttrCount]{0x2013, 0x2014, 0x201b, 0x2022, 0x2023, 0x2041, 0x2042, 0x2001,
                                    0x2011, 0x2012, 0x2003, 0x2004, 0x2005, 0x2007, 0x2010};
    Candidates accepted{formats};
    for (int id = 1; id < count; ++id) {
        int v[AttrCount];
        if (!get(probe.dc, id, 0, AttrCount, attributes, v) || !v[OpenGL] || !v[Window] || v[Type] != 0x202b ||
            v[Colour] < 16 || !v[DoubleBuffer] || v[Stereo] || v[Palette] || v[SystemPalette]) continue;
        const bool accelerated = v[Acceleration] == 0x2026 || v[Acceleration] == 0x2027;
        if (!(hardware && accelerated) && !(software && v[Acceleration] == 0x2025)) continue;
        // 0xda60 prefers exchange to copy/undefined, in native index order.
        accepted.Add(v[Swap] != 0x2029 && v[Swap] != 0x202a,
                     {static_cast<unsigned>(id), 0, static_cast<unsigned>(v[Colour]), static_cast<unsigned>(v[Depth]),
                      static_cast<unsigned>(v[Stencil]), static_cast<unsigned>(v[Alpha]),
                      v[SampleBuffers] > 0 ? static_cast<unsigned>(v[Samples]) : 0u, accelerated ? 4u : 1u});
    }
}

void EnumerateGDI(HWND host, GL::Formats& formats, bool hardware, bool software)
{
    if (!host) return;
    HDC dc = GetDC(host);
    if (!dc) return;
    const int count = DescribePixelFormat(dc, 1, 0, nullptr);
    constexpr DWORD required = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    constexpr DWORD excluded = PFD_STEREO | PFD_NEED_PALETTE | PFD_NEED_SYSTEM_PALETTE;
    Candidates accepted{formats};
    for (int id = 1; id <= count; ++id) {
        PIXELFORMATDESCRIPTOR pfd;
        if (!DescribePixelFormat(dc, id, sizeof pfd, &pfd) || (pfd.dwFlags & (required | excluded)) != required ||
            pfd.iPixelType != PFD_TYPE_RGBA || pfd.cColorBits < 16) continue;
        const bool generic = (pfd.dwFlags & PFD_GENERIC_FORMAT) != 0;
        if (generic ? !software : !hardware) continue;
        accepted.Add((pfd.dwFlags & PFD_SWAP_EXCHANGE) != 0,
                     {static_cast<unsigned>(id), 0, pfd.cColorBits, pfd.cDepthBits, pfd.cStencilBits, pfd.cAlphaBits,
                      0, generic ? 1u : 4u});
    }
    ReleaseDC(host, dc);
}

}  // namespace

bool __cdecl DisplayInterfaceWGL::EnumerateFormats(GL::Formats& formats, bool hardware, bool software) const
{
    formats.RemoveAll();
    if (!window || (!hardware && !software)) return false;
    if (stateFlags & 1) EnumerateARB(window->Handle(), formats, hardware, software);
    if (formats.IsEmpty()) EnumerateGDI(window->Handle(), formats, hardware, software);
    return !formats.IsEmpty();
}

bool __cdecl DisplayInterfaceWGL::GetDesktopMode(GL::VideoMode& mode) const
{
    HWND desktop = GetDesktopWindow();
    if (!desktop) return false;
    HDC dc = GetDC(desktop);
    if (!dc) return false;
    mode.width = GetDeviceCaps(dc, HORZRES);
    mode.height = GetDeviceCaps(dc, VERTRES);
    mode.colorBits = GetDeviceCaps(dc, BITSPIXEL);
    mode.frequency = (stateFlags & 1) ? GetDeviceCaps(dc, VREFRESH) : 0;
    if (mode.frequency == 1) mode.frequency = 0;
    ReleaseDC(desktop, dc);
    return true;
}

bool __cdecl DisplayInterfaceWGL::EnumerateModes(GL::Modes& modes) const
{
    modes.RemoveAll();
    DEVMODEA settings{};
    for (DWORD i = 0;; ++i) {
        settings.dmSize = sizeof settings;
        settings.dmDriverExtra = 0;
        if (!EnumDisplaySettingsA(nullptr, i, &settings)) break;
        if (settings.dmBitsPerPel >= 16)
            modes.Add({settings.dmPelsWidth, settings.dmPelsHeight, settings.dmBitsPerPel, settings.dmDisplayFrequency});
    }
    return !modes.IsEmpty();
}

}  // namespace Jet
