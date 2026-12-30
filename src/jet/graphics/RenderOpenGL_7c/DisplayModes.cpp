// RenderOpenGL_7c: 61388 DisplayOpenGL and DisplayOpenGLXTerm mode slots.
#include "DisplayModes.h"

#include "DisplayInterfaceWGL.h"
#include "DisplayObject.h"
#include "OpenGLExtensions.h"

#include <jet/RenderSystem.h>
#include <jet/VCall.h>
#include <jet/Window.h>

namespace Jet::GL {
ReferenceCount* __cdecl CreateWorkerContext(const Display* display);

namespace {

enum ScreenMode { Windowed, Desktop, Exclusive };

DisplayInterfaceOpenGL* Interface(Display* display)
{
    return Field<DisplayInterfaceOpenGL*>(display, 0xf00);
}

// The Win32 factory probe runs before Init. XTerm has no WGL factory (0xb890, 0x1e6a0).
bool __cdecl ProbeWindows(Display*, OS*) { return true; }
bool __cdecl ProbeXTerm(Display*, OS*) { return false; }
DisplayInterfaceWGL* __cdecl CreateWGL(Display* display, OS* os, Window* window)
{
    return new DisplayInterfaceWGL(display, window, os);
}
DisplayInterfaceWGL* __cdecl CreateXTerm(Display*, OS*, Window*) { return nullptr; }
bool __cdecl XTermFormat(Display*, const Options*, VideoFormat&) { return true; }

bool __cdecl WindowFormat(Display* display, const Options* options, VideoFormat& format)
{
    using Setup = bool(__cdecl*)(Display*, const Options*, VideoFormat&);
    static auto setup = reinterpret_cast<Setup>(GetProcAddress(GetModuleHandleA("RenderSystem_7c.dll"),
        "?SetupVideoFormat@Display@Jet@@MAA_NPBVOptions@2@AAUVideoFormat@12@@Z"));
    return setup(display, options, format);
}

bool __cdecl GetDesktopMode(Display* display)
{
    return Interface(display)->GetDesktopMode(Field<VideoMode>(display, 0x24c));
}

bool __cdecl EnumerateModes(Display* display)
{
    return Interface(display)->EnumerateModes(Field<Modes>(display, 0x230));
}

bool __cdecl EnumerateFormats(Display* display)
{
    return Interface(display)->EnumerateFormats(Field<Formats>(display, 0x25c), Field<bool>(display, 0xf04),
                                                Field<bool>(display, 0xf05));
}

bool __cdecl SetSwapInterval(Display* display, unsigned interval)
{
    if (!Field<bool>(display, 0xf0c) || interval > 4) return false;
    Interface(display)->SetVsync(interval);
    Field<unsigned>(display, 0xf10) = interval;
    return true;
}

void CommitMode(Display* display, const VideoMode& mode)
{
    Field<VideoMode>(display, 0x23c) = mode;
    const unsigned interval = Field<unsigned>(display, 0xf10);
    if (interval != ~0u) VCall<bool>(display, 0x10, interval);
}

bool __cdecl SetVideoMode(Display* display, const VideoMode& mode)
{
    if (!Interface(display)->SetVideoMode(mode)) return false;
    CommitMode(display, mode);
    return true;
}

bool __cdecl SetWindowed(Display* display, Rect area)
{
    auto* window = Field<Window*>(display, 0x40);
    auto* iface = Interface(display);
    if (!window || !iface || window->GetParent()) return false;
    auto& screen = Field<ScreenMode>(display, 0x22c);
    const auto& original = Field<VideoMode>(display, 0x24c);
    const auto& current = Field<VideoMode>(display, 0x23c);
    if (screen == Exclusive && (original.colorBits != current.colorBits || original.colorBits < 16)) return false;

    const Size frame = window->CalculateWindowArea({area.w, area.h}, true);
    const int width = static_cast<int>(original.width), height = static_cast<int>(original.height);
    if (frame.w > width || frame.h > height || area.x >= width || area.y >= height ||
        area.x <= -frame.w || area.y <= -frame.h) return false;

    if (screen == Exclusive) iface->RestoreDesktop();
    const bool changeHost = screen == Desktop || screen == Exclusive;
    const bool hostReady = !changeHost || window->SetHostState(false);
    if (!hostReady || !window->Move(area, true)) {
        if (screen == Exclusive) iface->SetVideoMode(current);
        if (changeHost && hostReady) window->SetHostState(true);
        return false;
    }
    screen = Windowed;
    CommitMode(display, original);
    Field<Size>(display, 0x28c) = {area.w, area.h};
    return true;
}

bool __cdecl SetFullscreen(Display* display, const VideoMode& mode)
{
    auto* window = Field<Window*>(display, 0x40);
    auto* iface = Interface(display);
    if (!window || !iface || window->GetParent()) return false;
    const auto& current = Field<VideoMode>(display, 0x23c);
    if (mode.colorBits != current.colorBits || !iface->SetVideoMode(mode)) return false;

    auto& screen = Field<ScreenMode>(display, 0x22c);
    const bool hostReady = screen != Windowed || window->SetHostState(true);
    const Size size{static_cast<int>(mode.width), static_cast<int>(mode.height)};
    if (!hostReady || !window->Move({0, 0, size.w, size.h}, true)) {
        if (screen == Windowed && hostReady) window->SetHostState(false);
        if (screen == Exclusive) iface->SetVideoMode(current);
        else iface->RestoreDesktop();
        return false;
    }
    screen = Exclusive;
    CommitMode(display, mode);
    Field<Size>(display, 0x28c) = size;
    return true;
}

bool __cdecl SetVideoFormat(Display* display, const VideoFormat& format)
{
    if (!Interface(display)->SetVideoFormat(format)) return false;
    Field<VideoFormat>(display, 0x268) = format;
    GLint stencil = 0;
    glGetIntegerv(GL_STENCIL_BITS, &stencil);
    auto* os = Field<OS*>(display, 0x44);
    const auto* options = os ? os->GetOptions() : nullptr;
    const bool enabled = stencil > 0 && !(options && options->Get("DisableStencil"));
    Field<bool>(display, 0xf1c) = enabled;
    Field<unsigned char>(Field<void*>(display, 0x54), 0xa0) &= ~8;
    Field<int>(display, 0x4c) = enabled ? stencil : 0;
    return true;
}

unsigned __cdecl SampleCount(Display*)
{
    GLint samples = 0;
    glGetIntegerv(0x80a9, &samples);  // GL_SAMPLES
    return samples;
}

// Both 61388 tables reject this request (0xb5e0).
bool __cdecl RejectDisplayRequest(Display*) { return false; }

bool __cdecl UsesNVVertexProgram(Display* display, const Options* options)
{
    const auto& name = Field<PString>(display, 0xf60);
    if (name == PString("None")) VCall<bool>(display, 0x27c, options);
    return name == PString("NVidia");
}

bool __cdecl SelectBufferDriver(Display* display, const Options* options, PString& driver)
{
    if ((options && options->Get("noHwTnL")) || !VCall<bool>(display, 0x268, "GL_ARB_vertex_buffer_object"))
        return false;
    driver = PString("ARB");
    return true;
}

}  // namespace

void InstallModeSlots(void** table, bool xterm)
{
    const HMODULE rs = GetModuleHandleA("RenderSystem_7c.dll");
    table[0x004 / 4] = reinterpret_cast<void*>(xterm ? ProbeXTerm : ProbeWindows);
    table[0x008 / 4] = reinterpret_cast<void*>(SetWindowed);
    table[0x00c / 4] = reinterpret_cast<void*>(SetFullscreen);
    table[0x010 / 4] = reinterpret_cast<void*>(SetSwapInterval);
    table[0x014 / 4] = reinterpret_cast<void*>(RejectDisplayRequest);
    table[0x08c / 4] = reinterpret_cast<void*>(SampleCount);
    table[0x0b4 / 4] = reinterpret_cast<void*>(CreateWorkerContext);
    table[0x244 / 4] = reinterpret_cast<void*>(GetProcAddress(rs, "?PreOpen@Display@Jet@@MAA_NPBVOptions@2@@Z"));
    table[0x248 / 4] = reinterpret_cast<void*>(xterm ? XTermFormat : WindowFormat);
    table[0x24c / 4] = reinterpret_cast<void*>(GetDesktopMode);
    table[0x250 / 4] = reinterpret_cast<void*>(EnumerateModes);
    table[0x254 / 4] = reinterpret_cast<void*>(EnumerateFormats);
    table[0x258 / 4] = reinterpret_cast<void*>(SetVideoMode);
    table[0x25c / 4] = reinterpret_cast<void*>(SetVideoFormat);
    table[0x270 / 4] = reinterpret_cast<void*>(UsesNVVertexProgram);
    table[0x274 / 4] = reinterpret_cast<void*>(xterm ? CreateXTerm : CreateWGL);
    table[0x280 / 4] = reinterpret_cast<void*>(SelectBufferDriver);
}

}  // namespace Jet::GL
