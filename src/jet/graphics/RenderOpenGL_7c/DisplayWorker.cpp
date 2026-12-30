// 61388: a non-render context shares the display's objects, but has one worker at a time.
#include "DisplayInterfaceWGL.h"
#include "DisplayObject.h"

#include <jet/Window.h>

namespace Jet {

class NonRenderContext : public ReferenceCount {
public:
    virtual bool __cdecl Initialize(Display* display) = 0;
    virtual bool __cdecl BindToThread() = 0;
    virtual bool __cdecl UnbindFromThread() = 0;

protected:
    __declspec(dllimport) NonRenderContext();
    __declspec(dllimport) ~NonRenderContext() override;
};

class NonRenderContextWGL final : public NonRenderContext {
public:
    JET_HEAP_OBJECT

    ~NonRenderContextWGL() override
    {
        if (rc) wglDeleteContext(rc);
        if (dc) ReleaseDC(window, dc);
    }

    bool __cdecl Initialize(Display* display) override
    {
        SingleLock guard(&lock, true);
        auto* host = GL::Field<Window*>(display, 0x40);
        auto* iface = GL::Field<DisplayInterfaceWGL*>(display, 0xf00);
        if (!host || !host->Handle() || !iface || !iface->sharedContext || rc) return false;
        owner = display;
        window = host->Handle();
        dc = GetDC(window);
        if (!dc) return false;
        rc = wglCreateContext(dc);
        if (rc && wglShareLists(iface->sharedContext, rc)) return true;
        if (rc) wglDeleteContext(rc);
        rc = nullptr;
        ReleaseDC(window, dc);
        dc = nullptr;
        SetLastError(0);
        return false;
    }

    bool __cdecl BindToThread() override
    {
        SingleLock guard(&lock, true);
        const auto id = Thread::GetCurrentId();
        // 0xec69: repeated binds succeed but do not increase a recursion count.
        if (thread == id) return true;
        if (thread || !rc || !wglMakeCurrent(dc, rc)) return false;
        thread = id;
        return true;
    }

    bool __cdecl UnbindFromThread() override
    {
        SingleLock guard(&lock, true);
        if (thread != Thread::GetCurrentId() || !wglMakeCurrent(nullptr, nullptr)) return false;
        thread = 0;
        return true;
    }

private:
    unsigned long thread = 0;  // +08
    HGLRC rc = nullptr;        // +0c
    HWND window = nullptr;     // +10
    HDC dc = nullptr;          // +14
    Display* owner = nullptr;  // +18, borrowed
    CriticalSection lock;      // +1c
};
JET_LAYOUT32(sizeof(NonRenderContextWGL) == 0x28);

namespace GL {
ReferenceCount* __cdecl CreateWorkerContext(const Display*)
{
    return new NonRenderContextWGL;
}
}  // namespace GL
}  // namespace Jet
