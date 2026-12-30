#pragma once

#include "RenderDirectX9.h"

namespace Jet {

bool __cdecl DX9InitializeCaps(Display* display, const Options* options);
bool __cdecl DX9CheckExtension(const Display* display, int id);
float __cdecl DX9MaxAnisotropy(const Display* display);
void __cdecl DX9SetMaxAnisotropy(Display* display, float requested);

}
