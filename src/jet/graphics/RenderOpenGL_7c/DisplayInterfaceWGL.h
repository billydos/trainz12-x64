// RenderOpenGL_7c: Window and WGL context owner (61388, vtable RVA 0x292dc).
#pragma once

#include "DisplayInterface.h"

#include <windows.h>

namespace Jet {

class DisplayLibraryWGL;
class Window;

class DisplayInterfaceWGL : public DisplayInterfaceOpenGL {
public:
    DisplayInterfaceWGL(Display* display, Window* window, OS* os);
    ~DisplayInterfaceWGL() override;
    DisplayInterfaceWGL(const DisplayInterfaceWGL&) = delete;
    DisplayInterfaceWGL& operator=(const DisplayInterfaceWGL&) = delete;

    void __cdecl Destroy() override;
    void* __cdecl AllocateMemory(unsigned size, int priority) override;
    void __cdecl FreeMemory(void* address) override;
    bool __cdecl IsExtensionSupported(const char* name) const override;
    PBufferContext* __cdecl CreatePBuffer(const Size&, bool colour, bool depth, bool cube, bool mip,
                                         bool main, bool shared, const SharedContext*) override;
    void __cdecl DestroyPBuffer(PBufferContext*&) override;
    bool __cdecl SupportsSwapInterval() const override;
    void __cdecl SetVsync(int interval) override;
    HANDLE __cdecl CreateBufferRegion(unsigned mask) override;
    void __cdecl DeleteBufferRegion(HANDLE region) override;
    bool __cdecl LoadLibraryGL(const Options*) override;
    bool __cdecl InitializeExtensions(const Options*) override;
    bool __cdecl GetDesktopMode(GL::VideoMode&) const override;
    bool __cdecl EnumerateModes(GL::Modes&) const override;
    bool __cdecl EnumerateFormats(GL::Formats&, bool hardware, bool software) const override;
    bool __cdecl SetVideoMode(const GL::VideoMode&) override;
    bool __cdecl SetVideoFormat(const GL::VideoFormat&) override;
    bool __cdecl AttachWindow() override;
    void __cdecl RestoreDesktop() override;
    bool __cdecl PBufferLost(const PBufferContext*) override;
    ContextDescriptorOpenGL* __cdecl GetContext() override { return &descriptor; }

    void SwapBuffers();
    bool MakeCurrent();
    HDC DeviceContext() const { return deviceContext; }
    HGLRC RenderContext() const { return renderContext; }
    int PixelFormat() const { return pixelFormat; }

    Window* window;                         // +10
    OS* os;                                 // +14
    DisplayLibraryWGL* library;             // +18
    HDC deviceContext = nullptr;            // +1c
    HGLRC renderContext = nullptr;          // +20
    HGLRC sharedContext = nullptr;          // +24
    HDC activeDC = nullptr;                 // +28
    HGLRC activeRC = nullptr;               // +2c
    void* pbuffer = nullptr;                // +30
    int pixelFormat = -1;                   // +34
    unsigned char stateFlags = 0;           // +38: NT, loaded, render texture, depth texture
    ContextDescriptorOpenGLWGL descriptor;  // +3c

private:
    static bool __fastcall WindowHook(void* self, void* message, int& result);
};
JET_LAYOUT32(sizeof(DisplayInterfaceWGL) == 0x48);
JET_LAYOUT32(offsetof(DisplayInterfaceWGL, deviceContext) == 0x1c && offsetof(DisplayInterfaceWGL, descriptor) == 0x3c);

}  // namespace Jet
