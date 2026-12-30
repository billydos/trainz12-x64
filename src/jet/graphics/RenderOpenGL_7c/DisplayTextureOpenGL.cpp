// RenderOpenGL_7c: the OpenGL display texture (unit 3 of the port).
#include "DisplayTextureOpenGL.h"

#include "DisplayObject.h"
#include "DisplayInterfaceWGL.h"
#include "OpenGLExtensions.h"

#include <jet/RenderSystem.h>
#include <jet/VCall.h>

#include <windows.h>

#include <cstdint>
#include <new>

// GL 1.2+ / vendor tokens that the Windows 1.1 header does not carry
namespace {
constexpr GLenum kTextureCubeMap = 0x8513;
constexpr GLenum kTextureCubeMapPositiveX = 0x8515;
constexpr GLenum kGenerateMipmap = 0x8191;
constexpr GLenum kTextureMaxAnisotropy = 0x84FE;
// 0xae48: RGB DXT1 would turn the transparent selector into opaque black.
constexpr GLenum kCompressedRgbaDxt1 = 0x83F1;
constexpr GLenum kCompressedRgbaDxt3 = 0x83F2;
constexpr GLenum kCompressedRgbaDxt5 = 0x83F3;
constexpr GLenum kBgra = 0x80E1;
constexpr GLenum kBgr = 0x80E0;
constexpr GLenum kClampToEdge = 0x812F;
constexpr GLenum kUnsignedShort4444Rev = 0x8365;
constexpr GLenum kUnsignedShort1555Rev = 0x8366;
constexpr GLenum kUnsignedInt8888 = 0x8035;
constexpr GLenum kDepthComponent16 = 0x81A5;
constexpr GLenum kDepthComponent24 = 0x81A6;
constexpr GLenum kDepthComponent32 = 0x81A7;
constexpr GLenum kRgba8 = 0x8058;
constexpr GLenum kRgb8 = 0x8051;
constexpr GLenum kRgba4 = 0x8056;
constexpr GLenum kTexture3D = 0x806F;
constexpr GLenum kMaxTextureUnits = 0x84E2;
constexpr GLenum kUnsignedShort565 = 0x8363;
constexpr GLenum kRgb5 = 0x8050;
}  // namespace

namespace Jet {

// 0x3660: each dedicated WGL drawable has its own Jet state but shares texture names.
struct PBufferContext {
    bool direct;
    void* state;
    HDC dc;
    HANDLE buffer;
    HDC windowDC;
    HGLRC windowRC;
    HGLRC rc;
    Size size;
    unsigned refs;

    JET_HEAP_OBJECT

    ~PBufferContext()
    {
        if (state) {
            GL::ReleaseArrays(state);
            GL::DestroyState(state);
        }
        if (rc && rc != windowRC) wglDeleteContext(rc);
        if (dc) GL::ext.ReleasePbufferDC(buffer, dc);
        if (buffer) GL::ext.DestroyPbuffer(buffer);
    }
};

namespace {

struct GlFormat {
    GLint internalFormat;
    GLenum format;
    GLenum type;
    bool compressed;
};

GlFormat MapFormat(int id)
{
    switch (id) {
    case 1: return {kRgba8, kBgra, GL_UNSIGNED_BYTE, false};
    case 2: return {kRgba8, GL_RGBA, GL_UNSIGNED_BYTE, false};
    case 3: return {kRgb8, kBgra, GL_UNSIGNED_BYTE, false};
    case 4: return {kRgb8, GL_RGBA, GL_UNSIGNED_BYTE, false};
    case 5: return {GL_RGB8, kBgr, GL_UNSIGNED_BYTE, false};
    case 6: return {GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, false};
    case 7: return {kRgba4, kBgra, kUnsignedShort4444Rev, false};
    case 8: return {GL_RGB, GL_RGB, kUnsignedShort565, false};
    case 9: return {kRgb5, kBgra, kUnsignedShort1555Rev, false};
    case 10: return {kCompressedRgbaDxt1, 0, 0, true};
    case 11: return {kCompressedRgbaDxt3, 0, 0, true};
    case 12: return {kCompressedRgbaDxt5, 0, 0, true};
    case 13: return {GL_LUMINANCE, GL_LUMINANCE, GL_UNSIGNED_BYTE, false};
    case 14: return {GL_LUMINANCE, GL_LUMINANCE, GL_UNSIGNED_SHORT, false};
    case 15: return {GL_LUMINANCE_ALPHA, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, false};
    case 16: return {GL_ALPHA, GL_ALPHA, GL_UNSIGNED_BYTE, false};
    case 17: return {kDepthComponent16, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, false};
    case 18: return {kDepthComponent24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, false};
    case 19: return {kDepthComponent32, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, false};
    case 21: return {kRgba8, GL_RGBA, kUnsignedInt8888, false};
    case 22: return {kRgba4, GL_RGBA, kUnsignedShort4444Rev, false};
    default: return {kRgba8, kBgra, GL_UNSIGNED_BYTE, false};
    }
}

Size MipSize(Size size, unsigned level)
{
    size.w >>= level & 31;
    size.h >>= level & 31;
    if (size.w > 0 && !size.h) size.h = 1;
    if (size.h > 0 && !size.w) size.w = 1;
    return size;
}

bool FitsMip(Size size, unsigned level, const Rect& area)
{
    const Size extent = MipSize(size, level);
    return area.x + area.w <= extent.w && area.y + area.h <= extent.h;
}

GLenum ImageTarget(GLenum target, unsigned face)
{
    if (target == kTextureCubeMap) return face < 6 ? kTextureCubeMapPositiveX + face : 0;
    return target == GL_TEXTURE_1D || target == GL_TEXTURE_2D ? target : 0;
}

TextureFilter Filter(TextureFilter filter, bool mipmapped = false, TextureFilter mip = {})
{
    static constexpr GLenum filters[] = {GL_NEAREST, GL_LINEAR};
    static constexpr GLenum mipFilters[] = {GL_NEAREST_MIPMAP_NEAREST, GL_NEAREST_MIPMAP_LINEAR,
                                            GL_LINEAR_MIPMAP_NEAREST, GL_LINEAR_MIPMAP_LINEAR};
    if (static_cast<unsigned>(filter) > 1) return filter;
    return static_cast<TextureFilter>(mipmapped ? mipFilters[filter * 2 + (mip == 1)] : filters[filter]);
}

TextureWrap Wrap(TextureWrap wrap)
{
    static constexpr GLenum modes[] = {GL_CLAMP, kClampToEdge, GL_REPEAT};
    return static_cast<unsigned>(wrap) < 3 ? static_cast<TextureWrap>(modes[wrap]) : wrap;
}

void SetUnpack(const Bitmap& bitmap, const DisplayFormat& format)
{
    const unsigned bytes = format.bits >> 3;
    const unsigned pitch = bitmap.GetPitch();
    glPixelStorei(GL_UNPACK_ROW_LENGTH, bytes ? pitch / bytes : 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, pitch % 4 ? 1 : 4);
}

float LimitAnisotropy(Display* display, float requested)
{
    if (display && requested > VCall<float>(display, 0x28)) return VCall<float>(display, 0x28);
    return requested;
}

// 0xcd5e: sampler overrides do not change mip generation or its context-wide hint.
void ApplySampler(const DisplayTextureOpenGL& texture, bool anisotropySupport, float anisotropy)
{
    const GLenum target = texture.textureTarget;
    if (anisotropySupport) glTexParameterf(target, kTextureMaxAnisotropy, anisotropy);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, texture.wrapS);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, texture.wrapT);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, texture.minFilter);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, texture.magFilter);
}

}  // namespace

bool DisplayTextureOpenGL::anisotropySupport = false;
bool DisplayTextureOpenGL::canAutoMip = false;
unsigned int DisplayTextureOpenGL::numObjects = 0;
const DisplayTextureOpenGL** DisplayTextureOpenGL::bound = nullptr;
unsigned DisplayTextureOpenGL::maxTextureUnits = 1;

DisplayTextureOpenGL::DisplayTextureOpenGL(Display* display)
    : DisplayTexture(display), apiTexture(0xffffffff), renderContext(0), firstLevel(0xffffffff),
      minFilter(static_cast<TextureFilter>(GL_NEAREST)), magFilter(static_cast<TextureFilter>(GL_NEAREST)),
      wrapS(static_cast<TextureWrap>(GL_REPEAT)), wrapT(static_cast<TextureWrap>(GL_REPEAT)), internalFormat(0),
      textureTarget(0), formatId(0), dirty(false), bound61(false), bindCount(0), flag68(true)
{
    if (numObjects++ == 0) {
        GL::LoadExtensions();
        canAutoMip = GL::IsSupported("GL_SGIS_generate_mipmap") || GL::IsSupported("GL_EXT_framebuffer_object");
        GLint units = display ? display->GetMaxTextureImageUnits() : 1;
        if (!display) glGetIntegerv(kMaxTextureUnits, &units);
        maxTextureUnits = static_cast<unsigned>(units);
        bound = new const DisplayTextureOpenGL*[maxTextureUnits]();
        anisotropySupport = GL::IsSupported("GL_EXT_texture_filter_anisotropic");
    }
}

DisplayTextureOpenGL::DisplayTextureOpenGL(const DisplayTextureOpenGL& o)
    : DisplayTexture(o), apiTexture(o.apiTexture), renderContext(o.renderContext), firstLevel(o.firstLevel),
      minFilter(o.minFilter), magFilter(o.magFilter), wrapS(o.wrapS), wrapT(o.wrapT), internalFormat(o.internalFormat),
      textureTarget(o.textureTarget), formatId(o.formatId), dirty(o.dirty), bound61(o.bound61), bindCount(o.bindCount),
      flag68(o.flag68)
{
    ++numObjects;
}

DisplayTextureOpenGL::~DisplayTextureOpenGL()
{
    Destroy();
    if (--numObjects == 0) {
        delete[] bound;
        bound = nullptr;
    }
}

DisplayTextureOpenGL& DisplayTextureOpenGL::operator=(const DisplayTextureOpenGL& o)
{
    if (this == &o) return *this;
    DisplayTexture::operator=(o);
    apiTexture = o.apiTexture;
    renderContext = o.renderContext;
    firstLevel = o.firstLevel;
    minFilter = o.minFilter;
    magFilter = o.magFilter;
    wrapS = o.wrapS;
    wrapT = o.wrapT;
    internalFormat = o.internalFormat;
    textureTarget = o.textureTarget;
    formatId = o.formatId;
    dirty = o.dirty;
    bound61 = o.bound61;
    bindCount = o.bindCount;
    flag68 = o.flag68;
    return *this;
}

DisplayOpenGL* __cdecl DisplayTextureOpenGL::GetDisplay() const
{
    return reinterpret_cast<DisplayOpenGL*>(display);
}

DisplayInterfaceWGL* __cdecl DisplayTextureOpenGL::GetWinInterface() const
{
    return *reinterpret_cast<DisplayInterfaceWGL* const*>(reinterpret_cast<const char*>(display) + 0xf00);
}

void __cdecl DisplayTextureOpenGL::InitInstance(DisplayTextureOpenGL&) const {}

void __cdecl DisplayTextureOpenGL::BindTexture(unsigned int unit) const
{
    glBindTexture(textureTarget, apiTexture);
    if (unit >= maxTextureUnits || !bound) return;
    if (renderContext && renderContext->direct && !bound61)
        bound61 = GL::ext.BindTexImage(renderContext->buffer, flag68 ? 0x2083 : 0x20a7) != FALSE;
    if (bound[unit]) --bound[unit]->bindCount;
    bound[unit] = this;
    ++bindCount;
}

void __cdecl DisplayTextureOpenGL::UnbindRenderTexture(unsigned int unit) const
{
    if (unit >= maxTextureUnits || !bound) return;
    const auto* previous = bound[unit];
    if (previous && previous != this) previous->ReleaseImage();
}

void DisplayTextureOpenGL::ReleaseImage() const
{
    if (!bound61) return;
    GL::ext.ReleaseTexImage(renderContext->buffer, flag68 ? 0x2083 : 0x20a7);
    bound61 = false;
}

void __cdecl DisplayTextureOpenGL::SetBasicState() const
{
    if (apiTexture == 0xffffffff) return;
    if (autoMip) {
        static constexpr GLenum hints[] = {GL_DONT_CARE, GL_DONT_CARE, GL_FASTEST, GL_NICEST};
        glTexParameteri(textureTarget, kGenerateMipmap, 1);
        if (static_cast<unsigned>(autoMip) < 4) glHint(0x8192, hints[autoMip]);
    }
    ApplySampler(*this, anisotropySupport, anisotropy);
}

void __cdecl DisplayTextureOpenGL::Destroy()
{
    if (renderContext) {
        if (GL::Field<void*>(display, 0xf38) == this) display->SetRenderTarget(nullptr, 0);
        ReleaseImage();
        if (!--renderContext->refs) {
            auto* iface = GetWinInterface();
            if (iface && iface->pbuffer == renderContext) iface->pbuffer = nullptr;
            delete renderContext;
        }
        renderContext = nullptr;
    }
    for (unsigned unit = 0; bound && unit < maxTextureUnits && bindCount; ++unit) {
        if (bound[unit] == this) {
            bound[unit] = nullptr;
            --bindCount;
        }
    }
    if (mipLevels != 0 || apiTexture != 0xffffffff) {
        if (apiTexture != 0xffffffff) {
            GLuint id = apiTexture;
            glDeleteTextures(1, &id);
            apiTexture = 0xffffffff;
        }
        mipLevels = 0;
        firstLevel = 0xffffffff;
    }
}

bool __cdecl DisplayTextureOpenGL::Create(const Size& size, const DisplayFormat& format, TextureDimension dimension_,
                                          unsigned int mips, TextureAutoMip autoMip_, unsigned int depth,
                                          float anisotropy, TextureHint hint, TextureFilter minFilter_,
                                          TextureFilter magFilter_, TextureFilter mipFilter, TextureWrap wrapS_,
                                          TextureWrap wrapT_, const RenderTextureConstruct& construct)
{
    Destroy();
    static constexpr GLenum targets[] = {GL_TEXTURE_2D, kTextureCubeMap, kTexture3D, GL_TEXTURE_1D};
    textureTarget = static_cast<unsigned>(dimension_) < 4 ? targets[dimension_] : 0;
    state = 2;
    const bool renderTarget = construct.GetRenderType() != 0;
    if (!textureTarget || textureTarget == kTexture3D || (renderTarget && textureTarget == GL_TEXTURE_1D))
        return false;
    if ((size.w & (size.w - 1)) || (size.h & (size.h - 1))) return false;
    format.Classify();
    formatId = format.id;
    const GlFormat mapped = MapFormat(formatId);
    internalFormat = mapped.internalFormat;
    this->size = size;
    dimension = dimension_;
    depthLevels = depth;
    const bool mipmapped = hint != 1 && mips > 1;
    mipLevels = mipmapped ? mips : 1;
    flags = static_cast<unsigned char>((flags & ~3) | (mapped.compressed ? 1 : 0) | (mipmapped ? 2 : 0));
    autoMip = mipmapped && canAutoMip ? static_cast<char>(autoMip_) : 0;
    requestedAnisotropy = anisotropy == 0.0f ? TextureResource::GetDefaultAnisotropyFilterLevel() : anisotropy;
    this->anisotropy = LimitAnisotropy(display, requestedAnisotropy);
    if (this->anisotropy < 1.0f) this->anisotropy = 1.0f;
    if (minFilter_ == 2) minFilter_ = TextureResource::GetDefaultMinFilter();
    if (magFilter_ == 2) magFilter_ = TextureResource::GetDefaultMagFilter();
    if (mipFilter == 2) mipFilter = TextureResource::GetDefaultMipFilter();
    minFilter = Filter(minFilter_, mipmapped, mipFilter);
    magFilter = Filter(magFilter_);
    wrapS = Wrap(wrapS_);
    wrapT = Wrap(wrapT_);
    dirty = true;

    glGetError();
    GLuint id = 0;
    glGenTextures(1, &id);
    if (glGetError() != GL_NO_ERROR || !id) return false;
    apiTexture = id;

    if (this->construct && this->construct != &construct) {
        this->construct->~RenderTextureConstruct();
        Alloc::Delete(this->construct);
        this->construct = nullptr;
    }
    if (renderTarget) {
        if (!this->construct) {
            void* const memory = Alloc::New(sizeof(RenderTextureConstruct));
            if (!memory) return false;
            this->construct = ::new (memory) RenderTextureConstruct(construct);
        }
        flag68 = construct.GetRenderType() != 2;
        if ((construct.GetUseMainContext() || construct.GetCreateContext()) && !CreateRenderContext()) return false;
        glBindTexture(textureTarget, id);
        const unsigned faces = textureTarget == kTextureCubeMap ? depth : 1;
        for (unsigned face = 0; face < faces && face < 6; ++face)
            glTexImage2D(ImageTarget(textureTarget, face), 0, internalFormat, size.w, size.h, 0, mapped.format,
                         mapped.type, nullptr);
        SetBasicState();
        firstLevel = 0;
    } else if (textureTarget == GL_TEXTURE_2D && mipmapped && !autoMip_) {
        glBindTexture(textureTarget, id);
        glTexImage2D(textureTarget, 0, internalFormat, size.w, size.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    }
    state = 1;
    return true;
}

bool __cdecl DisplayTextureOpenGL::Load(unsigned int level, DisplayFormat& format, const Bitmap& bitmap,
                                        unsigned int face)
{
    if (apiTexture == 0xffffffff) return false;
    if (level >= mipLevels) return true;
    const GLenum target = ImageTarget(textureTarget, face);
    if (!target || !bitmap.IsValid()) return false;
    format.Classify();
    const GlFormat mapped = MapFormat(format.id);
    glBindTexture(textureTarget, apiTexture);
    glGetError();
    if (dirty) {
        SetBasicState();
        dirty = false;
    }
    if (mapped.compressed) {
        if (target == GL_TEXTURE_1D) {
            using CompressedImage1D = void(APIENTRY*)(GLenum, GLint, GLenum, GLsizei, GLint, GLsizei, const void*);
            const auto upload = reinterpret_cast<CompressedImage1D>(wglGetProcAddress("glCompressedTexImage1DARB"));
            if (!upload) return false;
            upload(target, level, mapped.internalFormat, bitmap.width, 0, bitmap.GetNumBytes(), bitmap.GetPtr());
        } else {
            if (!GL::ext.CompressedTexImage2D) return false;
            GL::ext.CompressedTexImage2D(target, level, mapped.internalFormat, bitmap.width, bitmap.height, 0,
                                          bitmap.GetNumBytes(), bitmap.GetPtr());
        }
    } else if (target == GL_TEXTURE_1D) {
        glTexImage1D(target, level, internalFormat, bitmap.width, 0, mapped.format, mapped.type, bitmap.GetPtr());
    } else {
        glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
        SetUnpack(bitmap, format);
        glTexImage2D(target, level, internalFormat, bitmap.width, bitmap.height, 0, mapped.format, mapped.type,
                     bitmap.GetPtr());
        glPopClientAttrib();
    }
    if (glGetError() != GL_NO_ERROR) return false;
    if (level < firstLevel) firstLevel = level;
    SetDataLost(false);
    return true;
}

bool __cdecl DisplayTextureOpenGL::SubLoad(unsigned int level, const Rect& area, DisplayFormat& format,
                                           const Bitmap& bitmap, unsigned int face)
{
    if (apiTexture == 0xffffffff) return false;
    if (level >= mipLevels) return true;
    const GLenum target = ImageTarget(textureTarget, face);
    if (!target || !FitsMip(size, level, area) || !bitmap.IsValid()) return false;
    format.Classify();
    const GlFormat mapped = MapFormat(format.id);
    if (mapped.compressed) return false;
    glBindTexture(textureTarget, apiTexture);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    SetUnpack(bitmap, format);
    if (target == GL_TEXTURE_1D)
        glTexSubImage1D(target, level, area.x, area.w, mapped.format, mapped.type, bitmap.GetPtr());
    else
        glTexSubImage2D(target, level, area.x, area.y, area.w, area.h, mapped.format, mapped.type, bitmap.GetPtr());
    glPopClientAttrib();
    SetDataLost(false);
    return true;
}

bool __cdecl DisplayTextureOpenGL::SubloadFromFrame(unsigned int level, const Point& at, const Rect& area,
                                                    unsigned int face)
{
    const GLenum target = ImageTarget(textureTarget, face);
    if (apiTexture == 0xffffffff || !target || !FitsMip(size, level, area)) return false;
    glBindTexture(textureTarget, apiTexture);
    if (static_cast<int>(level) < 0) {
        if (autoMip) glTexParameteri(textureTarget, kGenerateMipmap, 1);
        level = 0;
    }
    if (level < firstLevel) firstLevel = level;
    if (area.w && area.h)
        glCopyTexSubImage2D(target, level, area.x, area.y, at.x, at.y, area.w, area.h);
    else
        glCopyTexSubImage2D(target, level, 0, 0, at.x, at.y, size.w, size.h);
    SetDataLost(false);
    return true;
}

bool __cdecl DisplayTextureOpenGL::CreateRenderContext()
{
    if (renderContext) return true;
    const auto& api = GL::ext;
    if (!display || !construct || !api.ChoosePixelFormatARB || !api.CreatePbuffer || !api.GetPbufferDC ||
        !api.ReleasePbufferDC || !api.DestroyPbuffer || !api.QueryPbuffer) return false;
    const bool main = construct->GetUseMainContext();
    const bool shared = !main && construct->GetSharedPBuffer();
    auto* iface = GetWinInterface();
    if (shared && iface && iface->pbuffer) {
        auto* current = static_cast<PBufferContext*>(iface->pbuffer);
        if (size.w <= current->size.w && size.h <= current->size.h) {
            ++current->refs;
            renderContext = current;
            return true;
        }
    }
    const HDC windowDC = iface ? iface->DeviceContext() : wglGetCurrentDC();
    const HGLRC windowRC = iface ? iface->RenderContext() : wglGetCurrentContext();
    const bool cube = textureTarget == kTextureCubeMap;
    const bool depth = construct->GetRenderType() != 1;
    const bool direct = !construct->GetSharedPBuffer() && api.BindTexImage && api.ReleaseTexImage &&
                        (!cube || api.SetPbufferAttrib) && flag68 && api.GetExtensionsStringARB &&
                        GL::HasExtension(api.GetExtensionsStringARB(windowDC), "WGL_ARB_render_texture");
    int attributes[12]{0x202d, 1, 0x2010, 1}; // DRAW_TO_PBUFFER, SUPPORT_OPENGL
    int n = 4;
    if (flag68) {
        attributes[n++] = 0x2013;
        attributes[n++] = 0x202b;
        if (direct) {
            attributes[n++] = 0x2071; // BIND_TO_TEXTURE_RGBA
            attributes[n++] = 1;
        }
    }
    if (depth) {
        attributes[n++] = 0x2022;
        attributes[n++] = 24;
    }
    int formats[256];
    UINT count = 0;
    if (!api.ChoosePixelFormatARB(windowDC, attributes, nullptr, 256, formats, &count) || !count) return false;
    int format = formats[0];
    if (main) {
        format = GetPixelFormat(windowDC);
        unsigned i = 0;
        while (i < count && formats[i] != format) ++i;
        if (i == count) return false;
    }
    const int props[]{0x2072, 0x2076, 0x2073, cube ? 0x2078 : 0x207a, 0x2074, autoMip != 0, 0};
    auto* ctx = new PBufferContext{};
    ctx->refs = 1;
    ctx->direct = direct;
    ctx->windowDC = windowDC;
    ctx->windowRC = windowRC;
    ctx->buffer = api.CreatePbuffer(windowDC, format, size.w, size.h, direct ? props : props + 6);
    if (ctx->buffer) ctx->dc = api.GetPbufferDC(ctx->buffer);
    if (ctx->dc) ctx->rc = main ? windowRC : wglCreateContext(ctx->dc);
    if (!ctx->rc || (!main && !wglShareLists(windowRC, ctx->rc)) ||
        !api.QueryPbuffer(ctx->buffer, 0x2034, &ctx->size.w) || !api.QueryPbuffer(ctx->buffer, 0x2035, &ctx->size.h)) {
        delete ctx;
        return false;
    }
    if (!main) ctx->state = GL::CreateState();
    if (shared && iface) iface->pbuffer = ctx;
    renderContext = ctx;
    return true;
}

void __cdecl DisplayTextureOpenGL::SetRenderTarget(Display* display, DisplayTextureOpenGL* texture, unsigned face)
{
    auto& previous = GL::Field<DisplayTextureOpenGL*>(display, 0xf38);
    auto& active = GL::Field<void*>(display, 0x54);
    void* const primary = GL::Field<void*>(display, 0xf68);
    if (previous) {
        const auto* old = previous->renderContext;
        if (!old->direct) {
            const auto& size = previous->size;
            previous->SubloadFromFrame(0, {0, 0}, {0, 0, size.w, size.h}, previous->construct->GetActiveDepthLevel());
        }
        if (!texture) {
            if (wglMakeCurrent(old->windowDC, old->windowRC)) {
                previous = nullptr;
                active = primary;
            }
            return;
        }
    }
    if (!texture || !texture->renderContext) return;
    auto* ctx = texture->renderContext;
    texture->ReleaseImage();
    if (!wglMakeCurrent(ctx->dc, ctx->rc)) return;
    texture->construct->SetActiveDepthLevel(face);
    if (ctx->direct && texture->textureTarget == kTextureCubeMap) {
        const int props[]{0x207c, 0x207d + static_cast<int>(face), 0};
        GL::ext.SetPbufferAttrib(ctx->buffer, props);
    }
    active = ctx->state ? ctx->state : primary;
    if (ctx->state && !GL::Field<void*>(active, 0x2ac)) {
        GL::InitializeArrays(display, active);
        VCall<bool>(display, 0x174, active, false, true, nullptr);
    }
    previous = texture;
    texture->SetDataLost(false);
}

bool __cdecl DisplayTextureOpenGL::Bind(unsigned int unit, bool keep, float anisotropy, TextureWrap wrapS_,
                                        TextureWrap wrapT_, TextureFilter minFilter_, TextureFilter magFilter_,
                                        TextureFilter mipFilter)
{
    if (apiTexture == 0xffffffff) return false;
    const auto oldMin = minFilter, oldMag = magFilter;
    const auto oldWrapS = wrapS, oldWrapT = wrapT;
    const float oldAnisotropy = this->anisotropy;
    if (flags & 2) {
        if (minFilter_ == 2)
            minFilter_ = static_cast<TextureFilter>(minFilter != GL_NEAREST_MIPMAP_NEAREST &&
                                                    minFilter != GL_NEAREST_MIPMAP_LINEAR);
        if (mipFilter == 2)
            mipFilter = static_cast<TextureFilter>(minFilter == GL_NEAREST_MIPMAP_LINEAR ||
                                                   minFilter == GL_LINEAR_MIPMAP_LINEAR);
        minFilter = Filter(minFilter_, true, mipFilter);
    } else if (minFilter_ != 2) {
        minFilter = Filter(minFilter_);
    }
    if (magFilter_ != 2) magFilter = Filter(magFilter_);
    wrapS = Wrap(wrapS_);
    wrapT = Wrap(wrapT_);
    if (anisotropy >= 0.0f) this->anisotropy = LimitAnisotropy(display, anisotropy);
    dirty = true;
    const bool result = Bind(unit);
    if (!keep) {
        minFilter = oldMin;
        magFilter = oldMag;
        wrapS = oldWrapS;
        wrapT = oldWrapT;
        this->anisotropy = oldAnisotropy;
        dirty = true;
    }
    return result;
}

bool __cdecl DisplayTextureOpenGL::Bind(unsigned int unit) const
{
    if (apiTexture == 0xffffffff) return false;
    if (unit >= maxTextureUnits) return false;
    if (!display && GL::ext.ActiveTexture) GL::ext.ActiveTexture(0x84C0 + unit);
    if (firstLevel == 0xffffffff) {
        if (display) VCall<void>(display, 0xa0, unit);
        return true;
    }
    UnbindRenderTexture(unit);
    if (display) GL::SetTextureTarget(display, unit, textureTarget);
    BindTexture(unit);
    if (dirty) {
        ApplySampler(*this, anisotropySupport, anisotropy);
        dirty = false;
    }
    return true;
}

void __cdecl DisplayTextureOpenGL::CopyMipToMip(DisplayTexture* from, int fromLevel, DisplayTexture* to,
                                                int toLevel)
{
    auto* source = static_cast<DisplayTextureOpenGL*>(from);
    auto* dest = static_cast<DisplayTextureOpenGL*>(to);
    if (!source || !dest || source->apiTexture == 0xffffffff || dest->apiTexture == 0xffffffff) return;
    const GLenum sourceTarget = source->textureTarget;
    const GLenum destTarget = dest->textureTarget;
    glBindTexture(sourceTarget, source->apiTexture);
    GLint compressed = 0;
    GLint storage = 0;
    Size size{};
    glGetTexLevelParameteriv(sourceTarget, fromLevel, 0x86A1, &compressed);
    glGetTexLevelParameteriv(sourceTarget, fromLevel, GL_TEXTURE_INTERNAL_FORMAT, &storage);
    glGetTexLevelParameteriv(sourceTarget, fromLevel, GL_TEXTURE_WIDTH, &size.w);
    glGetTexLevelParameteriv(sourceTarget, fromLevel, GL_TEXTURE_HEIGHT, &size.h);
    if (size.w <= 0 || size.h <= 0) return;
    if (!compressed) {
        void* const data = Alloc::New(static_cast<unsigned>(size.w * size.h * 4));
        if (!data) return;
        glGetTexImage(sourceTarget, fromLevel, kBgra, GL_UNSIGNED_BYTE, data);
        glBindTexture(destTarget, dest->apiTexture);
        glTexImage2D(destTarget, toLevel, storage, size.w, size.h, 0, kBgra, GL_UNSIGNED_BYTE, data);
        Alloc::Delete(data);
    } else {
        GLint bytes = 0;
        glGetTexLevelParameteriv(sourceTarget, fromLevel, 0x86A0, &bytes);
        if (bytes <= 0 || !GL::ext.GetCompressedTexImage || !GL::ext.CompressedTexImage2D) return;
        void* const data = Alloc::New(static_cast<unsigned>(bytes));
        if (!data) return;
        GL::ext.GetCompressedTexImage(sourceTarget, fromLevel, data);
        glBindTexture(destTarget, dest->apiTexture);
        GL::ext.CompressedTexImage2D(destTarget, toLevel, storage, size.w, size.h, 0, bytes, data);
        Alloc::Delete(data);
    }
    glBindTexture(destTarget, 0);
    if (static_cast<unsigned>(toLevel) < dest->firstLevel) dest->firstLevel = toLevel;
}

// 0xd190: ordinary instances own their images; an auto-mip texture only needs level zero.
DisplayTexture* __cdecl DisplayTextureOpenGL::CreateInstance() const
{
    auto* created = static_cast<DisplayTextureOpenGL*>(VCall<DisplayTexture*>(display, 0x98));
    if (!created) return nullptr;
    DisplayFormat format;
    format.Set(static_cast<DFormatId>(formatId));
    const RenderTextureConstruct target = construct ? *construct : RenderTextureConstruct{};
    if (!created->Create(this->size, format, dimension, mipLevels, static_cast<TextureAutoMip>(autoMip), depthLevels,
                         anisotropy, static_cast<TextureHint>(0), static_cast<TextureFilter>(0),
                         static_cast<TextureFilter>(0), static_cast<TextureFilter>(0), static_cast<TextureWrap>(2),
                         static_cast<TextureWrap>(2), target)) {
        delete created;
        return nullptr;
    }
    created->dirty = true;
    created->requestedAnisotropy = requestedAnisotropy;
    created->anisotropy = anisotropy;
    created->minFilter = minFilter;
    created->magFilter = magFilter;
    created->wrapS = wrapS;
    created->wrapT = wrapT;
    if (target.GetRenderType() != 0) return created;
    const unsigned levels = autoMip ? 1 : mipLevels;
    const unsigned faces = textureTarget == kTextureCubeMap ? 6 : 1;
    for (unsigned level = 0; level < levels; ++level) {
        for (unsigned face = 0; face < faces; ++face) {
            Bitmap* image = GetTextureBitmap(ImageTarget(textureTarget, face), level, format, DFORMAT_UNKNOWN);
            if (!image) continue;
            created->Load(level, format, *image, face);
            delete image;
        }
    }
    return created;
}

Bitmap* __thiscall DisplayTextureOpenGL::GetBitmap(unsigned int level, unsigned int face, DisplayFormat& format,
                                                DFormatId as) const
{
    if (firstLevel == 0xffffffff || level >= mipLevels || (depthLevels && face >= depthLevels)) return nullptr;
    if (construct && construct->GetRenderType() != 0) return nullptr;
    switch (dimension) {
    case 0: return GetTextureBitmap(GL_TEXTURE_2D, level, format, as);
    case 1: return face < 6 ? GetTextureBitmap(ImageTarget(kTextureCubeMap, face), level, format, as) : nullptr;
    case 3: return GetTextureBitmap(GL_TEXTURE_1D, level, format, as);
    default: return nullptr;
    }
}

Bitmap* __cdecl DisplayTextureOpenGL::GetTextureBitmap(int target, unsigned int level, DisplayFormat& format,
                                                       DFormatId as) const
{
    if (target == kTexture3D || apiTexture == 0xffffffff || level >= mipLevels) return nullptr;
    Size const size = MipSize(this->size, level);
    if (size.w <= 0 || size.h <= 0) return nullptr;
    glBindTexture(textureTarget, apiTexture);
    // 0xd37a: only an explicit ARGB request decompresses a DXT image.
    if ((flags & 1) && as != DFORMAT_DEFAULT) {
        if (!GL::ext.GetCompressedTexImage) return nullptr;
        GLint bytes = 0;
        glGetTexLevelParameteriv(target, level, 0x86A0, &bytes);
        if (bytes <= 0) return nullptr;
        auto* bitmap = new Bitmap;
        if (!bitmap) return nullptr;
        bitmap->Init(size, 0, Bitmap::UNSPECIFIED, nullptr, bytes);
        if (!bitmap->IsValid()) {
            delete bitmap;
            return nullptr;
        }
        GL::ext.GetCompressedTexImage(target, level, bitmap->GetPtr());
        format.Set(static_cast<DFormatId>(formatId));
        return bitmap;
    }
    if (as == DFORMAT_UNKNOWN) as = DFORMAT_DEFAULT;
    DisplayFormat local;
    local.Set(as);
    GLenum fmt = kBgra;
    GLenum type = GL_UNSIGNED_BYTE;
    Bitmap::Format bmpFormat = Bitmap::ARGB;
    switch (local.id) {
    case 3: bmpFormat = Bitmap::XRGB; break;
    case 4:
    case 5:
    case 6: fmt = kBgr; type = GL_UNSIGNED_BYTE; bmpFormat = Bitmap::RGB; break;
    case 8: fmt = GL_RGB; type = kUnsignedShort565; bmpFormat = Bitmap::RGB565; break;
    case 13: fmt = GL_LUMINANCE; type = GL_UNSIGNED_BYTE; bmpFormat = Bitmap::INDEX; break;
    default: break;
    }
    Bitmap* bitmap = new Bitmap(size, bmpFormat, nullptr);
    if (!bitmap || !bitmap->GetPtr()) {
        delete bitmap;
        return nullptr;
    }
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    glGetTexImage(target, level, fmt, type, bitmap->GetPtr());
    glPopClientAttrib();
    format.Set(as);
    return bitmap;
}

bool __cdecl DisplayTextureOpenGL::GetDataLost() const { return DisplayTexture::GetDataLost(); }

DFormatId __cdecl DisplayTextureOpenGL::GetJetFormat() const { return static_cast<DFormatId>(formatId); }

void __cdecl DisplayTextureOpenGL::CopySamplerAttributesFrom(DisplayTexture* from)
{
    auto* source = dynamic_cast<DisplayTextureOpenGL*>(from);
    if (!source) return;
    requestedAnisotropy = source->requestedAnisotropy;
    anisotropy = source->anisotropy;
    minFilter = source->minFilter;
    magFilter = source->magFilter;
    wrapS = source->wrapS;
    wrapT = source->wrapT;
    dirty = true;
}

void __cdecl DisplayTextureOpenGL::RefreshFromChangedSettings()
{
    anisotropy = LimitAnisotropy(display, requestedAnisotropy);
    if (anisotropy < 1.0f) anisotropy = 1.0f;
    if (apiTexture == 0xffffffff) return;
    glBindTexture(textureTarget, apiTexture);
    SetBasicState();
    glBindTexture(textureTarget, 0);
}

void* __cdecl DisplayTextureOpenGL::GetAPITexture() const
{
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(apiTexture));
}

PBufferContext* __cdecl DisplayTextureOpenGL::GetRenderContext() const
{
    return renderContext;
}

OpenGLFormat* __cdecl DisplayTextureOpenGL::CheckFormat(DisplayFormat&, void*&, int&, int&, int&, int, int)
{
    static OpenGLFormat fallback{1, 0, kRgba8, kBgra, GL_UNSIGNED_BYTE, DFORMAT_UNKNOWN, 0, 0};
    return &fallback;
}

}  // namespace Jet
