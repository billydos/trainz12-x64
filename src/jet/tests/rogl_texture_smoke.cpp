// RenderOpenGL_7c: texture, indexed draw and CgFX checks over a real WGL context.
#include "DisplayObject.h"
#include "DisplayTextureOpenGL.h"
#include "BufferManagerOpenGL.h"

#include <jet/Bitmap.h>
#include <jet/GfxLanguage.h>
#include <jet/Geometry.h>
#include <jet/Math.h>
#include <jet/Plugin.h>
#include <jet/Render3DCoreLights.h>
#include <jet/RenderSystem.h>
#include <jet/VCall.h>

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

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

static bool CheckBinding(DisplayTexture& texture, GLenum target, GLenum binding)
{
    glBindTexture(target, 0);
    const auto linear = static_cast<TextureFilter>(1);
    const auto clamp = static_cast<TextureWrap>(1);
    if (!VCall<bool>(&texture, 0x1c, 0u, false, 1.0f, clamp, clamp, linear, linear, linear)) return false;
    GLint name = 0, filter = 0, wrap = 0;
    glGetIntegerv(binding, &name);
    glGetTexParameteriv(target, GL_TEXTURE_MIN_FILTER, &filter);
    glGetTexParameteriv(target, GL_TEXTURE_WRAP_S, &wrap);
    if (name != static_cast<GLint>(static_cast<DisplayTextureOpenGL&>(texture).apiTexture) ||
        filter != GL_LINEAR_MIPMAP_LINEAR || wrap != 0x812F) return false;
    glBindTexture(target, 0);
    if (!VCall<bool>(&texture, 0x20, 0u)) return false;
    GLint restored = 0;
    glGetIntegerv(binding, &restored);
    glGetTexParameteriv(target, GL_TEXTURE_MIN_FILTER, &filter);
    glGetTexParameteriv(target, GL_TEXTURE_WRAP_S, &wrap);
    return restored == name && filter == GL_NEAREST && wrap == GL_REPEAT;
}

static bool CheckSingleLevel(DisplayTexture& texture, unsigned dimension)
{
    const bool cube = dimension == 1;
    const unsigned face = cube ? 5 : 6;
    const Size size{4, dimension == 3 ? 1 : 4};
    DisplayFormat format(DFORMAT_DEFAULT);
    RenderTextureConstruct construct;
    const auto nearest = static_cast<TextureFilter>(0);
    const auto repeat = static_cast<TextureWrap>(2);
    if (!texture.Create(size, format, static_cast<TextureDimension>(dimension), cube ? 0 : 2,
                        static_cast<TextureAutoMip>(0), 0, 1.0f, static_cast<TextureHint>(cube ? 0 : 1),
                        nearest, nearest, nearest, repeat, repeat, construct)) return false;
    Bitmap bitmap(size, Bitmap::ARGB, nullptr);
    bitmap.Pixel({0, 0}, PackedColor{0x5a122335u});
    if (texture.GetNumMipLevels() != 1 || texture.GetCanMip() || !texture.Load(1, format, bitmap, face) ||
        static_cast<DisplayTextureOpenGL&>(texture).firstLevel != ~0u || !texture.Load(0, format, bitmap, face))
        return false;
    DisplayFormat output;
    Bitmap* read = texture.GetBitmap(0, face, output, DFORMAT_DEFAULT);
    const bool valid = read && read->Pixel({0, 0}).argb == 0x5a122335u;
    delete read;
    Bitmap* rejected = texture.GetBitmap(cube ? 0 : 1, 6, output, DFORMAT_DEFAULT);
    const bool bounds = !rejected;
    delete rejected;
    return valid && bounds && glGetError() == GL_NO_ERROR;
}

static __declspec(noinline) bool CheckTexture(DisplayTexture& texture, unsigned dimension)
{
    DisplayFormat format(DFORMAT_DEFAULT);
    RenderTextureConstruct construct;
    const bool cube = dimension == 1;
    const bool line = dimension == 3;
    const GLenum target = cube ? 0x8513 : line ? GL_TEXTURE_1D : GL_TEXTURE_2D;
    const GLenum binding = cube ? 0x8514 : line ? GL_TEXTURE_BINDING_1D : GL_TEXTURE_BINDING_2D;
    Size const size{16, line ? 1 : 16};
    const unsigned faces = cube ? 6 : 1;
    if (!texture.Create(size, format, static_cast<TextureDimension>(dimension), 2,
                        static_cast<TextureAutoMip>(0), faces, 1.0f,
                        static_cast<TextureHint>(0), static_cast<TextureFilter>(GL_NEAREST),
                        static_cast<TextureFilter>(GL_NEAREST), static_cast<TextureFilter>(GL_NEAREST),
                        static_cast<TextureWrap>(GL_REPEAT), static_cast<TextureWrap>(GL_REPEAT), construct)) {
        std::printf("create failed\n");
        return false;
    }

    const auto& backend = static_cast<const DisplayTextureOpenGL&>(texture);
    if (backend.textureTarget != target || texture.GetNumMipLevels() != 2 || !texture.GetCanMip()) return false;
    if (glIsTexture(backend.apiTexture) != (target == GL_TEXTURE_2D)) return false;
    auto colour = [line](unsigned level, unsigned face, int column, int row) {
        const unsigned alpha = line ? 0x80u + column : 0xffu;
        return PackedColor{(alpha << 24) | (level << 23) | (face << 16) | (column << 8) | row};
    };
    auto rejected = [&](unsigned level, unsigned face) {
        DisplayFormat output;
        Bitmap* result = texture.GetBitmap(level, face, output, DFORMAT_DEFAULT);
        const bool valid = !result;
        delete result;
        return valid;
    };
    const bool unloaded = rejected(0, 0);
    const Rect last{7, line ? 0 : 7, 1, 1};
    const Rect pastWidth{8, 0, 1, 1};
    const Rect pastHeight{0, last.y + 1, 1, 1};
    Bitmap patch({1, 1}, Bitmap::ARGB, nullptr);
    patch.Pixel({0, 0}, PackedColor{0x473814dau});
    const bool skipped = texture.Load(2, format, patch, faces) &&
                         texture.SubLoad(2, pastWidth, format, patch, faces) && rejected(0, 0);
    const bool invalidFace = !cube || (!texture.Load(0, format, patch, 6) &&
                                      !texture.SubLoad(1, last, format, patch, 6) &&
                                      !texture.SubloadFromFrame(1, {0, 0}, last, 6) && rejected(0, 0));
    if (!skipped || !invalidFace || glGetError() != GL_NO_ERROR) return false;
    for (unsigned level = 0; level < 2; ++level) {
        const Size region{size.w >> level, line ? 1 : size.h >> level};
        Bitmap bitmap(region, Bitmap::ARGB, nullptr);
        for (unsigned face = 0; face < faces; ++face) {
            for (int row = 0; row < region.h; ++row)
                for (int column = 0; column < region.w; ++column)
                    bitmap.Pixel({column, row}, colour(level, face, column, row));
            if (!texture.Load(level, format, bitmap, face)) return false;
        }
    }
    const bool bound = texture.Bind(0) && CheckBinding(texture, target, binding);
    const bool bounds = rejected(2, 0) && rejected(0, faces) &&
                        !texture.SubLoad(1, pastWidth, format, patch, 0) &&
                        !texture.SubLoad(1, pastHeight, format, patch, 0) &&
                        !texture.SubloadFromFrame(1, {0, 0}, pastWidth, 0);
    unsigned pixels = 0;
    unsigned errors = 0;
    std::unique_ptr<DisplayTexture> copy(texture.CreateInstance());
    if (!copy) return false;
    for (unsigned level = 0; level < 2; ++level) {
        for (unsigned face = 0; face < faces; ++face) {
            DisplayFormat output;
            Bitmap* read = texture.GetBitmap(level, face, output, DFORMAT_DEFAULT);
            if (!read) return false;
            std::unique_ptr<Bitmap> cloned(copy->GetBitmap(level, face, output, DFORMAT_DEFAULT));
            if (!cloned || cloned->width != read->width || cloned->height != read->height) {
                delete read;
                return false;
            }
            const Rect extent = static_cast<Rect>(*read);
            if (extent.w != size.w >> level || extent.h != (line ? 1 : size.h >> level) || output.id != DFORMAT_DEFAULT)
                ++errors;
            for (int row = 0; row < extent.h; ++row) {
                for (int column = 0; column < extent.w; ++column) {
                    const auto expected = colour(level, face, column, row).argb;
                    if (read->Pixel({column, row}).argb != expected || cloned->Pixel({column, row}).argb != expected)
                        ++errors;
                    ++pixels;
                }
            }
            delete read;
        }
    }
    if (!texture.SubLoad(1, last, format, patch, faces - 1)) return false;
    for (unsigned face = 0; face < faces; ++face) {
        DisplayFormat output;
        Bitmap* read = texture.GetBitmap(1, face, output, DFORMAT_DEFAULT);
        if (!read) return false;
        const auto expected = face == faces - 1 ? patch.Pixel({0, 0}) : colour(1, face, last.x, last.y);
        if (read->Pixel({last.x, last.y}).argb != expected.argb ||
            read->Pixel({last.x - 1, last.y}).argb != colour(1, face, last.x - 1, last.y).argb) ++errors;
        delete read;
    }
    DisplayFormat copiedFormat;
    Bitmap* unchanged = copy->GetBitmap(1, faces - 1, copiedFormat, DFORMAT_DEFAULT);
    if (!unchanged || unchanged->Pixel({last.x, last.y}).argb != colour(1, faces - 1, last.x, last.y).argb)
        ++errors;
    delete unchanged;
    const GLenum error = glGetError();
    std::printf("dimension=%u faces=%u unloaded=%d bounds=%d bound=%d pixels=%u errors=%u glerr=%u\n",
                dimension, faces, unloaded, bounds, bound, pixels, errors, error);
    texture.Destroy();
    return unloaded && bounds && bound && !errors && error == GL_NO_ERROR && rejected(0, 0) &&
           CheckSingleLevel(texture, dimension);
}

static bool CheckTexture(Display* display, unsigned dimension)
{
    DisplayTextureOpenGL texture(display);
    return CheckTexture(texture, dimension);
}

static bool CheckDxtAlpha(Display* display)
{
    DisplayTextureOpenGL texture(display);
    DisplayFormat format(static_cast<DFormatId>(10));
    RenderTextureConstruct construct;
    // DXT1: selector 3 is transparent, selector 1 is opaque white.
    unsigned char block[]{0, 0, 255, 255, 0x57, 0x55, 0x55, 0x55};
    Bitmap image;
    image.Init({4, 4}, 0, Bitmap::UNSPECIFIED, block, sizeof block);
    if (!image.IsValid() || !texture.Create({4, 4}, format, {}, 1, {}, 1, 1, {}, {}, {}, {}, {}, {}, construct) ||
        !texture.Load(0, format, image, 0)) return false;
    auto* copy = texture.CreateInstance();
    if (!copy) return false;
    texture.Destroy();
    glBindTexture(GL_TEXTURE_2D, static_cast<DisplayTextureOpenGL*>(copy)->apiTexture);
    unsigned char rgba[4 * 4 * 4]{};
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    delete copy;
    return rgba[3] == 0 && rgba[4] == 255 && rgba[7] == 255 && glGetError() == GL_NO_ERROR;
}

static bool CheckTargets(Display* display)
{
    const HGLRC main = wglGetCurrentContext();
    void* const state = GL::Field<void*>(display, 0x54);
    DisplayTextureOpenGL direct(display), copy(display);
    const auto create = [](DisplayTextureOpenGL& texture, bool shared) {
        RenderTextureConstruct target(static_cast<TextureTarget>(shared ? 3 : 1), false, true, shared, nullptr);
        const DisplayFormat format(DFORMAT_DEFAULT);
        return texture.Create({8, 8}, format, {}, 1, {}, 1, 1, {}, {}, {}, {}, {}, {}, target);
    };
    {
        DisplayTextureOpenGL unused(display);
        if (!create(unused, false) || !unused.GetRenderContext()) return false;
        const auto id = unused.apiTexture;
        unused.Destroy();
        if (unused.GetRenderContext() || glIsTexture(id) || wglGetCurrentContext() != main) return false;
    }
    if (!create(direct, false) || !create(copy, true)) {
        std::printf("pbuffer creation failed: direct=%p copy=%p win32=%lu\n",
                    direct.GetRenderContext(), copy.GetRenderContext(), GetLastError());
        return false;
    }
    glClearColor(0, 0, 1, 1);
    VCall<void>(display, 0x1ac, 1, 0xf);
    glClear(GL_COLOR_BUFFER_BIT);
    VCall<void>(display, 0x1ac, 1, 5);
    GLboolean channels[4];
    glGetBooleanv(GL_COLOR_WRITEMASK, channels);
    VCall<void>(display, 0x1ac, 1, 0xf);
    if (!channels[0] || channels[1] || !channels[2] || channels[3]) return false;
    glEnable(GL_DEPTH_TEST);
    VCall<void>(display, 0x1ac, 2, 0);
    if (!glIsEnabled(GL_DEPTH_TEST)) return false;
    VCall<void>(display, 0x1ac, 2, 1);
    glDisable(GL_DEPTH_TEST);
    display->SetRenderTarget(&direct, 0);
    const auto first = wglGetCurrentContext();
    const auto firstState = GL::Field<void*>(display, 0x54);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    display->SetRenderTarget(&copy, 0);
    const auto second = wglGetCurrentContext();
    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    display->SetRenderTarget(nullptr, 0);
    if (!first || !second || first == main || second == main || first == second || firstState == state ||
        main != wglGetCurrentContext() || GL::Field<void*>(display, 0x54) != state) {
        std::printf("pbuffer switch: main=%p first=%p second=%p returned=%p\n", main, first, second, wglGetCurrentContext());
        return false;
    }
    unsigned char rgba[4]{};
    glReadPixels(2, 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    if (rgba[0] || rgba[1] || rgba[2] != 255) {
        std::printf("main pixel: %u %u %u\n", rgba[0], rgba[1], rgba[2]);
        return false;
    }
    auto solid = [](DisplayTextureOpenGL& texture, unsigned channel) {
        if (!texture.Bind(0)) return false;
        unsigned char pixels[8 * 8 * 4];
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        for (int i = 0; i < 8 * 8 * 4; i += 4)
            for (unsigned c = 0; c < 3; ++c)
                if (pixels[i + c] != (c == channel ? 255 : 0)) {
                    std::printf("target %u pixel %d: %u %u %u, bound=%d glerr=%x\n", channel, i / 4,
                                pixels[i], pixels[i + 1], pixels[i + 2], texture.bound61, glGetError());
                    return false;
                }
        return true;
    };
    if (!solid(copy, 1) || !solid(direct, 0)) return false;
    display->SetRenderTarget(&direct, 0);
    const bool reused = GL::Field<void*>(display, 0x54) == firstState && wglGetCurrentContext() == first;
    glClearColor(0, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    display->SetRenderTarget(nullptr, 0);
    const bool blue = solid(direct, 2);
    const GLenum error = glGetError();
    if (!reused || !blue || error) std::printf("pbuffer reuse=%d blue=%d glerr=%x\n", reused, blue, error);
    return reused && blue && !error;
}

static bool CheckLights(Display* display)
{
    const Matrix4 model{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 3, 5, 7, 1}};
    const Matrix4 view{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0, 1, 2, 3, 1}};
    VCall<void>(display, 0x54, &model);
    VCall<void>(display, 0x228, &view);
    ParallelLight sun(DLIGHT_DEFAULT);
    VCall<void>(display, 0x22c, 0, &sun);
    GLfloat position[4];
    glGetLightfv(GL_LIGHT0, GL_POSITION, position);
    const auto* direction = VCall<const float*>(&sun, 0x14);
    const bool parallel = position[0] == -direction[0] && position[1] == -direction[1] &&
                          position[2] == direction[2] && position[3] == 0;
    SpotLight spot;
    VCall<void>(display, 0x22c, 1, &spot);
    glGetLightfv(GL_LIGHT1, GL_POSITION, position);
    const auto* point = VCall<const float*>(&spot, 0x0c);
    const bool positional = position[0] == point[0] + 1 && position[1] == point[1] + 2 &&
                            position[2] == 3 - point[2] && position[3] == 1;
    VCall<void>(display, 0x94);
    Matrix4 restored;
    glGetFloatv(GL_MODELVIEW_MATRIX, restored.m);
    VCall<void>(display, 0x50);
    DisplayMaterial material;
    material.power = 256;
    VCall<void>(display, 0x21c, &material);
    float power = 0;
    glGetMaterialfv(GL_FRONT, GL_SHININESS, &power);
    return parallel && positional && power == 128 && !std::memcmp(&model, &restored, sizeof model) &&
           glGetError() == GL_NO_ERROR;
}

static bool CheckStages(Display* display)
{
    if (!VCall<bool>(display, 0x1c, 1) || display->GetMaxTextureCoordUnits() < 2) return false;
    DisplayTextureOpenGL texture(display);
    DisplayFormat format(DFORMAT_DEFAULT);
    RenderTextureConstruct construct;
    if (!texture.Create({2, 2}, format, {}, 1, {}, 1, 1, {}, {}, {}, {}, {}, {}, construct)) return false;
    Bitmap bitmap({2, 2}, Bitmap::ARGB, nullptr);
    for (int y = 0; y < 2; ++y) {
        bitmap.Pixel({0, y}, PackedColor{0xffff0000u});
        bitmap.Pixel({1, y}, PackedColor{0xff00ff00u});
    }
    if (!texture.Load(0, format, bitmap, 0)) return false;
    VCall<void>(display, 0xac, true);
    if (!texture.Bind(1) || !texture.Bind(0)) return false;
    TextureArgs color, alpha;
    char add[] = "COLOR ADD TEX COLOR PREV COLOR #";
    char replace[] = "ALPHA REPLACE TEX ALPHA #";
    if (!color.Decode(add) || !alpha.Decode(replace)) return false;
    auto* stage = VCall<void*>(display, 0x11c, 1, &color, &alpha);
    if (!stage) return false;
    const auto builtin = [display](unsigned id) {
        VCall<void>(display, 0x220, id);
        return VCall<VertexType*>(display, 0x10c, id);
    };
    auto* pctt = builtin(35);
    auto* terrain = builtin(64);
    auto* split = builtin(98);
    struct Pctt { float x, y, z; unsigned rgba; float u, v, s, t; };
    constexpr Pctt vertices[]{{-1, -1, 0, ~0u, .25f, .5f, .75f, .5f}, {1, -1, 0, ~0u, .25f, .5f, .75f, .5f},
                              {1, 1, 0, ~0u, .25f, .5f, .75f, .5f}, {-1, 1, 0, ~0u, .25f, .5f, .75f, .5f}};
    const unsigned short elements[]{0, 1, 2};
    auto pixel = [](int r, int g, int b) {
        unsigned char rgba[4];
        glReadPixels(4, 3, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        return rgba[0] == r && rgba[1] == g && rgba[2] == b;
    };
    bool combined = true;
    for (int pass = 0; pass < 2; ++pass) {
        glClear(GL_COLOR_BUFFER_BIT);
        VCall<void>(display, 0x128, stage);
        VCall<void>(display, 0xe4, pctt, 5, 2, vertices, 4);
        GLint unit = 0;
        glGetIntegerv(0x84e0, &unit);
        combined &= pixel(255, 255, 0) && unit == 0x84c0;
        VCall<void>(display, 0x12c, 1);
        VCall<void>(display, 0x12c, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        VCall<void>(display, 0xf0, pctt, 3, 1, vertices, 4u, elements, 3u);
        combined &= pixel(255, 0, 0);
        if (!pass) combined &= texture.Bind(1) && texture.Bind(0);
    }
    VCall<void>(display, 0x124, stage);
    const Matrix4 uv{{1, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1, 0, .5f, 0, 0, 1}};
    VCall<void>(display, 0x74, 1, &uv);
    VCall<void>(display, 0x78, 0);
    Matrix4 saved;
    VCall<void>(display, 0x7c, 1, &saved);
    GLint server = 0;
    glGetIntegerv(0x84e0, &server);
    const bool matrices = !std::memcmp(&uv, &saved, sizeof uv) && server == 0x84c0;
    VCall<void>(display, 0x78, 1);
    VCall<void>(display, 0xac, false);
    // GeoStT1: normalized color at A4, position at +4, UV at A8. Both arrays must go away on SPCT.
    struct Ground { unsigned rgba; float x, y, z, u, v; };
    const Ground ground[]{{~0u, -1, -1, 0, 0, 0}, {~0u, 1, -1, 0, 1, 0}, {~0u, 0, 1, 0, 0, 1}};
    VCall<void>(display, 0xf0, terrain, 3, 1, ground, 3u, elements, 3u);
    const auto get = reinterpret_cast<void(APIENTRY*)(GLuint, GLenum, GLint*)>(wglGetProcAddress("glGetVertexAttribivARB"));
    const auto attrib = [get](GLuint slot, GLenum key) {
        GLint value = -1;
        if (get) get(slot, key, &value);
        return value;
    };
    bool attributes = attrib(4, 0x8622) == 1 && attrib(4, 0x886a) == 1 && attrib(4, 0x8625) == GL_UNSIGNED_BYTE &&
                      attrib(8, 0x8622) == 1 && attrib(8, 0x8623) == 2 && attrib(8, 0x8624) == sizeof(Ground);
    const float xyz[][3]{{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}};
    const unsigned blue[]{0xffff0000, 0xffff0000, 0xffff0000};
    const float coords[3][2]{};
    struct Stream { const void* data; StaticBuffer* buffer; int dirty; };
    const Stream streams[]{{xyz}, {blue}, {coords}};
    glClear(GL_COLOR_BUFFER_BIT);
    VCall<void>(display, 0xf4, split, 3, 1, streams, 3u, elements, nullptr, 3u, 0u);
    const bool multi = pixel(0, 0, 255);
    attributes &= !attrib(4, 0x8622) && !attrib(8, 0x8622);
    glClear(GL_COLOR_BUFFER_BIT);
    const bool passes = VCall<bool>(display, 0xfc, split, streams, 3u, nullptr, elements, 3u, 0u);
    if (passes) VCall<void>(display, 0xf8, 3, 1);
    const bool replay = passes && pixel(0, 0, 255) && VCall<bool>(display, 0x100);
    std::printf("combine=%d matrices=%d terrain=%d multi=%d multipass=%d\n", combined, matrices, attributes, multi, replay);
    return combined && matrices && attributes && multi && replay && glGetError() == GL_NO_ERROR;
}

static bool CheckMaterialPasses(Display* display)
{
    glViewport(0, 0, 8, 8);
    glClearColor(0, 0, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    VCall<void>(display, 0x1dc, 1, 1);
    VCall<void>(display, 0x1ec, true);
    VCall<void>(display, 0x1d8, 1);
    glColor4f(1, 0, 0, 0);
    glRectf(-1, -1, 1, 1);
    unsigned char mixed[4]{}, culled[4]{};
    glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, mixed);
    VCall<void>(display, 0x1ec, false);
    VCall<void>(display, 0x1d8, 2);
    glColor4f(0, 1, 0, 1);
    glRectf(-1, -1, 1, 1);
    glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, culled);
    VCall<void>(display, 0x1d8, 0);
    VCall<void>(display, 0x18c, true);
    GLint modes[2]{};
    glGetIntegerv(GL_POLYGON_MODE, modes);
    VCall<void>(display, 0x18c, false);
    VCall<void>(display, 0x238, 2, true);
    const bool fill = glIsEnabled(GL_POLYGON_OFFSET_FILL) && !glIsEnabled(GL_POLYGON_OFFSET_POINT);
    VCall<void>(display, 0x238, 5, false);
    return mixed[0] == 255 && !mixed[1] && mixed[2] == 255 && !std::memcmp(mixed, culled, 3) &&
           modes[0] == GL_LINE && modes[1] == GL_LINE && fill && !glIsEnabled(GL_POLYGON_OFFSET_FILL) &&
           glGetError() == GL_NO_ERROR;
}

#include "rogl_modes.inl"
#include "rogl_worker.inl"
#include "rogl_transforms.inl"
#include "rogl_programs.inl"
#include "rogl_combiners.inl"
#include "rogl_buffers.inl"
#include "rogl_targets.inl"
#include "rogl_readback.inl"
#include "rogl_compression.inl"

static bool CheckDevice(Display* display)
{
    const float limit = GL::Field<float>(display, 0xf24);
    auto* terrain = new VertexType(static_cast<VertexTypeID>(72));
    VCall<void>(display, 0x38, terrain, display, nullptr);
    const bool terrainMask = terrain->GetApiData() == 0xff720001u && (terrain->GetApiFlags() & 0x80000000u);
    terrain->ReleaseReference();
    if (!terrainMask) return false;
    GLdouble depth;
    VCall<void>(display, 0x1a4, std::nanf(""));
    glGetDoublev(GL_DEPTH_CLEAR_VALUE, &depth);
    VCall<void>(display, 0x1a4, 1.0f);
    if (depth != 0) return false;
    VCall<void>(display, 0x2c, 0.5f);
    if (VCall<float>(display, 0x28) != 1) return false;
    VCall<void>(display, 0x2c, limit + 1);
    if (VCall<float>(display, 0x28) != limit || !VCall<bool>(display, 0x1c, 31)) return false;
    VCall<void>(display, 0x26c, 31, false);
    const bool disabled = !VCall<bool>(display, 0x1c, 31);
    VCall<void>(display, 0x26c, 31, true);
    return disabled && VCall<bool>(display, 0x1c, 0) && VCall<bool>(display, 0x1c, 27) &&
           VCall<bool>(display, 0x1c, 24) == GL::IsSupported("GL_ARB_fragment_program") &&
           GL::Field<int>(display, 0x214) >= 1 && GL::Field<int>(display, 0x218) >= 1 &&
           GL::Field<int>(display, 0x21c) >= 1 && glGetError() == GL_NO_ERROR;
}

static bool CheckStaticDraw()
{
    auto* display = static_cast<Display*>(CreateDisplayObject(false));
    if (!display) return false;
    Options options;
    const bool initialized = GL::InitializeContext(display, &options);
    auto* manager = display->GetVertexBufferManager();
    if (!initialized || !manager) {
        std::puts("GL device initialization failed");
        DestroyDisplayObject(display);
        return false;
    }
    auto* type = new VertexType(VertexTypeID{});
    type->CreateStreams(1);
    type->CreateItems(0, 1);
    type->AddItem(0, VIT_POSITION, 3, DVertexItemDataType{}, VertexItemSemanticType{}, PString{}, 0,
                  VertexType::BoolEnum{});
    const float positions[][3] = {{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}};
    const unsigned short elements[] = {0, 0, 0, 0, 1, 2};
    auto* vertices = VCall<StaticBuffer*>(manager, 0x14, 3u, sizeof(positions[0]));
    auto* indices = VCall<StaticBuffer*>(manager, 0x18, 0xffffu, false);
    unsigned start = ~0u;
    const bool uploaded = vertices && indices &&
        VCall<bool>(manager, 0x20, type, vertices, positions, 3u, false, &start, true) && !start &&
        VCall<int>(manager, 0x2c, indices, elements, 6u, false, &start) == 0;
    unsigned char inside[4]{}, outside[4]{};
    if (uploaded) {
        glViewport(0, 0, 8, 8);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glColor3f(1, 0, 0);
        VCall<void>(display, 0xe8, type, 3, 1, vertices, 3u, 0u, indices, 3u, 2u, 2u);
        glReadPixels(4, 3, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, inside);
        glReadPixels(0, 7, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, outside);
    }
    const bool vertexReleased = vertices && vertices->ReleaseReference();
    const bool indexReleased = indices && indices->ReleaseReference();
    auto* xterm = CreateDisplayObject(true);
    glClear(GL_COLOR_BUFFER_BIT);
    glColor3f(0, 1, 0);
    VCall<void>(xterm, 0xf0, type, 3, 1, positions, 3u, elements + 3, 3u);
    unsigned char pixel[4]{};
    glReadPixels(4, 3, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    const bool immediate = !pixel[0] && pixel[1] == 255 && !pixel[2];
    DestroyDisplayObject(xterm);
    type->ReleaseReference();
    const bool device = CheckDevice(display);
    const bool managers = CheckBufferManagers(display);
    const bool modes = CheckModes(display, 0) && CheckModes(display, 4);
    const bool worker = CheckWorker(display);
    const bool transforms = CheckTransforms(display);
    std::printf("device=%d immediate=%d buffers=%d modes=%d worker=%d transforms=%d\n",
                device, immediate, managers, modes, worker, transforms);
    const bool passes = CheckMaterialPasses(display);
    const bool lights = CheckLights(display);
    const bool stages = CheckStages(display);
    const bool targets = CheckExtraTargets(display);
    const bool readback = CheckReadback(display);
    const bool programs = CheckVertexPrograms(display);
    const bool combiners = CheckTextureCombiners(display);
    const bool compression = CheckCompression(display);
    std::printf("passes=%d lights=%d stages=%d targets=%d readback=%d programs=%d combiners=%d compression=%d\n",
                passes, lights, stages, targets, readback, programs, combiners, compression);
    const bool flat = CheckTexture(display, 0);
    const bool cube = CheckTexture(display, 1);
    const bool line = CheckTexture(display, 3);
    const bool compressed = CheckDxtAlpha(display);
    std::printf("DXT1 copied alpha: %s\n", compressed ? "ok" : "FAILED");
    DestroyDisplayObject(display);
    const bool drawn = inside[0] == 255 && !inside[1] && !inside[2] && !outside[0];
    std::printf("static uploaded=%d drawn=%d released=%d/%d\n", uploaded, drawn, vertexReleased, indexReleased);
    return uploaded && drawn && vertexReleased && indexReleased && immediate && device && managers && modes &&
           worker && transforms && passes && lights && stages && targets && readback && programs && combiners &&
           compression && flat && cube && line && compressed && glGetError() == GL_NO_ERROR;
}

using CGparameter = struct _CGparameter*;
extern "C" int cgGetParameterValuefr(CGparameter, int, float*);
extern "C" CGparameter cgGetArrayParameter(CGparameter, int);

static CGparameter Parameter(CGShaderConstant* constant)
{
    return reinterpret_cast<CGparameter*>(constant)[1];  // 61388: CGparameter immediately follows the vptr.
}

static bool CheckEffect(CGShaderLoader& loader, const char* file)
{
    const char* defines[] = {"ELEMENTS", "3", nullptr};
    if (loader.LoadEffect(nullptr, defines) || loader.LoadEffect(file, nullptr) ||
        loader.CreateTechnique("Draw") || loader.CreateConstant("value")) return false;
    if (!loader.LoadEffect(file, defines)) {
        std::puts("Cg effect failed to load");
        return false;
    }
    bool ok = !loader.LoadEffect(file, defines) && !loader.GetShader("missing") &&
              !loader.GetShaderConstant("missing");
    auto* technique = loader.GetShader("Draw");
    auto* value = loader.GetShaderConstant("value");
    auto* points = loader.GetShaderConstant("points");
    auto* matrices = loader.GetShaderConstant("matrices");
    auto* matrix = loader.GetShaderConstant("transform");
    ok = ok && technique && technique->IsValid() && technique == loader.GetShader("Draw") &&
         value && value->IsValid() && value == loader.GetShaderConstant("value") && points && matrices && matrix;
    if (!ok) std::printf("Cg lookup failed: %s\n", static_cast<const char*>(loader.GetLastError()));
    if (ok) {
        float data[32]{}, actual[16]{};
        for (int i = 0; i < 32; ++i) data[i] = static_cast<float>(i + 1);
        auto matches = [&](const char* name, CGparameter param, int n, int first = 0, bool columnMajor = false) {
            const int read = cgGetParameterValuefr(param, n, actual);
            for (int i = 0; i < n; ++i) {
                const int src = first + (columnMajor ? 4 * (i % 4) + i / 4 : i);
                if (read != n || actual[i] != data[src]) {
                    std::printf("Cg %s: read=%d/%d, [%d]=%g expected=%g\n", name, read, n, i, actual[i], data[src]);
                    return false;
                }
            }
            return true;
        };
        ok = value->Set4f(1, 2, 3, 4) && matches("float4", Parameter(value), 4);
        ok &= points->SetArray3f(data, 1, 2) && matches("float3[2]", cgGetArrayParameter(Parameter(points), 2), 3);
        ok &= matrix->SetMatrix4x4(data) && matches("column", Parameter(matrix), 16, 0, true);
        ok &= matrix->SetMatrix4x4Transpose(data) && matches("row", Parameter(matrix), 16);
        auto* element = cgGetArrayParameter(Parameter(matrices), 1);
        ok &= matrices->SetMatrix4x4Index(data, 1) && matches("column[1]", element, 16, 0, true);
        // The bundled cg.dll (RVA 0x1ca1c) advances the source by first * matrix size too.
        ok &= matrices->SetMatrix4x4Array(data, 1, 1) && matches("row[1]", element, 16, 16);
        glDisable(GL_BLEND);
        if (technique->BeginPass()) {
            const bool began = glIsEnabled(GL_BLEND);
            glDisable(GL_BLEND);
            const bool applied = technique->ApplyPass() && glIsEnabled(GL_BLEND);
            const bool ended = technique->EndPass() && !glIsEnabled(GL_BLEND);
            if (!began || !applied || !ended) std::printf("Cg blend: begin=%d apply=%d end=%d\n", began, applied, ended);
            ok &= began && applied && ended;
        } else {
            std::puts("Cg pass failed to start");
            ok = false;
        }
    }
    loader.Release();
    loader.UnloadEffect();
    return ok;
}

static bool CheckCg(bool retail)
{
    std::unique_ptr<CGShaderLoader> loader;
    if (retail) {
        const auto module = reinterpret_cast<unsigned char*>(LoadLibraryA(".\\RenderOpenGL_7c_orig.dll"));
        if (!module || *reinterpret_cast<void**>(module + 0x2d09c + 0x154) != module + 0xb680) return false;
        loader.reset(reinterpret_cast<CGShaderLoader*(__cdecl*)(void*)>(module + 0xb680)(nullptr));
    } else {
        auto* display = static_cast<Display*>(CreateDisplayObject(true));
        if (!display) return false;
        loader.reset(VCall<CGShaderLoader*>(display, 0x154));
        DestroyDisplayObject(display);
    }
    char tmp[MAX_PATH], file[MAX_PATH];
    const auto length = GetTempPathA(MAX_PATH, tmp);
    if (!loader || !length || length >= MAX_PATH || !GetTempFileNameA(tmp, "jet", 0, file)) return false;
    const char effect[] =
        "#if !defined(SPEEDTREE_VERTEX_PROFILE) || !defined(SPEEDTREE_PIXEL_PROFILE)\n#error profiles\n#endif\n"
        "float4 value; float3 points[ELEMENTS]; float4x4 matrices[ELEMENTS]; float4x4 transform;\n"
        "technique Draw { pass P { BlendEnable = true; } }\n";
    bool ok = false;
    if (FILE* f = std::fopen(file, "wb")) {
        const bool wrote = std::fputs(effect, f) >= 0;
        ok = std::fclose(f) == 0 && wrote && CheckEffect(*loader, file);
    }
    return DeleteFileA(file) && ok;
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    PluginCollection keep(UId(0));
    JetGetPluginsRenderOpenGL();
    struct Registry : PluginBase { using PluginBase::LookupPluginType; };
    PluginType* factory = nullptr;
    if (Registry::LookupPluginType(&factory, UId("6174F22A-5087-4ec6-B82F-1C98A354777A"), PString("StdOpenGL")).code ||
        GetModuleHandleA("RenderOpenGL_7c.dll")) return 2;
    TestContext context;
    if (!context.Create()) {
        std::printf("context failed\n");
        return 1;
    }
    const bool buffers = CheckStaticDraw();
    const bool retail = argc == 2 && !std::strcmp(argv[1], "--retail-cg");
    const bool cg = CheckCg(retail);
    std::printf("CgFX (%s): %s\n", retail ? "retail" : "local", cg ? "ok" : "FAILED");
    context.Destroy();
    const bool local = !GetModuleHandleA("RenderOpenGL_7c.dll");
    factory->ReleaseReference();
    return buffers && cg && local ? 0 : 3;
}
