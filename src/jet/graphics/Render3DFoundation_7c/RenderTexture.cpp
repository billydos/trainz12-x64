#include "RenderTexture.h"

#include "../../core/KernelStandard_7c/X87.h"

namespace Jet {

// The layer constructor leaves the texture slot untouched; Create supplies it. Both copies share the pointer.
RenderTexture::RenderTexture(int priority) : Layer(PString("RenderTexture"), priority, true) {}
RenderTexture::RenderTexture(const RenderTexture& other) = default;
RenderTexture& RenderTexture::operator=(const RenderTexture& other) = default;

RenderTexture::~RenderTexture()
{
    delete texture;
    texture = nullptr;
}

void __cdecl RenderTexture::Create(Display* display, const Size& size, DisplayFormat&, unsigned int levels,
                                   TextureAutoMip autoMip, unsigned int depth, float anisotropy,
                                   TextureFilter minFilter, TextureFilter magFilter, TextureFilter mipFilter,
                                   TextureWrap wrapS, TextureWrap wrapT, const RenderTextureConstruct& construct)
{
    // 0x21c70 ignores the caller's format and keeps the new texture even if the device rejects Create.
    DisplayFormat format(static_cast<DFormatId>(3));
    texture = VCall<DisplayTexture*>(display, 0x98);
    X87Copy(anisotropy, anisotropy);
    texture->Create(size, format, TextureDimension{}, levels, autoMip, depth, anisotropy, static_cast<TextureHint>(1),
                    minFilter, magFilter, mipFilter, wrapS, wrapT, construct);
}

void __cdecl RenderTexture::Bind(unsigned int unit) { texture->Bind(unit); }
bool __cdecl RenderTexture::CanMip() const { return false; }

// Both Layer callbacks share the empty implementation at 0x21cf0.
void __cdecl RenderTexture::Render() {}
void __cdecl RenderTexture::Update(float) {}

}
