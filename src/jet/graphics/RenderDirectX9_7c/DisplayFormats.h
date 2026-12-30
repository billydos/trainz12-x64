#pragma once

#include "RenderDirectX9.h"

namespace Jet {

constexpr unsigned kDX9FormatCount = 29;

bool __cdecl DX9SupportsCompression(const Display* display, unsigned compression);
const DisplayFormat* __cdecl DX9ConversionTarget(const Display* display, const DisplayFormat* format);
void __cdecl DX9InitializeFormats(Display* display, const Options* options);

DirectXFormat* __cdecl DX9FormatEntry(unsigned id);
DirectXFormat* __cdecl DX9ResolveFormat(const DisplayFormat& format);
DirectXFormat* __cdecl DX9CheckFormat(const DisplayFormat& format, void*& data, int& pitch,
                                      int& left, int& top, int width, int height);

}
