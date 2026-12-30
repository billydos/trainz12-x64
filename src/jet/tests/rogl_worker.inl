#include "DisplayInterfaceWGL.h"
#include "DisplayObject.h"

#include <jet/VCall.h>
#include <jet/Window.h>

#include <GL/gl.h>
#include <barrier>
#include <thread>

static bool CheckWorker(void* display)
{
    const HDC dc = wglGetCurrentDC();
    const HGLRC main = wglGetCurrentContext();
    const HWND host = WindowFromDC(dc);
    if (!host || !main || IsWindowVisible(host)) return false;
    auto* context = Jet::VCall<Jet::ReferenceCount*>(display, 0xb4);
    if (!context) return false;
    // Borrow only for Initialize: the worker acquires its own DC and shares our GL namespace.
    Jet::Window window(nullptr);
    window.SetContextOnly(true);
    window.SetHandle(host);
    Jet::DisplayInterfaceWGL iface(static_cast<Jet::Display*>(display), &window, nullptr);
    iface.sharedContext = main;
    auto& hostSlot = Jet::GL::Field<Jet::Window*>(display, 0x40);
    auto& interfaceSlot = Jet::GL::Field<Jet::DisplayInterfaceWGL*>(display, 0xf00);
    auto* oldHost = hostSlot;
    auto* oldInterface = interfaceSlot;
    hostSlot = &window;
    interfaceSlot = &iface;
    const bool initialized = Jet::VCall<bool>(context, 0x08, display);
    hostSlot = oldHost;
    interfaceSlot = oldInterface;
    iface.sharedContext = nullptr;
    window.SetHandle(nullptr);
    if (!initialized) {
        context->ReleaseReference();
        return false;
    }

    GLint previous;
    GLuint texture;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBindTexture(GL_TEXTURE_2D, previous);
    glFinish();
    std::barrier handoff(2);
    bool workerOK = false;
    std::thread worker([&] {
        const bool bound = Jet::VCall<bool>(context, 0x0c);
        const auto rc = wglGetCurrentContext();
        const bool repeated = bound && rc && rc != main && glIsTexture(texture) &&
                              Jet::VCall<bool>(context, 0x0c) && wglGetCurrentContext() == rc;
        handoff.arrive_and_wait();
        handoff.arrive_and_wait();
        const bool released = Jet::VCall<bool>(context, 0x10);
        workerOK = repeated && released && !wglGetCurrentContext() && !Jet::VCall<bool>(context, 0x10);
    });
    handoff.arrive_and_wait();
    const bool blocked = !Jet::VCall<bool>(context, 0x0c) && !Jet::VCall<bool>(context, 0x10) &&
                         wglGetCurrentContext() == main && wglGetCurrentDC() == dc;
    handoff.arrive_and_wait();
    worker.join();
    const bool rebound = Jet::VCall<bool>(context, 0x0c) && wglGetCurrentContext() != main && glIsTexture(texture);
    const bool released = Jet::VCall<bool>(context, 0x10);
    const bool restored = wglMakeCurrent(dc, main) != FALSE;
    const bool destroyed = context->ReleaseReference();
    if (!restored) return false;
    glDeleteTextures(1, &texture);
    return workerOK && blocked && rebound && released && destroyed && glGetError() == GL_NO_ERROR;
}
