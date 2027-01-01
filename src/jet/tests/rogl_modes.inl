#include "DisplayInterfaceWGL.h"
#include "OpenGLExtensions.h"

#include <jet/Window.h>

static bool CheckModes(Jet::Display* display, unsigned requestedSamples)
{
    const HDC dc = wglGetCurrentDC();
    const HGLRC rc = wglGetCurrentContext();
    Window window(nullptr);
    window.SetContextOnly(true);
    if (!VCall<bool>(display, 0x04, nullptr)) return false;
    std::unique_ptr<DisplayInterfaceWGL> iface(VCall<DisplayInterfaceWGL*>(display, 0x274, nullptr, &window));
    if (!iface || iface->owner != display || iface->window != &window) return false;

    // Borrow the display without taking ownership of its existing arrays or selector.
    auto* video = reinterpret_cast<unsigned char*>(display) + 0x22c;
    unsigned char saved[0x294 - 0x22c];
    std::memcpy(saved, video, sizeof saved);
    std::memset(video, 0, sizeof saved);
    auto* oldWindow = GL::Field<Window*>(display, 0x40);
    auto* oldInterface = GL::Field<DisplayInterfaceWGL*>(display, 0xf00);
    const auto oldHardware = GL::Field<bool>(display, 0xf04);
    const auto oldSoftware = GL::Field<bool>(display, 0xf05);
    const auto oldStencil = GL::Field<int>(display, 0x4c);
    const auto oldEnabled = GL::Field<bool>(display, 0xf1c);
    auto& flags = GL::Field<unsigned char>(GL::Field<void*>(display, 0x54), 0xa0);
    const auto oldFlags = flags;
    GL::Field<Window*>(display, 0x40) = &window;
    GL::Field<DisplayInterfaceWGL*>(display, 0xf00) = iface.get();
    auto& modes = GL::Field<GL::Modes>(display, 0x230);
    auto& formats = GL::Field<GL::Formats>(display, 0x25c);
    auto& selector = GL::Field<ReferenceCount*>(display, 0x288);
    const bool ok = [&] {
        Options options;
        char settingsLine[96];
        std::snprintf(settingsLine, sizeof settingsLine, "-HideWindow -multiSample=%u -AllowSoftwareRender=1",
                      requestedSamples);
        options.ProcessRaw(settingsLine);
        if (!VCall<bool>(iface.get(), 0x30, &options) || !VCall<bool>(display, 0x244, &options) ||
            !selector || window.GetVisible() || modes.IsEmpty()) return false;
        const auto desktop = GL::Field<GL::VideoMode>(display, 0x24c);
        if (!desktop.width || !desktop.height || desktop.frequency == 1) return false;
        const auto count = modes.Count();
        if (!VCall<bool>(display, 0x250) || modes.Count() != count) return false;
        DEVMODEA settings{};
        unsigned found = 0;
        for (DWORD i = 0;; ++i) {
            settings.dmSize = sizeof settings;
            settings.dmDriverExtra = 0;
            if (!EnumDisplaySettingsA(nullptr, i, &settings)) break;
            if (settings.dmBitsPerPel < 16) continue;
            if (found >= count) return false;
            const auto& mode = modes[found++];
            if (mode.width != settings.dmPelsWidth || mode.height != settings.dmPelsHeight ||
                mode.colorBits != settings.dmBitsPerPel || mode.frequency != settings.dmDisplayFrequency) return false;
        }
        if (found != count) return false;
        char request[96];
        std::snprintf(request, sizeof request, "-Width=%u -Height=%u -Frequency=%u", modes[0].width, modes[0].height,
                      modes[0].frequency);
        options.ProcessRaw(request);
        GL::VideoMode selected{};
        if (!VCall<bool>(selector, 0x14, &options, &modes, &selected) || selected.width != modes[0].width ||
            selected.height != modes[0].height || selected.frequency != modes[0].frequency) return false;

        if (!window.CreateWindowedHost(0, 0, 96, 80, nullptr) || IsWindowVisible(window.Handle())) return false;
        if (VCall<bool>(iface.get(), 0x40, &formats, false, false) || !formats.IsEmpty()) return false;
        GL::Field<bool>(display, 0xf04) = GL::Field<bool>(display, 0xf05) = true;
        GL::VideoFormat format{};
        if (!VCall<bool>(display, 0x248, &options, &format) || formats.IsEmpty() || !format.id ||
            format.samples > requestedSamples ||
            format.colorBits < 16 || wglGetCurrentContext() != rc || wglGetCurrentDC() != dc) return false;
        bool listed = false;
        for (unsigned i = 0; i < formats.Count(); ++i)
            if (!std::memcmp(&format, &formats[i], sizeof format)) listed = true;
        if (!listed) return false;
        const auto formatCount = formats.Count();
        if (!VCall<bool>(display, 0x254) || formats.Count() != formatCount) return false;

        for (int pass = 0; pass < 2; ++pass) {
            if (!VCall<bool>(display, 0x25c, &format) || !VCall<bool>(iface.get(), 0x4c) ||
                !VCall<bool>(iface.get(), 0x34, &options)) return false;
            const auto* descriptor = VCall<ContextDescriptorOpenGLWGL*>(iface.get(), 0x58);
            if (!descriptor || descriptor->GetDeviceContext() != wglGetCurrentDC() ||
                descriptor->GetRenderContext() != wglGetCurrentContext() || !iface->sharedContext ||
                iface->sharedContext == iface->RenderContext() || iface->PixelFormat() != GetPixelFormat(iface->DeviceContext()) ||
                GL::Field<GL::VideoFormat>(display, 0x268).id != format.id) return false;
            GLint stencil, samples;
            glGetIntegerv(GL_STENCIL_BITS, &stencil);
            glGetIntegerv(0x80a9, &samples);
            std::printf("WGL request=%u format=%u samples=%u/%d stencil=%u/%d pass=%d\n",
                        requestedSamples, format.id, format.samples, samples, format.stencilBits, stencil, pass);
            if (static_cast<unsigned>(samples) != format.samples || static_cast<unsigned>(stencil) != format.stencilBits)
                return false;
            if (GL::Field<int>(display, 0x4c) != stencil || VCall<int>(display, 0x8c) != samples ||
                VCall<bool>(display, 0x10, 5u)) return false;
            const auto current = wglGetCurrentContext();
            GL::VideoFormat incompatible = format;
            ++incompatible.id;
            if (VCall<bool>(display, 0x25c, &incompatible) || wglGetCurrentContext() != current) return false;
            if (VCall<bool>(display, 0x08, Rect{static_cast<int>(desktop.width), 0, 32, 32}) ||
                !VCall<bool>(display, 0x08, Rect{0, 0, 96, 80}) || IsWindowVisible(window.Handle())) return false;
            SendMessageA(window.Handle(), WM_SIZE, SIZE_RESTORED, MAKELPARAM(87, 67));
            SendMessageA(window.Handle(), WM_SIZE, SIZE_MINIMIZED, 0);
            const auto size = GL::Field<Size>(display, 0x28c);
            if (size.w != 87 || size.h != 67 || glGetError() != GL_NO_ERROR) return false;
            VCall<void>(iface.get(), 0x04);
            if (wglGetCurrentContext() || descriptor->GetRenderContext() || descriptor->GetDeviceContext() ||
                iface->sharedContext || iface->activeRC || iface->activeDC) return false;
        }
        return true;
    }();
    std::printf("WGL modes=%u formats=%u recreation=%d\n", modes.Count(), formats.Count(), ok);
    iface.reset();
    if (selector) selector->ReleaseReference();
    std::destroy_at(&modes);
    std::destroy_at(&formats);
    std::memcpy(video, saved, sizeof saved);
    GL::Field<Window*>(display, 0x40) = oldWindow;
    GL::Field<DisplayInterfaceWGL*>(display, 0xf00) = oldInterface;
    GL::Field<bool>(display, 0xf04) = oldHardware;
    GL::Field<bool>(display, 0xf05) = oldSoftware;
    GL::Field<int>(display, 0x4c) = oldStencil;
    GL::Field<bool>(display, 0xf1c) = oldEnabled;
    flags = oldFlags;
    if (!wglMakeCurrent(dc, rc)) return false;
    GL::LoadExtensions();
    return ok;
}
