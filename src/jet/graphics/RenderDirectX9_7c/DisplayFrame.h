#pragma once

#include "RenderDirectX9.h"

struct ID3DXEffect;

namespace Jet {

extern ID3DXEffect* dx9Effect;
extern bool dx9EffectLost;

void __cdecl DX9BeginFrame(Display* display, float delta);
void __cdecl DX9EndFrame(Display* display, float delta);
bool __cdecl DX9CheckDevice(Display* display, bool forceReset);
bool __cdecl DX9LoseDevice(Display* display);

}
