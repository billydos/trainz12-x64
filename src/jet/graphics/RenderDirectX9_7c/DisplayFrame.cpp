#include "DisplayFrame.h"
#include "DisplayResources.h"

#include <jet/VCall.h>

#include <cstring>

namespace Jet {

// The effect loaded at RVA 0x1600 and its lost flag are shared, not display members.
ID3DXEffect* dx9Effect;
bool dx9EffectLost;

namespace {

using BaseFrame = void(__cdecl*)(Display*, float);
extern "C" BaseFrame DX9BaseBeginFrame;
extern "C" BaseFrame DX9BaseEndFrame;
#pragma comment(linker, "/alternatename:_DX9BaseBeginFrame=__imp_?BeginFrame@Display@Jet@@UAAXM@Z")
#pragma comment(linker, "/alternatename:_DX9BaseEndFrame=__imp_?EndFrame@Display@Jet@@UAAXM@Z")

template <class T>
T& Field(Display* display, unsigned offset)
{
    return *reinterpret_cast<T*>(reinterpret_cast<unsigned char*>(display) + offset);
}

IDirect3DDevice9* Device(Display* display) { return Field<IDirect3DDevice9*>(display, 0xf08); }

void NotifyEffect(unsigned slot)
{
    if (!dx9Effect) return;
    using Notify = HRESULT(WINAPI*)(ID3DXEffect*);
    (*reinterpret_cast<Notify**>(dx9Effect))[slot](dx9Effect);
}

bool Present(Display* display)
{
    if (Device(display)->Present(nullptr, nullptr, nullptr, nullptr) == D3D_OK) return true;
    VCall<bool>(display, 0x264);
    return false;
}

}

// DisplayDirectX9 +0x264, RVA 0x5350.
bool __cdecl DX9LoseDevice(Display* display)
{
    auto& renderable = Field<unsigned char>(display, 0x49);
    if (!renderable) return true;
    renderable = 0;
    DX9DestroyTextureBuffers(display);
    VCall<void>(Field<void*>(display, 0x20c), 0x08);
    NotifyEffect(0x114 / 4); // ID3DXEffect::OnLostDevice
    Field<unsigned char>(display, 0x1060) = 0;
    dx9EffectLost = true;
    return true;
}

// DisplayDirectX9 +0x260, RVA 0x5870.
bool __cdecl DX9CheckDevice(Display* display, bool forceReset)
{
    const HRESULT status = Device(display)->TestCooperativeLevel();
    const auto& window = Field<Size>(display, 0x28c);
    auto& current = Field<Size>(display, 0x19d4);
    const auto resized = [&] { return current.w != window.w || current.h != window.h; };
    if (!forceReset && status == D3D_OK && !resized()) return true;

    VCall<bool>(display, 0x264);
    if (status != D3D_OK && status != D3DERR_DEVICENOTRESET) return false;
    auto& parameters = Field<D3DPRESENT_PARAMETERS>(display, 0x1998);
    if (resized()) {
        current = window;
        std::memset(Field<unsigned char*>(display, 0x54) + 0x44, 0, 2 * sizeof(Rect));
        parameters.BackBufferWidth = current.w;
        parameters.BackBufferHeight = current.h;
    }
    if (Device(display)->Reset(&parameters) != D3D_OK || !DX9ReCreateTextureBuffers(display)) return false;

    VCall<void>(Field<void*>(display, 0x20c), 0x0c);
    VCall<void>(display, 0x268);
    VCall<bool>(display, 0x174, Field<unsigned char*>(display, 0x54), false, false, static_cast<const Options*>(nullptr));
    Field<VertexProgramManager*>(display, 0x224)->RestorePrograms();
    NotifyEffect(0x118 / 4); // ID3DXEffect::OnResetDevice
    Field<unsigned char>(display, 0x49) = 1;
    dx9EffectLost = false;
    return true;
}

// DisplayDirectX9 +0x44, RVA 0x59e0.
void __cdecl DX9BeginFrame(Display* display, float delta)
{
    DX9BaseBeginFrame(display, delta);
    VCall<void>(Field<void*>(display, 0x20c), 0x44);
    if (!VCall<bool>(display, 0x260, false) || !Field<unsigned char>(display, 0x49) ||
        !Field<unsigned char>(display, 0x1063)) return;
    if (Field<unsigned char>(display, 0x294) && Field<unsigned>(display, 0x3c) > 1 && !Present(display)) return;
    auto& inScene = Field<unsigned char>(display, 0x1060);
    if (!inScene) {
        Device(display)->BeginScene();
        inScene = 1;
    }
}

// DisplayDirectX9 +0x48, RVA 0x5a90. EndFrame ignores the check result and reads the flags again.
void __cdecl DX9EndFrame(Display* display, float delta)
{
    DX9BaseEndFrame(display, delta);
    VCall<bool>(display, 0x260, false);
    if (!Field<unsigned char>(display, 0x49) || !Field<unsigned char>(display, 0x1063)) return;
    auto& inScene = Field<unsigned char>(display, 0x1060);
    if (inScene) {
        Device(display)->EndScene();
        inScene = 0;
    }
    if (!Field<unsigned char>(display, 0x294)) Present(display);
}

}
