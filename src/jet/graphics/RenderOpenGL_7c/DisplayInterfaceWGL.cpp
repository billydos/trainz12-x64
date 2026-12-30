#include "DisplayInterfaceWGL.h"

#include "DisplayObject.h"
#include "DisplayTextureOpenGL.h"
#include "OpenGLExtensions.h"

#include <jet/VCall.h>
#include <jet/Window.h>

#include <cstdlib>
#include <initializer_list>

namespace Jet {

// The display owns the two library references, independently of any particular window or RC.
class DisplayLibraryWGL {
public:
    JET_HEAP_OBJECT
    virtual ~DisplayLibraryWGL()
    {
        delete gl;
        delete glu;
    }

    virtual bool __cdecl Open(OS* os, const char* glName, const char* gluName, DisplayInterfaceOpenGL*)
    {
        const Options* options = os ? os->GetOptions() : nullptr;
        if (options && options->Get("Disable3dfxSplash")) _putenv("FX_GLIDE_NO_SPLASH=1");
        if (!gl) gl = os ? os->CreateDynamicLibrary() : new DynamicLibrary;
        if (!gl || !gl->Open(glName)) return false;
        if (!glu) glu = os ? os->CreateDynamicLibrary() : new DynamicLibrary;
        return glu && glu->Open(gluName) && Validate(gl, glu);
    }

    virtual bool __cdecl Resolve(PROC* out, const char* name)
    {
        *out = wglGetProcAddress(name);
        return *out != nullptr;
    }

    virtual void __cdecl Initialize(const Options* options, DisplayInterfaceOpenGL*)
    {
        logExtensions = options && options->Get("logExtensions");
        GL::LoadExtensions();
    }

    virtual bool __cdecl Validate(DynamicLibrary* core, DynamicLibrary* utility)
    {
        // The rest of this backend imports OpenGL32 directly. Don't mix its dispatch with a foreign ICD.
        const HMODULE system = GetModuleHandleA("opengl32.dll");
        void* proc;
        for (const char* name : {"glGetString", "wglCreateContext", "wglMakeCurrent", "wglShareLists",
                                 "wglGetCurrentContext", "wglGetCurrentDC", "wglDeleteContext", "wglGetProcAddress"})
            if (!core->Import(&proc, name) || proc != reinterpret_cast<void*>(GetProcAddress(system, name))) return false;
        return utility->Import(&proc, "gluErrorString");
    }

private:
    DynamicLibrary* gl = nullptr;
    DynamicLibrary* glu = nullptr;
    bool logExtensions = false;
};
JET_LAYOUT32(sizeof(DisplayLibraryWGL) == 0x10);

DisplayInterfaceWGL::DisplayInterfaceWGL(Display* display, Window* host, OS* system)
    : DisplayInterfaceOpenGL(display), window(host), os(system), library(new DisplayLibraryWGL)
{
    if (!(GetVersion() & 0x80000000u)) stateFlags = 1;
}

DisplayInterfaceWGL::~DisplayInterfaceWGL()
{
    Destroy();
    delete library;
}

bool __cdecl DisplayInterfaceWGL::LoadLibraryGL(const Options* options)
{
    if (options) {
        String gl, glu;
        if (options->Get("GLLib", gl)) {
            options->Get("GLULib", glu, String("glu32"));
            if (library->Open(os, gl, glu, this)) {
                stateFlags |= 2;
                return true;
            }
        }
    }
    if (!library->Open(os, "OpenGL32", "glu32", this)) return false;
    stateFlags |= 2;
    return true;
}

bool __cdecl DisplayInterfaceWGL::SetVideoFormat(const GL::VideoFormat& format)
{
    HWND host = window ? window->Handle() : nullptr;
    if (!host || !format.id) return false;
    if (deviceContext && WindowFromDC(deviceContext) != host) Destroy();
    if (!deviceContext) deviceContext = GetDC(host);
    if (!deviceContext) return false;

    // SetPixelFormat is legal only once on an HWND, even after its previous RC was deleted.
    const int id = static_cast<int>(format.id);
    const int existing = GetPixelFormat(deviceContext);
    if (existing && existing != id) return false;
    if (!existing) {
        PIXELFORMATDESCRIPTOR request{};
        request.nSize = sizeof request;
        request.nVersion = 1;
        request.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        request.iPixelType = PFD_TYPE_RGBA;
        request.cColorBits = static_cast<BYTE>(format.colorBits);
        request.cAlphaBits = static_cast<BYTE>(format.alphaBits);
        request.cDepthBits = static_cast<BYTE>(format.depthBits);
        request.cStencilBits = static_cast<BYTE>(format.stencilBits);
        if (!SetPixelFormat(deviceContext, id, &request)) {
            Destroy();
            return false;
        }
    }
    if (!sharedContext) sharedContext = wglCreateContext(deviceContext);
    if (!renderContext && sharedContext) {
        renderContext = wglCreateContext(deviceContext);
        if (renderContext && !wglShareLists(sharedContext, renderContext)) {
            Destroy();
            return false;
        }
    }
    if (!MakeCurrent()) {
        Destroy();
        return false;
    }
    descriptor.SetContext(deviceContext, renderContext);
    pixelFormat = id;
    return true;
}

bool DisplayInterfaceWGL::MakeCurrent()
{
    if (!renderContext || !wglMakeCurrent(deviceContext, renderContext)) return false;
    activeDC = deviceContext;
    activeRC = renderContext;
    return true;
}

bool __cdecl DisplayInterfaceWGL::AttachWindow()
{
    if (!window || !renderContext) return false;
    if (!hooked) {
        window->RegisterWindowHook(WindowHook, this);
        hooked = true;
    }
    if (window->GetVisible()) window->Show(true);
    return true;
}

bool __cdecl DisplayInterfaceWGL::InitializeExtensions(const Options* options)
{
    if (!window || !renderContext) return false;
    library->Initialize(options, this);
    stateFlags &= ~12;
    if (!options || !options->Get("noRenderTexture")) {
        if (IsExtensionSupported("WGL_ARB_render_texture")) stateFlags |= 4;
        if (IsExtensionSupported("WGL_NV_render_depth_texture")) stateFlags |= 8;
    }
    return true;
}

void __cdecl DisplayInterfaceWGL::Destroy()
{
    if (hooked) {
        window->ClearWindowHook(this);
        hooked = false;
    }
    RestoreDesktop();
    if (renderContext && wglGetCurrentContext() == renderContext) wglMakeCurrent(nullptr, nullptr);
    if (renderContext) wglDeleteContext(renderContext);
    if (deviceContext) ReleaseDC(WindowFromDC(deviceContext), deviceContext);
    if (sharedContext) wglDeleteContext(sharedContext);
    deviceContext = activeDC = nullptr;
    renderContext = activeRC = sharedContext = nullptr;
    pbuffer = nullptr;  // non-owning cache of the texture-owned shared drawable
    pixelFormat = -1;
    descriptor.SetContext(nullptr, nullptr);
    extensions = nullptr;
    suspended = false;
    stateFlags &= ~12;
}

bool __cdecl DisplayInterfaceWGL::SetVideoMode(const GL::VideoMode& mode)
{
    if (!window || !window->GetVisible()) return false;
    DEVMODEA settings{};
    settings.dmSize = sizeof settings;
    settings.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
    settings.dmPelsWidth = mode.width;
    settings.dmPelsHeight = mode.height;
    settings.dmBitsPerPel = mode.colorBits;
    if (mode.frequency) {
        settings.dmFields |= DM_DISPLAYFREQUENCY;
        settings.dmDisplayFrequency = mode.frequency;
    }
    const char* error;
    switch (ChangeDisplaySettingsA(&settings, CDS_FULLSCREEN)) {
    case DISP_CHANGE_SUCCESSFUL:
        changedMode = true;
        return true;
    case DISP_CHANGE_RESTART: error = "Failed to change display settings: Windows needs to be restarted first"; break;
    case DISP_CHANGE_FAILED: error = "Failed to change display settings"; break;
    case DISP_CHANGE_BADMODE: error = "Failed to change display settings: Bad mode"; break;
    default: error = "Failed to change display settings: Unknown error."; break;
    }
    window->Error(const_cast<char*>(error));
    MakeCurrent();
    return false;
}

void __cdecl DisplayInterfaceWGL::RestoreDesktop()
{
    if (changedMode && ChangeDisplaySettingsA(nullptr, 0) == DISP_CHANGE_SUCCESSFUL) changedMode = false;
}

bool __fastcall DisplayInterfaceWGL::WindowHook(void* self, void* message, int&)
{
    auto& iface = *static_cast<DisplayInterfaceWGL*>(self);
    const auto& msg = *static_cast<const Window::HookMessage*>(message);
    Display* display = iface.owner;
    if (msg.id == WM_SIZE && msg.wParam != SIZE_MINIMIZED) {
        GL::Field<Size>(display, 0x28c) = {LOWORD(msg.lParam), HIWORD(msg.lParam)};
    } else if (msg.id == WM_ACTIVATE) {
        const bool active = LOWORD(msg.wParam) != WA_INACTIVE;
        bool minimized = HIWORD(msg.wParam) != 0;
        const bool exclusive = GL::Field<int>(display, 0x22c) == 2;
        if ((!active || minimized) && !iface.suspended) {
            if (exclusive && GetParent(reinterpret_cast<HWND>(msg.lParam)) != msg.window) {
                if (!minimized) CloseWindow(msg.window);
                iface.RestoreDesktop();
                minimized = true;
            }
        } else if ((active || !minimized) && exclusive && iface.suspended) {
            const auto mode = GL::Field<GL::VideoMode>(display, 0x23c);
            VCall<bool>(display, 0x258, &mode);
            iface.window->Move({0, 0, static_cast<int>(mode.width), static_cast<int>(mode.height)}, true);
            if (minimized) {
                OpenIcon(msg.window);
                ShowWindow(msg.window, SW_SHOW);
                SetFocus(msg.window);
                minimized = false;
            }
        }
        iface.suspended = minimized;
    }
    return false;
}

void DisplayInterfaceWGL::SwapBuffers()
{
    if (deviceContext) ::SwapBuffers(deviceContext);
}

bool __cdecl DisplayInterfaceWGL::IsExtensionSupported(const char* name) const
{
    if (DisplayInterfaceOpenGL::IsExtensionSupported(name)) return true;
    return GL::ext.GetExtensionsStringARB && deviceContext && HasExtension(GL::ext.GetExtensionsStringARB(deviceContext), name);
}

bool __cdecl DisplayInterfaceWGL::SupportsSwapInterval() const
{
    return IsExtensionSupported("WGL_EXT_swap_control");
}

void __cdecl DisplayInterfaceWGL::SetVsync(int interval)
{
    if (GL::ext.SwapInterval) GL::ext.SwapInterval(interval);
}

void* __cdecl DisplayInterfaceWGL::AllocateMemory(unsigned size, int priority)
{
    using Allocate = void*(WINAPI*)(GLsizei, GLfloat, GLfloat, GLfloat);
    const auto allocate = reinterpret_cast<Allocate>(wglGetProcAddress("wglAllocateMemoryNV"));
    if (!allocate) return nullptr;
    return allocate(size, 0, 0, priority == 2 ? 1.0f : priority == 1 ? 0.5f : 0.0f);
}

void __cdecl DisplayInterfaceWGL::FreeMemory(void* address)
{
    using Free = void(WINAPI*)(void*);
    const auto release = reinterpret_cast<Free>(wglGetProcAddress("wglFreeMemoryNV"));
    if (release) release(address);
}

HANDLE __cdecl DisplayInterfaceWGL::CreateBufferRegion(unsigned mask)
{
    using Create = HANDLE(WINAPI*)(HDC, int, UINT);
    const auto create = reinterpret_cast<Create>(wglGetProcAddress("wglCreateBufferRegionARB"));
    return create ? create(activeDC, 0, (mask & 7) << 1) : nullptr;
}

void __cdecl DisplayInterfaceWGL::DeleteBufferRegion(HANDLE region)
{
    using Delete = void(WINAPI*)(HANDLE);
    const auto destroy = reinterpret_cast<Delete>(wglGetProcAddress("wglDeleteBufferRegionARB"));
    if (destroy) destroy(region);
}

PBufferContext* __cdecl DisplayInterfaceWGL::CreatePBuffer(const Size& size, bool colour, bool depth, bool cube,
                                                          bool mip, bool main, bool shared, const SharedContext* group)
{
    return GL::CreatePBuffer(this, size, colour, depth, cube, mip, main, shared, group);
}

void __cdecl DisplayInterfaceWGL::DestroyPBuffer(PBufferContext*& context)
{
    GL::DestroyPBuffer(this, context);
}

bool __cdecl DisplayInterfaceWGL::PBufferLost(const PBufferContext* context)
{
    return GL::PBufferLost(this, context);
}

}  // namespace Jet
