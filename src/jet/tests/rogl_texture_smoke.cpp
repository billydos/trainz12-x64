// RenderOpenGL_7c: standalone smoke test of the local display texture over a real GL context.
#include "DisplayTextureOpenGL.h"

#include <jet/Bitmap.h>
#include <jet/RenderSystem.h>

#include <windows.h>

#include <cstdio>

using namespace Jet;

namespace {
LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcA(h, m, w, l); }

struct TestContext {
    HWND window = nullptr;
    HDC dc = nullptr;
    HGLRC rc = nullptr;

    bool Create()
    {
        WNDCLASSA wc{};
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandleA(nullptr);
        wc.lpszClassName = "RoglTextureSmoke";
        RegisterClassA(&wc);
        window = CreateWindowA(wc.lpszClassName, "", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr,
                               wc.hInstance, nullptr);
        if (!window) return false;
        dc = GetDC(window);
        PIXELFORMATDESCRIPTOR pfd{};
        pfd.nSize = sizeof pfd;
        pfd.nVersion = 1;
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.iPixelType = PFD_TYPE_RGBA;
        pfd.cColorBits = 32;
        pfd.cDepthBits = 24;
        int const format = ChoosePixelFormat(dc, &pfd);
        if (!format || !SetPixelFormat(dc, format, &pfd)) return false;
        rc = wglCreateContext(dc);
        return rc && wglMakeCurrent(dc, rc);
    }

    void Destroy()
    {
        if (rc) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(rc);
        }
        if (dc && window) ReleaseDC(window, dc);
        if (window) DestroyWindow(window);
    }
};
}  // namespace

static bool CheckTexture(bool cube)
{
    DisplayTextureOpenGL texture(nullptr);
    DisplayFormat format(DFORMAT_DEFAULT);
    RenderTextureConstruct construct;
    Size const size{16, 16};
    const unsigned faces = cube ? 6 : 1;
    if (!texture.Create(size, format, static_cast<TextureDimension>(cube ? 1 : 0), 2,
                        static_cast<TextureAutoMip>(0), faces, 1.0f,
                        static_cast<TextureHint>(0), static_cast<TextureFilter>(GL_NEAREST),
                        static_cast<TextureFilter>(GL_NEAREST), static_cast<TextureFilter>(GL_NEAREST),
                        static_cast<TextureWrap>(GL_REPEAT), static_cast<TextureWrap>(GL_REPEAT), construct)) {
        std::printf("create failed\n");
        return false;
    }

    auto colour = [](unsigned level, unsigned face, int column, int row) {
        return PackedColor{0xff000000u | (level << 23) | (face << 16) | (column << 8) | row};
    };
    auto rejected = [&](unsigned level, unsigned face) {
        DisplayFormat output;
        Bitmap* result = texture.GetBitmap(level, face, output, DFORMAT_DEFAULT);
        const bool valid = !result;
        delete result;
        return valid;
    };
    const bool unloaded = rejected(0, 0);
    for (unsigned level = 0; level < 2; ++level) {
        const Size region{size.w >> level, size.h >> level};
        Bitmap bitmap(region, Bitmap::ARGB, nullptr);
        for (unsigned face = 0; face < faces; ++face) {
            for (int row = 0; row < region.h; ++row)
                for (int column = 0; column < region.w; ++column)
                    bitmap.Pixel({column, row}, colour(level, face, column, row));
            if (!texture.Load(level, format, bitmap, face)) return false;
        }
    }
    const bool bound = texture.Bind(0);
    const bool bounds = rejected(2, 0) && rejected(0, faces);
    unsigned pixels = 0;
    unsigned errors = 0;
    for (unsigned level = 0; level < 2; ++level) {
        for (unsigned face = 0; face < faces; ++face) {
            DisplayFormat output;
            Bitmap* read = texture.GetBitmap(level, face, output, DFORMAT_DEFAULT);
            if (!read) return false;
            const Rect extent = static_cast<Rect>(*read);
            if (extent.w != size.w >> level || extent.h != size.h >> level || output.id != DFORMAT_DEFAULT)
                ++errors;
            for (int row = 0; row < extent.h; ++row) {
                for (int column = 0; column < extent.w; ++column) {
                    if (read->Pixel({column, row}).argb != colour(level, face, column, row).argb) ++errors;
                    ++pixels;
                }
            }
            delete read;
        }
    }
    const GLenum error = glGetError();
    std::printf("faces=%u unloaded=%d bounds=%d bound=%d pixels=%u errors=%u glerr=%u\n",
                faces, unloaded, bounds, bound, pixels, errors, error);
    texture.Destroy();
    return unloaded && bounds && bound && !errors && error == GL_NO_ERROR && rejected(0, 0);
}

int main()
{
    TestContext context;
    if (!context.Create()) {
        std::printf("context failed\n");
        return 1;
    }
    const bool flat = CheckTexture(false);
    const bool cube = CheckTexture(true);
    context.Destroy();
    return flat && cube ? 0 : 3;
}
