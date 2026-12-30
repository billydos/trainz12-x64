// RenderOpenGL_7c: texture, indexed draw and CgFX checks over a real WGL context.
#include "DisplayObject.h"
#include "DisplayTextureOpenGL.h"
#include "StaticBufferOpenGL.h"

#include <jet/Bitmap.h>
#include <jet/GfxLanguage.h>
#include <jet/RenderSystem.h>
#include <jet/VCall.h>

#include <windows.h>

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
    for (unsigned level = 0; level < 2; ++level) {
        for (unsigned face = 0; face < faces; ++face) {
            DisplayFormat output;
            Bitmap* read = texture.GetBitmap(level, face, output, DFORMAT_DEFAULT);
            if (!read) return false;
            const Rect extent = static_cast<Rect>(*read);
            if (extent.w != size.w >> level || extent.h != (line ? 1 : size.h >> level) || output.id != DFORMAT_DEFAULT)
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
    const GLenum error = glGetError();
    std::printf("dimension=%u faces=%u unloaded=%d bounds=%d bound=%d pixels=%u errors=%u glerr=%u\n",
                dimension, faces, unloaded, bounds, bound, pixels, errors, error);
    texture.Destroy();
    return unloaded && bounds && bound && !errors && error == GL_NO_ERROR && rejected(0, 0) &&
           CheckSingleLevel(texture, dimension);
}

static bool CheckTexture(unsigned dimension)
{
    DisplayTextureOpenGL texture(nullptr);
    return CheckTexture(texture, dimension);
}

static bool CheckStaticBuffer(unsigned stride)
{
    GL::StaticBufferOpenGL buffer(4, stride);
    unsigned char source[32];
    std::memset(source, 0x19, sizeof(source));
    if (!buffer.Upload(source, 4, false) || std::memcmp(buffer.data, source, 4 * stride)) return false;
    std::memset(source, 0x27, sizeof(source));
    if (!buffer.Upload(source, 4, false) || buffer.data[0] != 0x19) return false;
    if (!buffer.Upload(source, 2, true) || std::memcmp(buffer.data, source, 2 * stride)) return false;
    if (buffer.Upload(source, 5, true)) return false;
    for (unsigned index = 2 * stride; index < 4 * stride; ++index)
        if (buffer.data[index] != 0x19) return false;
    if (stride == 2 && (buffer.IndexRange(1, 2, 2) != buffer.data + 4 ||
                        buffer.IndexRange(1, 3, 2) || buffer.IndexRange(~0u, 1, 0) ||
                        buffer.IndexRange(0, 1, ~0u))) return false;
    return true;
}

static bool CheckStaticDraw()
{
    auto* display = static_cast<Display*>(CreateDisplayObject(true));
    if (!display) return false;
    InitializeBufferManager(display);
    auto* manager = display->GetVertexBufferManager();
    if (!manager) {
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
    type->ReleaseReference();
    VDelete(manager);
    DestroyDisplayObject(display);
    const bool drawn = inside[0] == 255 && !inside[1] && !inside[2] && !outside[0];
    std::printf("static uploaded=%d drawn=%d released=%d/%d\n", uploaded, drawn, vertexReleased, indexReleased);
    return uploaded && drawn && vertexReleased && indexReleased && glGetError() == GL_NO_ERROR;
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
    if (!CheckStaticBuffer(2) || !CheckStaticBuffer(4) || !CheckStaticBuffer(8)) return 2;
    TestContext context;
    if (!context.Create()) {
        std::printf("context failed\n");
        return 1;
    }
    const bool buffers = CheckStaticDraw();
    const bool flat = CheckTexture(0);
    const bool cube = CheckTexture(1);
    const bool line = CheckTexture(3);
    const bool retail = argc == 2 && !std::strcmp(argv[1], "--retail-cg");
    const bool cg = CheckCg(retail);
    std::printf("CgFX (%s): %s\n", retail ? "retail" : "local", cg ? "ok" : "FAILED");
    context.Destroy();
    return buffers && flat && cube && line && cg ? 0 : 3;
}
