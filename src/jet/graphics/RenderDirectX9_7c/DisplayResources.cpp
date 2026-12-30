#include "DisplayResources.h"

namespace Jet {

DX9TextureRegistry& DX9RegisteredTextures(Display* display)
{
    return *reinterpret_cast<DX9TextureRegistry*>(reinterpret_cast<unsigned char*>(display) + 0x1be4);
}

DisplayTexture* __cdecl DX9CreateTexture(Display* display)
{
    return new DisplayTextureDirectX9(display);
}

void __cdecl DX9DestroyTextureBuffers(Display* display)
{
    const auto& textures = DX9RegisteredTextures(display);
    for (unsigned index = 0; index < textures.Count(); ++index)
        textures[index].texture->DestroyD3DTextureBuffer();
}

bool __cdecl DX9ReCreateTextureBuffers(Display* display)
{
    const auto& textures = DX9RegisteredTextures(display);
    bool success = true;
    for (unsigned index = 0; index < textures.Count(); ++index) {
        const auto& data = textures[index];
        if (!data.texture->ReCreateD3DTextureBuffer(data)) success = false;
    }
    return success;
}

}
