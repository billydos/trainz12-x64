#pragma once

#include "RenderDirectX9.h"

namespace Jet {

using DX9TextureRegistry = FastDynamicArray<TextureCreationData, 10>;
JET_LAYOUT32(sizeof(DX9TextureRegistry) == 4);
JET_LAYOUT32(sizeof(DX9TextureRegistry::Chunk) == 0x14c);
JET_LAYOUT32(offsetof(TextureCreationData, texture) == 0x1c);

DX9TextureRegistry& DX9RegisteredTextures(Display* display);
DisplayTexture* __cdecl DX9CreateTexture(Display* display);
void __cdecl DX9DestroyTextureBuffers(Display* display);
bool __cdecl DX9ReCreateTextureBuffers(Display* display);

}
