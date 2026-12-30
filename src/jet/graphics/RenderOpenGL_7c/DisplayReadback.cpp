#include "DisplayReadback.h"

#include "DisplayInterfaceWGL.h"
#include "DisplayObject.h"
#include "OpenGLExtensions.h"

#include <jet/RenderSystem.h>

namespace Jet {
namespace {
using SaveRegion = BOOL(WINAPI*)(HANDLE, int, int, int, int);
using RestoreRegion = BOOL(WINAPI*)(HANDLE, int, int, int, int, int, int);
SaveRegion saveRegion;
RestoreRegion restoreRegion;
}  // namespace

class DisplaySaveBuffer : public ReferenceCount {
public:
    virtual bool __cdecl Save(const Rect& area) = 0;
    virtual bool __cdecl Restore(const Rect& destination, const Point& source) = 0;

protected:
    __declspec(dllimport) explicit DisplaySaveBuffer(unsigned type);
    __declspec(dllimport) ~DisplaySaveBuffer() override;
    unsigned type;
};
JET_LAYOUT32(sizeof(DisplaySaveBuffer) == 0x0c);

class DisplaySaveBufferOpenGL final : public DisplaySaveBuffer {
public:
    JET_HEAP_OBJECT

    DisplaySaveBufferOpenGL(DisplayInterfaceWGL* iface, unsigned mask)
        : DisplaySaveBuffer(mask), interfaceWGL(iface), region(iface->CreateBufferRegion(type)) {}

    ~DisplaySaveBufferOpenGL() override { interfaceWGL->DeleteBufferRegion(region); }

    bool __cdecl Save(const Rect& area) override
    {
        return saveRegion(region, area.x, area.y, area.w, area.h) != FALSE;
    }

    bool __cdecl Restore(const Rect& area, const Point& source) override
    {
        return restoreRegion(region, area.x, area.y, area.w, area.h, source.x, source.y) != FALSE;
    }

    static DisplaySaveBuffer* __cdecl Create(Display* display, unsigned mask)
    {
        if (!mask || !GL::Field<bool>(display, 0xf4b)) return nullptr;
        auto* iface = GL::Field<DisplayInterfaceWGL*>(display, 0xf00);
        if (!iface) return nullptr;
        auto* buffer = new DisplaySaveBufferOpenGL(iface, mask);
        if (buffer->region) return buffer;
        buffer->ReleaseReference();
        return nullptr;
    }

private:
    DisplayInterfaceWGL* interfaceWGL;  // borrowed from the display
    HANDLE region;
};
JET_LAYOUT32(sizeof(DisplaySaveBufferOpenGL) == 0x14);

namespace GL {
void InitializeReadback(void* display)
{
    const char* extensions = ext.GetExtensionsStringARB ? ext.GetExtensionsStringARB(wglGetCurrentDC()) : nullptr;
    saveRegion = reinterpret_cast<SaveRegion>(wglGetProcAddress("wglSaveBufferRegionARB"));
    restoreRegion = reinterpret_cast<RestoreRegion>(wglGetProcAddress("wglRestoreBufferRegionARB"));
    Field<bool>(display, 0xf4b) = HasExtension(extensions, "WGL_ARB_buffer_region") && saveRegion && restoreRegion &&
                                  wglGetProcAddress("wglCreateBufferRegionARB") && wglGetProcAddress("wglDeleteBufferRegionARB");
}

// Both slots use GL's lower-left coordinates and return the bottom row first.
template <GLenum Format, GLenum Type>
static bool __cdecl ReadPixels(Display* display, const Rect* area, void* destination)
{
    if (!area || !destination) return false;
    const Size& size = display->GetTargetSize();
    if (static_cast<long long>(area->x) + area->w > size.w || static_cast<long long>(area->y) + area->h > size.h)
        return false;
    glReadPixels(area->x, area->y, area->w, area->h, Format, Type, destination);
    return true;
}

void InstallReadbackSlots(void** table)
{
    table[0xd4 / 4] = reinterpret_cast<void*>(&ReadPixels<GL_BGRA_EXT, GL_UNSIGNED_BYTE>);
    table[0xd8 / 4] = reinterpret_cast<void*>(&ReadPixels<GL_DEPTH_COMPONENT, GL_FLOAT>);
    table[0xdc / 4] = reinterpret_cast<void*>(&DisplaySaveBufferOpenGL::Create);
}
}  // namespace GL
}  // namespace Jet
