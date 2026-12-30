#include "DisplayInterfaceWGL.h"
#include "OpenGLExtensions.h"

static bool CheckReadback(Jet::Display* display)
{
    auto& size = GL::Field<Size>(display, 0x28c);
    const Size oldSize = size;
    size = {3, 3};
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_SCISSOR_BIT | GL_PIXEL_MODE_BIT);
    glDrawBuffer(GL_BACK);
    glReadBuffer(GL_BACK);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 3, 3);
    glClearColor(0, 0, 0, 1);
    glClearDepth(1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glScissor(2, 1, 1, 1);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glScissor(2, 2, 1, 1);
    glClearColor(0, 0, 1, 1);
    glClearDepth(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);

    const Rect area{2, 1, 1, 2}, pastRight{3, 1, 1, 1}, pastTop{2, 3, 1, 1};
    unsigned color[2]{};
    float depth[2]{};
    const bool pixels = VCall<bool>(display, 0xd4, &area, color) && color[0] == 0xffff0000u &&
                        color[1] == 0xff0000ffu && VCall<bool>(display, 0xd8, &area, depth) &&
                        depth[0] == 1 && depth[1] == 0 && !VCall<bool>(display, 0xd4, &pastRight, color) &&
                        !VCall<bool>(display, 0xd8, &pastTop, depth) && color[0] == 0xffff0000u && depth[0] == 1;

    DisplayInterfaceWGL iface(display, nullptr, nullptr);
    iface.activeDC = wglGetCurrentDC();
    iface.activeRC = wglGetCurrentContext();
    auto& owner = GL::Field<DisplayInterfaceWGL*>(display, 0xf00);
    auto* previous = owner;
    owner = &iface;
    const bool supported = GL::ext.GetExtensionsStringARB &&
        GL::HasExtension(GL::ext.GetExtensionsStringARB(iface.activeDC), "WGL_ARB_buffer_region");
    bool regions = !VCall<ReferenceCount*>(display, 0xdc, 0u);
    auto* buffer = VCall<ReferenceCount*>(display, 0xdc, 3u);
    regions = regions && supported == (buffer != nullptr);
    if (buffer) {
        const Rect destination{0, 0, 1, 1};
        const Point source{0, 1};
        regions = regions && buffer->GetReferenceCount() == 1 && GL::Field<unsigned>(buffer, 8) == 3 &&
                  VCall<bool>(buffer, 0x08, &area) && VCall<bool>(buffer, 0x0c, &destination, &source) &&
                  VCall<bool>(display, 0xd4, &destination, color) && color[0] == 0xff0000ffu &&
                  VCall<bool>(display, 0xd8, &destination, depth) && depth[0] == 0;
        regions = buffer->ReleaseReference() && regions;
    }
    owner = previous;
    glPopAttrib();
    size = oldSize;
    std::printf("readback pixels=%d WGL_ARB_buffer_region=%d regions=%d\n", pixels, supported, regions);
    return pixels && regions && glGetError() == GL_NO_ERROR;
}
