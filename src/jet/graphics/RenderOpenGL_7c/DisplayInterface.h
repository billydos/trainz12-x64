// RenderOpenGL_7c: internal platform interface (61388, vtable RVA 0x2926c).
#pragma once

#include "DisplayModes.h"
#include "RenderOpenGLTypes.h"

namespace Jet {

struct PBufferContext;

class DisplayInterfaceOpenGL {
public:
    explicit DisplayInterfaceOpenGL(Display* display) : owner(display) {}
    virtual ~DisplayInterfaceOpenGL() = default;
    JET_HEAP_OBJECT

    virtual void __cdecl Destroy() = 0;
    virtual void* __cdecl AllocateMemory(unsigned size, int priority) = 0;
    virtual void __cdecl FreeMemory(void* address) = 0;
    virtual bool __cdecl HasExtension(const char* list, const char* name) const;
    virtual bool __cdecl IsExtensionSupported(const char* name) const;
    virtual PBufferContext* __cdecl CreatePBuffer(const Size&, bool colour, bool depth, bool cube, bool mip,
                                                 bool main, bool shared, const SharedContext*) = 0;
    virtual void __cdecl DestroyPBuffer(PBufferContext*&) = 0;
    virtual bool __cdecl SupportsSwapInterval() const = 0;
    virtual void __cdecl SetVsync(int interval) = 0;
    virtual void* __cdecl CreateBufferRegion(unsigned mask) = 0;
    virtual void __cdecl DeleteBufferRegion(void* region) = 0;
    virtual bool __cdecl LoadLibraryGL(const Options*) = 0;
    virtual bool __cdecl InitializeExtensions(const Options*) = 0;
    virtual bool __cdecl GetDesktopMode(GL::VideoMode&) const = 0;
    virtual bool __cdecl EnumerateModes(GL::Modes&) const = 0;
    virtual bool __cdecl EnumerateFormats(GL::Formats&, bool hardware, bool software) const = 0;
    virtual bool __cdecl SetVideoMode(const GL::VideoMode&) = 0;
    virtual bool __cdecl SetVideoFormat(const GL::VideoFormat&) = 0;
    virtual bool __cdecl AttachWindow() = 0;
    virtual void __cdecl RestoreDesktop() = 0;
    virtual bool __cdecl PBufferLost(const PBufferContext*) = 0;
    virtual ContextDescriptorOpenGL* __cdecl GetContext() = 0;

    Display* owner;                     // +04, not a ReferenceCount
    bool suspended = false;             // +08
    bool hooked = false;
    bool changedMode = false;
    mutable const char* extensions = nullptr;  // +0c
};
JET_LAYOUT32(sizeof(DisplayInterfaceOpenGL) == 0x10);

}  // namespace Jet
