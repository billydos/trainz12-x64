// DebugSupport_7c, 0x10001110..0x1000122b and 0x10002960..0x100032e2.
#include "DebugTextureView.h"

#include <jet/Render2DCore.h>
#include <jet/Texture.h>
#include "../../core/KernelStandard_7c/X87.h"

namespace Jet {

DebugTextureView::DebugTextureView() : Overlay(PString("DebugTextureView"), 10, true)
{
    overlayFlags |= 2;
}

// 0x100027f0 copies the pointer array, not the records or their texture references.
DebugTextureView::DebugTextureView(const DebugTextureView&) = default;
DebugTextureView& DebugTextureView::operator=(const DebugTextureView&) = default;

DebugTextureView::~DebugTextureView()
{
    for (unsigned i = 0; i < textures.Count(); ++i) {
        delete textures[i];
        textures[i] = nullptr;
    }
}

DebugTextureView::TexInfo::TexInfo(const Texture* value) : texture(value)
{
    texture->AddReference();
}

DebugTextureView::TexInfo::~TexInfo()
{
    if (texture) texture->ReleaseReference();
}

void DebugTextureView::Append(TexInfo* info, const Vector4* bounds)
{
    if (bounds) {
        X87Copy(info->bounds.x, bounds->x);
        X87Copy(info->bounds.y, bounds->y);
        X87Copy(info->bounds.z, bounds->z);
        X87Copy(info->bounds.w, bounds->w);
    } else {
        info->cell = nextCell++;
    }
    textures.Add(info);
}

void __cdecl DebugTextureView::AddTexture(const Texture* texture) { Append(new TexInfo(texture), nullptr); }
void __cdecl DebugTextureView::AddTexture(const DisplayTexture* texture) { Append(new TexInfo(texture), nullptr); }
void __cdecl DebugTextureView::AddTexture(const Texture* texture, const Vector4& bounds)
{
    Append(new TexInfo(texture), &bounds);
}
void __cdecl DebugTextureView::AddTexture(const DisplayTexture* texture, const Vector4& bounds)
{
    Append(new TexInfo(texture), &bounds);
}

void __cdecl DebugTextureView::RemoveTexture(const Texture* texture)
{
    for (unsigned i = 0; i < textures.Count(); ++i) {
        if (textures[i]->texture != texture) continue;
        auto it = textures.Index(i);
        DeleteTexture(it);
        return;
    }
}

void __cdecl DebugTextureView::RemoveTexture(const DisplayTexture* texture)
{
    for (unsigned i = 0; i < textures.Count(); ++i) {
        if (textures[i]->displayTexture != texture) continue;
        auto it = textures.Index(i);
        DeleteTexture(it);
        return;
    }
}

void __cdecl DebugTextureView::DeleteTexture(Array<TexInfo*, 128>::Iterator& it)
{
    TexInfo* entry = (*it.array)[it.index];
    const int cell = entry->cell;
    delete entry;
    (*it.array)[it.index] = nullptr;
    textures.RemoveFast(it.index);
    it = textures.Index(it.index);
    // Existing cells close the gap, but 0x100031c0 leaves the insertion counter alone.
    if (cell < 0) return;
    for (unsigned i = 0; i < textures.Count(); ++i)
        if (textures[i]->cell > cell) --textures[i]->cell;
}

void __cdecl DebugTextureView::Render()
{
    const RenderKernel* kernel = Kernel();
    Display* display = kernel->GetDisplay();
    VCall<void>(display, 0x50);
    const bool alphaTest = display->GetAlphaTestMode();
    const bool textured = VCall<bool>(display, 0xa8);
    const bool blend = display->GetAlphaBlendMode();
    VCall<void>(display, 0xac, true);
    display->SetAlphaBlendMode(false);

    const Size& size = display->GetTargetSize();
    const float width = 1.0f / columns;
    const float height = (static_cast<float>(size.w) / size.h) * width;
    for (auto it = textures.First(); it.array;) {
        const TexInfo* info = textures[it.index];
        const DisplayTexture* image = info->displayTexture;
        if (!image) {
            if (info->texture->GetReferenceCount() == 1) {
                DeleteTexture(it);
                continue;
            }
            image = info->texture->GetDisplayTexture();
        }
        try {
            info = textures[it.index];
            Vector4 bounds;
            if (info->cell < 0) {
                bounds = info->bounds;
            } else {
                const int x = info->cell % columns, y = info->cell / columns;
                bounds = {1.0f - (x + 1) * width, y * height, 1.0f - x * width, (y + 1) * height};
            }
            display->SetAlphaTestMode(info->alphaTest);
            DrawQuad(display, image, bounds);
            it = textures.Index(it.index + 1);
        } catch (...) {
            // 0x1000303f drops the failed entry and retries the slot filled from the tail.
            DeleteTexture(it);
        }
    }
    display->SetAlphaTestMode(alphaTest);
    VCall<void>(display, 0xac, textured);
    display->SetAlphaBlendMode(blend);
}

void __cdecl DebugTextureView::DrawQuad(Display* display, const DisplayTexture* image, const Vector4& b) const
{
    if (!image) return;
    const Size& size = image->GetSize();
    float u = 1.0f, v = 1.0f;
    if (size.w > size.h) v = static_cast<float>(size.h) / size.w;
    else u = static_cast<float>(size.w) / size.h;
    SpriteVertex vertices[] = {
        {b.x, b.y, 0, ~0ul, 0, v}, {b.z, b.y, 0, ~0ul, u, v},
        {b.z, b.w, 0, ~0ul, u, 0}, {b.x, b.w, 0, ~0ul, 0, 0},
    };
    image->Bind(0);
    display->DrawUser(0x13, 5, 2, vertices, 4);
}

}  // namespace Jet
