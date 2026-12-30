// Fixed-function texture stages, separate from the programmable TextureCombiner plugins.
#include "DisplayObject.h"
#include "OpenGLExtensions.h"

#include <jet/DynamicArray.h>
#include <jet/Math.h>
#include <jet/RenderSystem.h>
#include <jet/RenderTypes.h>

#include <cstring>
#include <initializer_list>

namespace Jet::GL {
namespace {
constexpr GLenum texture0 = 0x84c0;
constexpr GLenum cube = 0x8513;
constexpr GLenum combine = 0x8570;
constexpr GLenum combine4 = 0x8503;
constexpr GLenum rgbScale = 0x8573;
constexpr Matrix4 identity{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};

void* Context(void* display) { return Field<void*>(display, 0x54); }

void Select(void* display, unsigned unit)
{
    auto& active = Field<unsigned>(Context(display), 0x2b0);
    if (active == unit) return;
    ext.ActiveTexture(texture0 + unit);
    active = unit;
}

// 0x86e0: disabling texturing preserves the target to restore when the mode comes back.
void Target(void* display, GLenum target)
{
    void* ctx = Context(display);
    const unsigned unit = Field<unsigned>(ctx, 0x2b0);
    auto& old = Field<GLenum*>(ctx, 0x2ac)[unit];
    const bool local = Field<bool>(ctx, 0x65), global = Field<bool>(display, 0x4a);
    auto& lastGlobal = Field<bool>(display, 0xf28);
    auto& lastLocal = Field<bool>(display, 0xf29);
    if (old == target && lastLocal == local && lastGlobal == global) return;
    const bool fixed = unit < Field<unsigned>(display, 0x214);
    if (fixed && old) glDisable(old);
    if (local && global) {
        if (fixed && target) glEnable(target);
        old = target;
    }
    lastGlobal = global;
    lastLocal = local;
}

void __cdecl TextureMode(void* display, bool on)
{
    Select(display, 0);
    const GLenum target = Field<GLenum*>(Context(display), 0x2ac)[0];
    Target(display, on ? (target ? target : GL_TEXTURE_2D) : 0);
}

template<GLenum target>
void __cdecl BindWhite(void* display, unsigned unit)
{
    if (unit >= Field<unsigned>(display, 0x218)) return;
    Select(display, unit);
    Target(display, target);
    glBindTexture(target, Field<GLuint>(display, target == cube ? 0xf18 : 0xf14));
}

struct Stage {
    GLuint list = 0;
    int unit = -1;
    Array<TextureArgs*, 128> args;
    JET_HEAP_OBJECT

    ~Stage()
    {
        if (list) glDeleteLists(list, 1);
        for (unsigned i = 0; i < args.Count(); ++i) Alloc::Delete(args[i]);
    }
};
JET_LAYOUT32(sizeof(Stage) == 0x14);

void __cdecl Append(void*, Stage* stage, const TextureArgs* args)
{
    auto* copy = ::new (Alloc::New(sizeof(TextureArgs))) TextureArgs(*args);
    stage->args.Add(copy);
}

Stage* __cdecl Build(void* display, int unit, const TextureArgs* color, const TextureArgs* alpha)
{
    if (!Field<bool>(display, 0xf3d)) return nullptr;
    auto* stage = new Stage;
    stage->unit = unit;
    Append(display, stage, color);
    Append(display, stage, alpha);
    return stage;
}

Stage* __cdecl Load(void* display, void* file)
{
    if (!Field<bool>(display, 0xf3d)) return nullptr;
    auto* stage = new Stage;
    while (VCall<bool>(display, 0x178, stage, file)) {}
    return stage;
}

void __cdecl Release(void*, Stage* stage) { delete stage; }

void ApplyArgs(const TextureArgs& args, bool nv)
{
    const auto channel = args.GetMode();
    if (channel == MODE_NONE) return;
    if (channel == MODE_STAGE) {
        ext.ActiveTexture(texture0 + args.GetStage());
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, combine);
        return;
    }
    // Retail tables 0x28fb8..0x29087. The alpha inputs start eight tokens after RGB.
    static constexpr GLint functions[]{GL_REPLACE, GL_MODULATE, GL_ADD, 0x8574, GL_ADD, GL_ADD,
                                        0x84e7, 0x8575, 0x86ae, 0x86af};
    static constexpr GLint sources[]{0x8578, 0x8577, GL_TEXTURE, 0x8576};
    const int fn = args.GetFn();
    glTexEnvi(GL_TEXTURE_ENV, 0x8571 + channel, functions[fn]);
    glTexEnvi(GL_TEXTURE_ENV, channel == MODE_COLOR ? rgbScale : GL_ALPHA_SCALE, args.GetMultiplier());
    const GLenum source = 0x8580 + 8 * channel, operand = 0x8590 + 8 * channel;
    for (int i = 0; i < args.GetNumArgs(); ++i) {
        glTexEnvi(GL_TEXTURE_ENV, source + i, sources[args.GetLoc(i)]);
        glTexEnvi(GL_TEXTURE_ENV, operand + i, GL_SRC_COLOR + 2 * args.GetArgMode(i) + args.IsArgMinus(i));
    }
    if (nv && fn == 4) {
        glTexEnvi(GL_TEXTURE_ENV, source + 3, GL_ZERO);
        glTexEnvi(GL_TEXTURE_ENV, operand + 3, channel == MODE_COLOR ? GL_ONE_MINUS_SRC_COLOR : GL_ONE_MINUS_SRC_ALPHA);
    }
}

void __cdecl Apply(void* display, Stage* stage)
{
    if (!stage) {
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    } else if (stage->list) {
        glCallList(stage->list);
    } else {
        stage->list = glGenLists(1);
        if (stage->list) glNewList(stage->list, GL_COMPILE_AND_EXECUTE);
        if (stage->unit >= 0) ext.ActiveTexture(texture0 + stage->unit);
        const bool nv = Field<bool>(display, 0xf3e);
        const int fn = nv && stage->args.Count() ? stage->args[0]->GetFn() : -1;
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, fn == 4 || fn == 5 ? combine4 : combine);
        for (unsigned i = 0; i < stage->args.Count(); ++i) ApplyArgs(*stage->args[i], nv);
        if (stage->list) glEndList();
    }
    // Changes inside a list do not change Jet's active-unit cache.
    ext.ActiveTexture(texture0 + Field<unsigned>(Context(display), 0x2b0));
}

void __cdecl Reset(void* display, unsigned unit)
{
    if (unit >= Field<unsigned>(display, 0x218)) return;
    Select(display, unit);
    if (unit) {
        Target(display, 0);
    } else {
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glTexEnvi(GL_TEXTURE_ENV, rgbScale, 1);
        glTexEnvi(GL_TEXTURE_ENV, GL_ALPHA_SCALE, 1);
    }
}

void __cdecl Constant(void* display, unsigned unit, const Color* color)
{
    Select(display, unit);
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, &color->r);
}

void __cdecl SignedConstant(void* display, unsigned unit, const Color* color)
{
    const Color mapped{color->r * .5f + .5f, color->g * .5f + .5f, color->b * .5f + .5f, color->a * .5f + .5f};
    Constant(display, unit, &mapped);
}

Matrix4& Matrix(void* display, unsigned unit) { return Field<Matrix4*>(Context(display), 0x25c)[unit]; }

void __cdecl LoadMatrix(void* display, unsigned unit, const Matrix4* matrix)
{
    if (unit >= Field<unsigned>(display, 0x218)) return;
    Select(display, unit);
    glMatrixMode(GL_TEXTURE);
    glLoadMatrixf(matrix->m);
    glMatrixMode(GL_MODELVIEW);
    CopyMatrix(Matrix(display, unit), *matrix);
}

void __cdecl ResetMatrix(void* display, unsigned unit)
{
    if (unit >= Field<unsigned>(display, 0x218)) return;
    Select(display, unit);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    Matrix(display, unit) = identity;
}

void __cdecl GetMatrix(void* display, unsigned unit, Matrix4* out)
{
    if (unit < Field<unsigned>(display, 0x218)) CopyMatrix(*out, Matrix(display, unit));
}

void __cdecl TexGen(void* display, unsigned unit, unsigned mode, unsigned count)
{
    static constexpr GLint modes[]{0, 0, GL_OBJECT_LINEAR, GL_SPHERE_MAP, 0x8511, 0x8512};
    if (unit >= Field<unsigned>(display, 0x218) || mode >= 6) return;
    Select(display, unit);
    auto& previous = Field<unsigned*>(Context(display), 0x2a4)[unit];
    if (mode < 2) count = 0;
    else if (!count || count > 4) count = 1;
    for (unsigned i = count; i < 4; ++i) glDisable(GL_TEXTURE_GEN_S + i);
    for (unsigned i = count; i-- > 0;) {
        glTexGeni(GL_S + i, GL_TEXTURE_GEN_MODE, modes[mode]);
        glEnable(GL_TEXTURE_GEN_S + i);
        if (mode == 2) glTexGenfv(GL_S + i, GL_OBJECT_PLANE, identity.m + 4 * i);
    }
    if (mode == 3) {
        Matrix4& matrix = Matrix(display, unit);
        for (int i = 4; i < 8; ++i) matrix.m[i] = -0.0f - matrix.m[i];
        LoadMatrix(display, unit, &matrix);
    } else if (mode < 2 && previous == 3) {
        ResetMatrix(display, unit);
    }
    previous = mode;
}

void __cdecl Projected(Display* display, unsigned unit, bool on, bool useAlpha)
{
    if (unit >= Field<unsigned>(display, 0x218)) return;
    Select(display, unit);
    for (unsigned i = 0; i < 4; ++i) {
        if (on) {
            glTexGeni(GL_S + i, GL_TEXTURE_GEN_MODE, GL_EYE_LINEAR);
            glTexGenfv(GL_S + i, GL_EYE_PLANE, identity.m + 4 * i);
            glEnable(GL_TEXTURE_GEN_S + i);
        } else glDisable(GL_TEXTURE_GEN_S + i);
    }
    if (!unit) {
        auto& src = Field<Src::Factor>(display, 0xf2c);
        auto& dst = Field<Dst::Factor>(display, 0xf30);
        auto& blend = Field<bool>(display, 0xf34);
        if (on) {
            display->GetAlphaBlendFunction(src, dst);
            blend = display->GetAlphaBlendMode();
            display->SetAlphaBlendMode(true);
            display->SetAlphaBlendFunction(useAlpha ? Src::SRC_SRC_ALPHA : Src::SRC_ONE,
                                           useAlpha ? Dst::DST_ONE_MINUS_SRC_ALPHA : Dst::DST_ONE);
        } else {
            display->SetAlphaBlendMode(blend);
            display->SetAlphaBlendFunction(src, dst);
        }
    }
    if (!on) display->EnablePolygonOffset(static_cast<DPolygonOffsetMode>(2), false);
}
}  // namespace

void SetTextureTarget(void* display, unsigned unit, GLenum target)
{
    Select(display, unit);
    Target(display, target);
}

bool InitializeContext(void* display)
{
    LoadExtensions();
    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    if (!version || !ext.ActiveTexture || !ext.ClientActiveTexture) return false;
    const bool gl13 = version[0] >= '2' || (version[0] == '1' && version[2] >= '3');
    Field<bool>(display, 0xf3d) = gl13 || IsSupported("GL_ARB_texture_env_combine");
    Field<bool>(display, 0xf3e) = IsSupported("GL_NV_texture_env_combine4");
    Field<bool>(display, 0xf58) = gl13 || IsSupported("GL_ARB_texture_env_dot3");
    auto& fixed = Field<GLint>(display, 0x214);
    auto& images = Field<GLint>(display, 0x218);
    auto& coords = Field<GLint>(display, 0x21c);
    glGetIntegerv(0x84e2, &fixed);
    if (fixed < 1) fixed = 1;
    images = coords = fixed;
    if (version[0] >= '2' || IsSupported("GL_ARB_fragment_program") || IsSupported("GL_ARB_fragment_shader")) {
        glGetIntegerv(0x8872, &images);
        glGetIntegerv(0x8871, &coords);
        if (images < 1 || coords < 1) images = coords = fixed;
    }
    auto& lights = Field<int>(display, 0x50);
    glGetIntegerv(GL_MAX_LIGHTS, &lights);
    InitializeArrays(display, Context(display));
    const unsigned white = ~0u;
    glGenTextures(1, &Field<GLuint>(display, 0xf14));
    glBindTexture(GL_TEXTURE_2D, Field<GLuint>(display, 0xf14));
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, &white);
    glGenTextures(1, &Field<GLuint>(display, 0xf18));
    glBindTexture(cube, Field<GLuint>(display, 0xf18));
    for (int i = 0; i < 6; ++i) glTexImage2D(0x8515 + i, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, &white);
    return true;
}

void InitializeArrays(void* display, void* ctx)
{
    const int lights = Field<int>(display, 0x50);
    const int images = Field<int>(display, 0x218);
    Field<void*>(ctx, 0x2b8) = std::memset(Alloc::New(lights * 0x48), 0xa5, lights * 0x48);
    std::memset(&Field<DisplayMaterial>(ctx, 0x260), 0xa5, sizeof(DisplayMaterial));
    auto* targets = Field<GLenum*>(ctx, 0x2ac) = static_cast<GLenum*>(Alloc::New(images * sizeof(GLenum)));
    auto* modes = Field<unsigned*>(ctx, 0x2a4) = static_cast<unsigned*>(Alloc::New(images * sizeof(unsigned)));
    auto* matrices = Field<Matrix4*>(ctx, 0x25c) = static_cast<Matrix4*>(Alloc::New(images * sizeof(Matrix4)));
    for (int i = 0; i < images; ++i) {
        targets[i] = modes[i] = 0;
        matrices[i] = identity;
    }
}

void ReleaseContext(void* display)
{
    void* ctx = Context(display);
    if (!ctx || !Field<GLenum*>(ctx, 0x2ac)) return;
    glDeleteTextures(1, &Field<GLuint>(display, 0xf14));
    glDeleteTextures(1, &Field<GLuint>(display, 0xf18));
    ReleaseArrays(ctx);
}

void ReleaseArrays(void* ctx)
{
    // PBuffer arrays are allocated only on first use. Jet's allocator cannot free null.
    for (unsigned offset : {0x2ac, 0x25c, 0x2a4, 0x2b8}) {
        auto& block = Field<void*>(ctx, offset);
        if (block) Alloc::Delete(block);
        block = nullptr;
    }
}

void InstallTextureSlots(void** table)
{
    table[0x74 / 4] = reinterpret_cast<void*>(&LoadMatrix);
    table[0x78 / 4] = reinterpret_cast<void*>(&ResetMatrix);
    table[0x7c / 4] = reinterpret_cast<void*>(&GetMatrix);
    table[0xa0 / 4] = reinterpret_cast<void*>(&BindWhite<GL_TEXTURE_2D>);
    table[0xa4 / 4] = reinterpret_cast<void*>(&BindWhite<cube>);
    table[0x11c / 4] = reinterpret_cast<void*>(&Build);
    table[0x120 / 4] = reinterpret_cast<void*>(&Load);
    table[0x124 / 4] = reinterpret_cast<void*>(&Release);
    table[0x128 / 4] = reinterpret_cast<void*>(&Apply);
    table[0x12c / 4] = reinterpret_cast<void*>(&Reset);
    table[0x130 / 4] = reinterpret_cast<void*>(&Constant);
    table[0x134 / 4] = reinterpret_cast<void*>(&SignedConstant);
    table[0x17c / 4] = reinterpret_cast<void*>(&Append);
    table[0x214 / 4] = reinterpret_cast<void*>(&TextureMode);
    table[0x218 / 4] = reinterpret_cast<void*>(&Projected);
    table[0x240 / 4] = reinterpret_cast<void*>(&TexGen);
}
}  // namespace Jet::GL
