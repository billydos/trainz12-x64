#pragma once

#include "RenderDirectX9.h"

namespace Jet::DX9 {

template <class T>
T& Field(void* object, unsigned offset)
{
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(object) + offset);
}

inline IDirect3DDevice9* Device(void* display) { return Field<IDirect3DDevice9*>(display, 0xf08); }
inline IDirect3DDevice9* CachedDevice(void* display) { return Field<IDirect3DDevice9*>(display, 0x468c); }

// The display keeps a second device reference and suppresses duplicate state changes outside replay.
template <class T>
bool Changed(void* display, unsigned offset, T value)
{
    auto& cached = Field<T>(display, offset);
    if (!Field<bool>(display, 0x4688) && cached == value) return false;
    cached = value;
    return true;
}

inline void RenderState(void* display, unsigned state, DWORD value)
{
    if (Changed(display, 0x1c18 + state * 4, value))
        CachedDevice(display)->SetRenderState(static_cast<D3DRENDERSTATETYPE>(state), value);
}

inline void StageState(void* display, unsigned stage, unsigned state, DWORD value)
{
    if (Changed(display, 0x2018 + stage * 0x100 + state * 4, value))
        CachedDevice(display)->SetTextureStageState(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(state), value);
}

inline void SamplerState(void* display, unsigned stage, unsigned state, DWORD value)
{
    if (Changed(display, 0x2818 + stage * 0x100 + state * 4, value))
        CachedDevice(display)->SetSamplerState(stage, static_cast<D3DSAMPLERSTATETYPE>(state), value);
}

void InstallLifetime(void** slots);
void InstallReadback(void** slots);
void InstallStates(void** slots);
void InstallTransforms(void** slots);
void InstallDraw(void** slots);
void InstallShaders(void** slots);
void InstallTextures(void** slots);
void InstallModes(void** slots);
void InstallDevice(void** slots);
void ResetCache(Display* display);
void* CreateBufferManager(unsigned streams);

}
