// RenderOpenGL_7c: the local display object, its 161-slot vtable and the display plugin factories.
#pragma once

#include <windows.h>

namespace Jet {
class DisplayInterfaceWGL;
class Options;
class Matrix4;

namespace GL {
template <class T>
T& Field(void* object, unsigned offset)
{
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(object) + offset);
}

void CopyMatrix(Matrix4& dest, const Matrix4& source);
void MultiplyMatrix(Matrix4& dest, const Matrix4& left);
void InstallTextureSlots(void** table);
bool InitializeContext(void* display, const Options* options);
DisplayInterfaceWGL* EnsureInterface(void* display);
void ConstructState(void* storage);
void DestructState(void* storage);
void InstallDeviceSlots(void** table);
void InstallTransformSlots(void** table);
void InitializeArrays(void* display, void* context);
void ReleaseArrays(void* context);
void SetTextureTarget(void* display, unsigned unit, unsigned target);
}  // namespace GL

// Creates an OpenGL display. `xterm` selects the windowed XTerm variant (0xfac) over the base one (0xfa8).
void* __cdecl CreateDisplayObject(bool xterm);
void __cdecl DestroyDisplayObject(void* display);
extern "C" void __cdecl JetGetPluginsRenderOpenGL();

}  // namespace Jet
