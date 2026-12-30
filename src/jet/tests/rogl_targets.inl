#include "DisplayInterfaceWGL.h"
#include "OpenGLExtensions.h"

static bool CheckMainDrawable(Display* display, DisplayInterfaceWGL& iface)
{
    const int attribute = 0x202d; // WGL_DRAW_TO_PBUFFER_ARB
    int supported = 0;
    if (!GL::ext.GetPixelFormatAttribivARB ||
        !GL::ext.GetPixelFormatAttribivARB(iface.deviceContext, iface.pixelFormat, 0, 1, &attribute, &supported))
        return false;
    if (!supported) {
        std::printf("Window pixel format does not support a main-context pbuffer\n");
        return true;
    }
    const RenderTextureConstruct target(static_cast<TextureTarget>(1), true, false, true, nullptr);
    DisplayTextureOpenGL texture(display);
    if (!texture.Create({4, 4}, DisplayFormat(DFORMAT_DEFAULT), {}, 1, {}, 1, 1, {}, {}, {}, {}, {}, {}, target))
        return false;
    void* const state = GL::Field<void*>(display, 0x54);
    display->SetRenderTarget(&texture, 0);
    if (wglGetCurrentDC() == iface.deviceContext || wglGetCurrentContext() != iface.renderContext ||
        GL::Field<void*>(display, 0x54) != state) return false;
    glClearColor(1, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    display->SetRenderTarget(nullptr, 0);
    unsigned char rgba[4 * 4 * 4]{};
    if (!texture.Bind(0)) return false;
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return rgba[0] == 255 && !rgba[1] && rgba[2] == 255 && wglGetCurrentDC() == iface.deviceContext && !glGetError();
}

static bool CheckSharedDrawable(Display* display, DisplayInterfaceWGL& iface)
{
    if (!CheckMainDrawable(display, iface)) return false;
    const RenderTextureConstruct pooled(static_cast<TextureTarget>(3), false, true, true, nullptr);
    const DisplayFormat colour(DFORMAT_DEFAULT);
    DisplayTextureOpenGL initial(display), large(display);
    if (!initial.Create({4, 4}, colour, {}, 1, {}, 1, 1, {}, {}, {}, {}, {}, {}, pooled)) return false;
    auto* const pool = initial.GetRenderContext();
    if (!pool || pool != iface.pbuffer || initial.GetDataLost()) return false;
    display->SetRenderTarget(&initial, 0);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    VCall<void>(display, 0xb8);
    unsigned char red[4 * 4 * 4]{};
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, red);
    display->SetRenderTarget(nullptr, 0);
    if (red[0] != 255 || red[1] || red[2] || glGetError()) return false;

    if (!large.Create({8, 8}, colour, {}, 1, {}, 1, 1, {}, {}, {}, {}, {}, {}, pooled) ||
        large.GetRenderContext() != pool || initial.GetRenderContext() != pool) return false;
    std::unique_ptr<DisplayTexture> copy(initial.CreateInstance());
    if (!copy || static_cast<DisplayTextureOpenGL*>(copy.get())->GetRenderContext() != pool) return false;
    initial.Destroy();
    display->SetRenderTarget(&large, 0);
    const HDC dc = wglGetCurrentDC();
    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    display->SetRenderTarget(copy.get(), 0);
    if (dc == iface.DeviceContext() || dc != wglGetCurrentDC()) return false;
    glClearColor(0, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    display->SetRenderTarget(nullptr, 0);
    unsigned char green[8 * 8 * 4]{}, blue[4 * 4 * 4]{};
    if (!large.Bind(0)) return false;
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, green);
    large.Destroy();
    if (iface.pbuffer != pool || !copy->Bind(0)) return false;
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, blue);
    copy.reset();
    return !iface.pbuffer && green[63 * 4 + 1] == 255 && !green[63 * 4 + 2] && !blue[1] && blue[2] == 255 &&
           glGetError() == GL_NO_ERROR;
}

static bool CheckDepthContexts(Display* display, DisplayInterfaceWGL& iface)
{
    auto* owner = VCall<SharedContext*>(display, 0xb0);
    if (!owner) return false;
    const auto type = static_cast<TextureTarget>(2);
    const RenderTextureConstruct target(type, false, true, false, owner);
    auto* references = reinterpret_cast<ReferenceCount*>(owner);
    references->ReleaseReference();
    const DisplayFormat depth(static_cast<DFormatId>(18));
    const auto clear = [](double value) {
        glDepthMask(GL_TRUE);
        glClearDepth(value);
        glClear(GL_DEPTH_BUFFER_BIT);
    };
    const auto read = [](DisplayTexture& texture, float expected) {
        if (!texture.Bind(0)) return false;
        GLfloat pixels[8 * 8]{};
        glGetTexImage(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, GL_FLOAT, pixels);
        for (float value : pixels)
            if (!(value >= expected - 0.00001f && value <= expected + 0.00001f)) return false;
        return glGetError() == GL_NO_ERROR;
    };
    {
        DisplayTextureOpenGL first(display);
        if (!first.Create({8, 8}, depth, {}, 1, {}, 0, 1, {}, {}, {}, {}, {}, {}, target) ||
            first.GetMemorySize() != 8 * 8 * 3 || first.GetDataLost()) return false;
        std::unique_ptr<DisplayTexture> second(first.CreateInstance());
        if (!second || second->GetAPITexture() == first.GetAPITexture() || second->GetJetFormat() != depth.id ||
            references->GetReferenceCount() != 5) return false;
        first.SetDataLost(true);
        if (!first.GetDataLost()) return false;
        display->SetRenderTarget(&first, 0);
        const HDC dc = wglGetCurrentDC();
        const HGLRC rc = wglGetCurrentContext();
        void* const state = GL::Field<void*>(display, 0x54);
        if (!rc || rc == iface.RenderContext() || dc == iface.DeviceContext() || first.GetDataLost()) return false;
        clear(0.25);
        display->SetRenderTarget(second.get(), 0);
        if (wglGetCurrentDC() == dc || wglGetCurrentContext() != rc || GL::Field<void*>(display, 0x54) != state)
            return false;
        clear(0.75);
        display->SetRenderTarget(nullptr, 0);
        if (!read(first, 0.25f) || !read(*second, 0.75f)) return false;
        second.reset();
        if (references->GetReferenceCount() != 3 || !read(first, 0.25f)) return false;
        display->SetRenderTarget(&first, 0);
        if (first.bound61) return false;
        first.Destroy();
        if (wglGetCurrentContext() != iface.RenderContext() || wglGetCurrentDC() != iface.DeviceContext() ||
            first.GetRenderContext() || first.CreateRenderContext()) return false;
        const RenderTextureConstruct deferred(type, false, false, false, owner);
        if (!first.Create({8, 8}, depth, {}, 1, {}, 0, 1, {}, {}, {}, {}, {}, {}, deferred) ||
            first.GetRenderContext() || !first.CreateRenderContext()) return false;
        display->SetRenderTarget(&first, 0);
        if (wglGetCurrentContext() != rc || GL::Field<void*>(display, 0x54) != state) return false;
        clear(0.5);
        display->SetRenderTarget(nullptr, 0);
        if (!read(first, 0.5f)) return false;
    }
    return references->GetReferenceCount() == 1 && glGetError() == GL_NO_ERROR;
}

static bool CheckConvertedTexture(Display* display)
{
    DisplayTextureOpenGL texture(display);
    DisplayFormat format(static_cast<DFormatId>(21)); // RGBA8888 packed as a little-endian word
    Bitmap input({1, 1}, Bitmap::ARGB, nullptr);
    input.Pixel({0, 0}, PackedColor{0x11223344});
    if (!texture.Create({1, 1}, format, {}, 1, {}, 1, 1, {}, {}, {}, {}, {}, {}, {}) ||
        !texture.Load(0, format, input, 0)) return false;
    DisplayFormat output;
    std::unique_ptr<Bitmap> result(texture.GetBitmap(0, 0, output, static_cast<DFormatId>(2)));
    const unsigned char expected[]{0x11, 0x22, 0x33, 0x44};
    return result && output.id == 2 && !std::memcmp(result->GetPtr(), expected, sizeof expected) && !glGetError();
}

static bool CheckExtraTargets(Jet::Display* display)
{
    // The smoke harness owns the window and context; borrow them for the display's WGL slots.
    DisplayInterfaceWGL iface(display, nullptr, nullptr);
    iface.activeDC = iface.deviceContext = wglGetCurrentDC();
    iface.activeRC = iface.renderContext = wglGetCurrentContext();
    iface.pixelFormat = GetPixelFormat(iface.deviceContext);
    if (iface.IsExtensionSupported("WGL_ARB_render_texture")) iface.stateFlags |= 4;
    if (iface.IsExtensionSupported("WGL_NV_render_depth_texture")) iface.stateFlags |= 8;
    auto& current = GL::Field<DisplayInterfaceWGL*>(display, 0xf00);
    auto* const previous = current;
    current = &iface;
    const bool direct = CheckTargets(display);
    const bool pool = CheckSharedDrawable(display, iface);
    const bool depth = CheckDepthContexts(display, iface);
    const bool conversion = CheckConvertedTexture(display);
    const bool restored = wglGetCurrentDC() == iface.deviceContext && wglGetCurrentContext() == iface.renderContext &&
                          GL::Field<void*>(display, 0x54) == GL::Field<void*>(display, 0xf68) && !iface.pbuffer;
    current = previous;
    iface.activeDC = iface.deviceContext = nullptr;
    iface.activeRC = iface.renderContext = nullptr;
    std::printf("pbuffer direct=%d pool=%d depth=%d conversion=%d restored=%d\n", direct, pool, depth, conversion, restored);
    return direct && pool && depth && conversion && restored;
}
