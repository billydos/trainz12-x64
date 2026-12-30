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
#include <utility>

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
constexpr GLenum kDepthComponent16 = 0x81A5;
constexpr GLenum kDepthComponent24 = 0x81A6;
constexpr GLenum kDepthComponent32 = 0x81A7;
constexpr GLenum kRgba8 = 0x8058;
constexpr GLenum kRgb8 = 0x8051;
constexpr GLenum kRgba4 = 0x8056;
constexpr GLenum kTexture3D = 0x806F;
constexpr GLenum kMaxTextureUnits = 0x84E2;
constexpr GLenum kTextureCompressed = 0x86A1;
constexpr GLenum kRgb5 = 0x8050;
}  // namespace

namespace Jet {

bool __cdecl Convert(const DisplayFormat& from, const DisplayFormat& to, void*& data, int& pitch, int& x, int& y,
                     int width, int height);

class SharedContext : public ReferenceCount {
protected:
    SharedContext();
    ~SharedContext() override;
};

// 0x2e10, 0x42d0: the Jet state follows the RC, not the drawable.
struct WinPBufferContext final : ReferenceCount {
    JET_HEAP_OBJECT
    alignas(void*) unsigned char state[0x2c8];
    HGLRC rc;

    explicit WinPBufferContext(HGLRC handle) : rc(handle) { GL::ConstructState(state); }
    ~WinPBufferContext() override
    {
        wglDeleteContext(rc);
        GL::DestructState(state);
    }
};
JET_LAYOUT32(offsetof(WinPBufferContext, rc) == 0x2d0);

struct SharedContextWGL final : SharedContext {
    JET_HEAP_OBJECT
    mutable WinPBufferContext* context = nullptr;

    ~SharedContextWGL() override
    {
        if (context) context->ReleaseReference();
    }
};
JET_LAYOUT32(sizeof(SharedContextWGL) == 0xc);

SharedContext* __cdecl GL::CreateSharedContext(Display*) { return new SharedContextWGL; }

// 0x3660: sharing a drawable and sharing an RC across different drawables are independent.
struct PBufferContext final {
    JET_HEAP_OBJECT
    bool direct = false;
    WinPBufferContext* context = nullptr;
    HDC dc = nullptr;
    HANDLE buffer = nullptr;
    const SharedContextWGL* owner = nullptr;
    bool mip = false;
    bool cube = false;
    Size size{};
    unsigned refs = 1;
    int pixelFormat = 0;

    virtual ~PBufferContext()
    {
        if (dc) GL::ext.ReleasePbufferDC(buffer, dc);
        if (buffer) GL::ext.DestroyPbuffer(buffer);
        if (context) context->ReleaseReference();
        if (owner) owner->ReleaseReference();
    }
};
JET_LAYOUT32(sizeof(PBufferContext) == 0x2c);
JET_LAYOUT32(offsetof(PBufferContext, buffer) == 0x10);
JET_LAYOUT32(offsetof(PBufferContext, refs) == 0x24);

OpenGLFormat GL::formats[29];

// 0xa9f0: unsupported formats point at a native format and carry its Jet layout for Convert.
void GL::InitializeFormats(bool basicOnly)
{
    for (unsigned id = 0; id < 29; ++id) {
        int fallback = 2;
        if (id == 3) fallback = 4;
        if (id == 5 || id == 8 || id == 9 || id == 28) fallback = 6;
        if (id >= 17 && id <= 19) fallback = 13;
        formats[id].flags = 0;
        formats[id].link = &formats[fallback];
        formats[id].convertTo.Set(static_cast<DFormatId>(fallback));
    }
    const auto set = [](unsigned id, GLint internal, GLenum format, GLenum type = GL_UNSIGNED_BYTE, int block = 0) {
        auto& entry = formats[id];
        entry.flags = block ? 3 : 1;
        entry.internalFormat = internal;
        entry.format = format;
        entry.type = type;
        entry.blockBytes = block;
    };
    set(2, kRgba8, GL_RGBA);
    set(4, kRgb8, GL_RGBA);
    set(6, kRgb8, GL_RGB);
    set(13, GL_LUMINANCE, GL_LUMINANCE);
    set(14, GL_LUMINANCE, GL_LUMINANCE, GL_UNSIGNED_SHORT);
    set(15, GL_LUMINANCE_ALPHA, GL_LUMINANCE_ALPHA);
    set(16, GL_ALPHA, GL_ALPHA);
    if (basicOnly) return;
    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const bool gl12 = version && (version[0] > '1' || version[2] >= '2');
    if (gl12 || IsSupported("GL_EXT_bgra")) {
        set(1, kRgba8, kBgra);
        set(3, kRgb8, kBgra);
        set(5, kRgb8, kBgr);
    }
    if (gl12) {
        set(7, kRgba4, kBgra, kUnsignedShort4444Rev);
        set(9, kRgb5, kBgra, kUnsignedShort1555Rev);
    }
    if (IsSupported("GL_EXT_texture_compression_s3tc")) {
        set(10, kCompressedRgbaDxt1, kCompressedRgbaDxt1, GL_UNSIGNED_BYTE, 8);
        set(11, kCompressedRgbaDxt3, kCompressedRgbaDxt3, GL_UNSIGNED_BYTE, 16);
        set(12, kCompressedRgbaDxt5, kCompressedRgbaDxt5, GL_UNSIGNED_BYTE, 16);
    }
    if ((version && (version[0] > '1' || version[2] >= '4')) || IsSupported("GL_ARB_depth_texture")) {
        set(17, kDepthComponent16, GL_DEPTH_COMPONENT, GL_FLOAT);
        set(18, kDepthComponent24, GL_DEPTH_COMPONENT, GL_FLOAT);
        set(19, kDepthComponent32, GL_DEPTH_COMPONENT, GL_FLOAT);
    }
}

namespace {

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
    return area.x >= 0 && area.y >= 0 && area.w >= 0 && area.h >= 0 &&
           area.w <= extent.w - area.x && area.h <= extent.h - area.y;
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

int PixelPitch(const Bitmap& bitmap, const DisplayFormat& format)
{
    if (format.id >= 29 || bitmap.width <= 0 || bitmap.height <= 0) return 0;
    if (GL::formats[format.id].flags & 2) {
        const unsigned blocks = ((bitmap.width + 3) / 4) * ((bitmap.height + 3) / 4);
        return blocks * GL::formats[format.id].blockBytes == bitmap.GetNumBytes() ? bitmap.width : 0;
    }
    const unsigned bytes = format.depthBits ? sizeof(float) : format.bits >> 3;
    const unsigned row = bytes * bitmap.width;
    const unsigned stride = bitmap.GetPitch() ? bitmap.GetPitch() : row;
    if (!bytes || stride < row || std::uint64_t(stride) * (bitmap.height - 1) + row > bitmap.GetNumBytes()) return 0;
    return stride / bytes;
}

void SetUnpack(int pitch, unsigned stride)
{
    glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch);
    glPixelStorei(GL_UNPACK_ALIGNMENT, !stride || stride % 4 ? 1 : 4);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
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
        if (!GL::formats[2].flags) GL::InitializeFormats(false);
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

// 0x7730 is a bare return. CreateInstance itself copies the sampler and ordinary images.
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
        GetWinInterface()->DestroyPBuffer(renderContext);
    }
    for (unsigned unit = 0; bound && unit < maxTextureUnits && bindCount; ++unit) {
        if (bound[unit] == this) {
            bound[unit] = nullptr;
            --bindCount;
        }
    }
    if (apiTexture != 0xffffffff) glDeleteTextures(1, &apiTexture);
    apiTexture = firstLevel = 0xffffffff;
    mipLevels = 0;
    memorySize = 0;
    state = 0;
}

bool __cdecl DisplayTextureOpenGL::Create(const Size& size, const DisplayFormat& format, TextureDimension dimension_,
                                          unsigned int mips, TextureAutoMip autoMip_, unsigned int depth,
                                          float anisotropy, TextureHint hint, TextureFilter minFilter_,
                                          TextureFilter magFilter_, TextureFilter mipFilter, TextureWrap wrapS_,
                                          TextureWrap wrapT_, const RenderTextureConstruct& construct)
{
    Destroy();
    if (this->construct && this->construct != &construct) {
        this->construct->~RenderTextureConstruct();
        Alloc::Delete(this->construct);
        this->construct = nullptr;
    }
    static constexpr GLenum targets[] = {GL_TEXTURE_2D, kTextureCubeMap, kTexture3D, GL_TEXTURE_1D};
    textureTarget = static_cast<unsigned>(dimension_) < 4 ? targets[dimension_] : 0;
    state = 2;
    const bool renderTarget = construct.GetRenderType() != 0;
    if (!textureTarget || textureTarget == kTexture3D || (renderTarget && textureTarget == GL_TEXTURE_1D) ||
        (textureTarget == kTextureCubeMap && display && !GL::Field<bool>(display, 0xf57))) return false;
    if (size.w <= 0 || size.h <= 0 || (size.w & (size.w - 1)) || (size.h & (size.h - 1))) return false;
    format.Classify();
    formatId = format.id;
    if (formatId >= 29) return false;
    const auto& entry = GL::formats[formatId];
    const auto& mapped = entry.flags & 1 ? entry : *entry.link;
    internalFormat = mapped.internalFormat;
    flag68 = !format.depthBits;
    const unsigned pixels = static_cast<unsigned>(size.w) * size.h;
    memorySize = mapped.blockBytes ? pixels * mapped.blockBytes / 16 : pixels * ((format.bits + 7) >> 3);
    this->size = size;
    dimension = dimension_;
    depthLevels = depth;
    const bool mipmapped = hint != 1 && mips > 1;
    mipLevels = mipmapped ? mips : 1;
    flags = static_cast<unsigned char>((flags & ~3) | (mapped.blockBytes ? 1 : 0) | (mipmapped ? 2 : 0));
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
    if (renderTarget) {
        if (!this->construct) {
            void* const memory = Alloc::New(sizeof(RenderTextureConstruct));
            if (!memory) {
                Destroy();
                state = 2;
                return false;
            }
            this->construct = ::new (memory) RenderTextureConstruct(construct);
        }
        if ((construct.GetUseMainContext() || construct.GetCreateContext()) && !CreateRenderContext()) {
            Destroy();
            state = 2;
            return false;
        }
        glBindTexture(textureTarget, id);
        const unsigned faces = textureTarget == kTextureCubeMap ? depth : 1;
        for (unsigned face = 0; face < faces && face < 6; ++face)
            glTexImage2D(ImageTarget(textureTarget, face), 0, internalFormat, size.w, size.h, 0, mapped.format,
                         mapped.type, nullptr);
        SetBasicState();
        firstLevel = 0;
    } else if (textureTarget == GL_TEXTURE_2D && mipmapped && !autoMip_) {
        glBindTexture(textureTarget, id);
        glTexImage2D(textureTarget, 0, internalFormat, size.w, size.h, 0, flag68 ? GL_RGBA : GL_DEPTH_COMPONENT,
                     GL_UNSIGNED_BYTE, nullptr);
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
    void* data = bitmap.GetPtr();
    int pitch = PixelPitch(bitmap, format), x = 0, y = 0;
    if (!pitch) return false;
    const auto* mapped = CheckFormat(format, data, pitch, x, y, bitmap.width, bitmap.height);
    if (!mapped) return false;
    glBindTexture(textureTarget, apiTexture);
    glGetError();
    if (dirty) {
        SetBasicState();
        dirty = false;
    }
    if (mapped->blockBytes) {
        if (target == GL_TEXTURE_1D) {
            using CompressedImage1D = void(APIENTRY*)(GLenum, GLint, GLenum, GLsizei, GLint, GLsizei, const void*);
            const auto upload = reinterpret_cast<CompressedImage1D>(wglGetProcAddress("glCompressedTexImage1DARB"));
            if (!upload) return false;
            upload(target, level, mapped->format, bitmap.width, 0, bitmap.GetNumBytes(), data);
        } else {
            if (!GL::ext.CompressedTexImage2D) return false;
            GL::ext.CompressedTexImage2D(target, level, mapped->format, bitmap.width, bitmap.height, 0,
                                          bitmap.GetNumBytes(), data);
        }
    } else if (target == GL_TEXTURE_1D) {
        glTexImage1D(target, level, internalFormat, bitmap.width, 0, mapped->format, mapped->type, data);
    } else {
        glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
        SetUnpack(pitch, data == bitmap.GetPtr() ? bitmap.GetPitch() : 0);
        glTexImage2D(target, level, internalFormat, bitmap.width, bitmap.height, 0, mapped->format, mapped->type, data);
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
    if (area.w > bitmap.width || area.h > bitmap.height) return false;
    format.Classify();
    void* data = bitmap.GetPtr();
    int pitch = PixelPitch(bitmap, format), x = area.x, y = area.y;
    if (!pitch) return false;
    const auto* mapped = CheckFormat(format, data, pitch, x, y, area.w, area.h);
    if (!mapped || mapped->blockBytes) return false;
    glBindTexture(textureTarget, apiTexture);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    SetUnpack(pitch, data == bitmap.GetPtr() ? bitmap.GetPitch() : 0);
    if (target == GL_TEXTURE_1D)
        glTexSubImage1D(target, level, x, area.w, mapped->format, mapped->type, data);
    else
        glTexSubImage2D(target, level, x, y, area.w, area.h, mapped->format, mapped->type, data);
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

bool __cdecl GL::PBufferLost(DisplayInterfaceWGL*, const PBufferContext* context)
{
    int lost = 0;
    return context && ext.QueryPbuffer(context->buffer, 0x2036, &lost) && lost != 0;
}

void __cdecl GL::DestroyPBuffer(DisplayInterfaceWGL* iface, PBufferContext*& context)
{
    if (!--context->refs) {
        if (iface->pbuffer == context) iface->pbuffer = nullptr;
        delete context;
    }
    context = nullptr;
}

PBufferContext* __cdecl GL::CreatePBuffer(DisplayInterfaceWGL* iface, const Size& size, bool colour, bool depth,
                                        bool cube, bool mip, bool main, bool shared, const SharedContext* owner)
{
    if (!ext.ChoosePixelFormatARB || !ext.CreatePbuffer || !ext.GetPbufferDC || !ext.ReleasePbufferDC ||
        !ext.DestroyPbuffer || !ext.QueryPbuffer) return nullptr;
    auto* cached = shared && !main ? static_cast<PBufferContext*>(iface->pbuffer) : nullptr;
    Size extent = size;
    if (cached) {
        if (size.w <= cached->size.w && size.h <= cached->size.h && !PBufferLost(iface, cached)) {
            ++cached->refs;
            return cached;
        }
        if (extent.w < cached->size.w) extent.w = cached->size.w;
        if (extent.h < cached->size.h) extent.h = cached->size.h;
    }
    const HDC windowDC = iface->DeviceContext();
    const bool direct = !shared && (iface->stateFlags & 4) && (colour || (iface->stateFlags & 8)) &&
                        ext.BindTexImage && ext.ReleaseTexImage && (!cube || ext.SetPbufferAttrib);
    int attributes[12]{0x202d, 1, 0x2010, 1}; // DRAW_TO_PBUFFER, SUPPORT_OPENGL
    int n = 4;
    if (colour) {
        attributes[n++] = 0x2013;
        attributes[n++] = 0x202b;
    }
    if (direct) {
        attributes[n++] = colour ? 0x2071 : 0x20a3; // BIND_TO_TEXTURE_RGBA / DEPTH_NV
        attributes[n++] = 1;
    }
    if (depth || (shared && !main)) {
        attributes[n++] = 0x2022;
        attributes[n++] = 24;
    }
    int choices[256];
    UINT count = 0;
    if (!ext.ChoosePixelFormatARB(windowDC, attributes, nullptr, 256, choices, &count) || !count) return nullptr;
    int format = choices[0];
    if (main) {
        format = iface->PixelFormat();
        unsigned i = 0;
        while (i < count && choices[i] != format) ++i;
        if (i == count) return nullptr;
    }
    const int props[]{colour ? 0x2072 : 0x20a5, colour ? 0x2076 : 0x20a6,
                      0x2073, cube ? 0x2078 : 0x207a, 0x2074, mip, 0};
    auto* ctx = new PBufferContext;
    ctx->pixelFormat = format;
    ctx->direct = direct;
    ctx->cube = cube;
    ctx->mip = mip;
    ctx->buffer = ext.CreatePbuffer(windowDC, format, extent.w, extent.h, direct ? props : props + 6);
    if (ctx->buffer) ctx->dc = ext.GetPbufferDC(ctx->buffer);
    if (!ctx->dc || !ext.QueryPbuffer(ctx->buffer, 0x2034, &ctx->size.w) ||
        !ext.QueryPbuffer(ctx->buffer, 0x2035, &ctx->size.h)) {
        delete ctx;
        return nullptr;
    }
    if (!main) {
        if (owner && !shared) {
            ctx->owner = static_cast<const SharedContextWGL*>(owner);
            owner->AddReference();
            ctx->context = ctx->owner->context;
            if (ctx->context) ctx->context->AddReference();
        }
        if (!ctx->context) {
            const HGLRC rc = wglCreateContext(ctx->dc);
            const HGLRC source = iface->sharedContext ? iface->sharedContext : iface->RenderContext();
            if (!rc || !wglShareLists(source, rc)) {
                if (rc) wglDeleteContext(rc);
                delete ctx;
                return nullptr;
            }
            ctx->context = new WinPBufferContext(rc);
            if (ctx->owner) {
                ctx->owner->context = ctx->context;
                ctx->context->AddReference();
            }
        }
    }
    if (cached) {
        // All existing textures keep the same PBufferData address when the pool grows.
        if (iface->activeDC == cached->dc) iface->owner->SetRenderTarget(nullptr, 0);
        std::swap(ctx->buffer, cached->buffer);
        std::swap(ctx->dc, cached->dc);
        std::swap(ctx->context, cached->context);
        cached->size = ctx->size;
        cached->pixelFormat = format;
        cached->cube = cube;
        cached->mip = mip;
        ++cached->refs;
        delete ctx;
        return cached;
    }
    if (shared && !main) iface->pbuffer = ctx;
    return ctx;
}

bool __cdecl DisplayTextureOpenGL::CreateRenderContext()
{
    if (!display || !construct || !mipLevels) return false;
    auto* iface = GetWinInterface();
    if (!iface) return false;
    if (renderContext) {
        if (!iface->PBufferLost(renderContext)) return true;
        SetDataLost(true);
        if (GL::Field<void*>(display, 0xf38) == this) display->SetRenderTarget(nullptr, 0);
        ReleaseImage();
        iface->DestroyPBuffer(renderContext);
    }
    const auto type = construct->GetRenderType();
    renderContext = iface->CreatePBuffer(size, type != 2, type != 1, dimension == 1, autoMip != 0,
                                        construct->GetUseMainContext(), construct->GetSharedPBuffer(),
                                        construct->GetSharedContext());
    return renderContext != nullptr;
}

void __cdecl GL::CopyRenderTarget(Display* display)
{
    auto* texture = Field<DisplayTextureOpenGL*>(display, 0xf38);
    if (texture && !texture->renderContext->direct) texture->SubloadFromFrame(0, {}, {}, 0);
}

void __cdecl DisplayTextureOpenGL::SetRenderTarget(Display* display, DisplayTextureOpenGL* texture, unsigned face)
{
    auto& previous = GL::Field<DisplayTextureOpenGL*>(display, 0xf38);
    auto& active = GL::Field<void*>(display, 0x54);
    void* const primary = GL::Field<void*>(display, 0xf68);
    auto* iface = GL::Field<DisplayInterfaceWGL*>(display, 0xf00);
    if (previous) {
        const auto* old = previous->renderContext;
        if (!old->direct && !iface->PBufferLost(old)) {
            const auto& size = previous->size;
            previous->SubloadFromFrame(0, {0, 0}, {0, 0, size.w, size.h}, previous->construct->GetActiveDepthLevel());
        }
        if (!texture) {
            if (iface->MakeCurrent()) {
                previous = nullptr;
                active = primary;
            }
            return;
        }
    }
    if (!texture || !texture->renderContext || !ImageTarget(texture->textureTarget, face) ||
        !texture->CreateRenderContext()) return;
    auto* ctx = texture->renderContext;
    texture->ReleaseImage();
    HGLRC rc = ctx->context ? ctx->context->rc : iface->RenderContext();
    if (!wglMakeCurrent(ctx->dc, rc)) return;
    iface->activeDC = ctx->dc;
    iface->activeRC = rc;
    texture->construct->SetActiveDepthLevel(face);
    if (ctx->direct && texture->textureTarget == kTextureCubeMap) {
        const int props[]{0x207c, 0x207d + static_cast<int>(face), 0};
        GL::ext.SetPbufferAttrib(ctx->buffer, props);
    }
    active = ctx->context ? ctx->context->state : primary;
    if (ctx->context && !GL::Field<void*>(active, 0x2ac)) {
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
    return !renderContext || !renderContext->direct || bound61;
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
    glGetTexLevelParameteriv(sourceTarget, fromLevel, kTextureCompressed, &compressed);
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
    created->CopySamplerAttributesFrom(const_cast<DisplayTextureOpenGL*>(this));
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
    glBindTexture(textureTarget, apiTexture);
    // Load defines the actual level from the bitmap, which can differ from the requested size.
    Size size{};
    glGetTexLevelParameteriv(target, level, GL_TEXTURE_WIDTH, &size.w);
    glGetTexLevelParameteriv(target, level, GL_TEXTURE_HEIGHT, &size.h);
    if (size.w <= 0 || size.h <= 0) return nullptr;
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
    if (!flag68 && as == DFORMAT_UNKNOWN) as = static_cast<DFormatId>(formatId);
    if (static_cast<unsigned>(as) >= 29 || GL::formats[as].flags != 1) as = DFORMAT_DEFAULT;
    const auto& mapped = GL::formats[as];
    const GLenum fmt = as == DFORMAT_DEFAULT ? kBgra : mapped.format;
    const GLenum type = as == DFORMAT_DEFAULT ? GL_UNSIGNED_BYTE : mapped.type;
    Bitmap::Format bmpFormat = Bitmap::UNSPECIFIED;
    switch (as) {
    case DFORMAT_DEFAULT: bmpFormat = Bitmap::ARGB; break;
    case 3: bmpFormat = Bitmap::XRGB; break;
    case 5: bmpFormat = Bitmap::RGB; break;
    }
    Bitmap* bitmap = nullptr;
    if (bmpFormat == Bitmap::UNSPECIFIED) {
        const DisplayFormat layout(as);
        const int pitch = size.w * (type == GL_FLOAT ? 4 : layout.bits / 8);
        bitmap = new Bitmap;
        if (bitmap) bitmap->Init(size, pitch, bmpFormat, nullptr, pitch * size.h);
    } else {
        bitmap = new Bitmap(size, bmpFormat, nullptr);
    }
    if (!bitmap || !bitmap->GetPtr()) {
        delete bitmap;
        return nullptr;
    }
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glPixelStorei(GL_PACK_ALIGNMENT, bmpFormat == Bitmap::UNSPECIFIED ? 1 : 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    glGetTexImage(target, level, fmt, type, bitmap->GetPtr());
    glPopClientAttrib();
    format.Set(as);
    return bitmap;
}

bool __cdecl DisplayTextureOpenGL::GetDataLost() const
{
    if (DisplayTexture::GetDataLost()) return true;
    if (dimension == 1 || !renderContext || !GetWinInterface()->PBufferLost(renderContext)) return false;
    const_cast<DisplayTextureOpenGL*>(this)->SetDataLost(true);
    return true;
}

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

OpenGLFormat* __cdecl DisplayTextureOpenGL::CheckFormat(DisplayFormat& format, void*& data, int& pitch, int& x,
                                                       int& y, int width, int height)
{
    format.Classify();
    if (format.id >= 29) return nullptr;
    auto& entry = GL::formats[format.id];
    if (entry.flags & 1) return &entry;
    if (!data || !Convert(format, entry.convertTo, data, pitch, x, y, width, height)) return nullptr;
    return entry.link;
}

}  // namespace Jet
