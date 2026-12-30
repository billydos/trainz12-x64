#pragma once

#include <jet/RenderSystem.h>
#include <jet/Texture.h>

namespace Jet {

class RenderTexture : public Layer {
public:
    explicit RenderTexture(int priority);
    RenderTexture(const RenderTexture& other);
    RenderTexture& operator=(const RenderTexture& other);
    ~RenderTexture() override;
    JET_HEAP_ARRAYS

    void __cdecl Render() override;
    void __cdecl Update(float time) override;
    virtual void __cdecl Create(Display* display, const Size& size, DisplayFormat& format, unsigned int levels,
                                TextureAutoMip autoMip, unsigned int depth, float anisotropy,
                                TextureFilter minFilter, TextureFilter magFilter, TextureFilter mipFilter,
                                TextureWrap wrapS, TextureWrap wrapT, const RenderTextureConstruct& construct);
    virtual void __cdecl Bind(unsigned int unit);
    virtual bool __cdecl CanMip() const;

    DisplayTexture* texture;
};
JET_LAYOUT32(sizeof(RenderTexture) == 0x24 && offsetof(RenderTexture, texture) == 0x20);

}
