// RenderOpenGL_7c: the local display object, its 161-slot vtable and the display plugin factories.
#pragma once

#include <windows.h>

namespace Jet {
class Matrix4;

namespace GL {
template <class T>
T& Field(void* object, unsigned offset)
{
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(object) + offset);
}

void CopyMatrix(Matrix4& dest, const Matrix4& source);
void InstallTextureSlots(void** table);
bool InitializeContext(void* display);
void ReleaseContext(void* display);
void* CreateState();
void DestroyState(void* context);
void InitializeArrays(void* display, void* context);
void ReleaseArrays(void* context);
void SetTextureTarget(void* display, unsigned unit, unsigned target);
}  // namespace GL

// Creates an OpenGL display. `xterm` selects the windowed XTerm variant (0xfac) over the base one (0xfa8).
void* __cdecl CreateDisplayObject(bool xterm);
void __cdecl InitializeBufferManager(void* display);
void __cdecl DestroyDisplayObject(void* display);

}  // namespace Jet
