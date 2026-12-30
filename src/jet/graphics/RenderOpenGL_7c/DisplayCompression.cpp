// RenderOpenGL_7c: display format queries and driver-compressed texture export.
#include "DisplayTextureOpenGL.h"
#include "OpenGLExtensions.h"

#include <cstdint>

namespace Jet {

bool __cdecl Convert(const DisplayFormat& from, const DisplayFormat& to, void*& data, int& pitch, int& x, int& y,
                     int width, int height);

namespace GL {
namespace {

// 0x8590: the argument is a compression family, not a DisplayFormat id.
bool __cdecl SupportsCompression(const Display*, unsigned family)
{
    const auto supported = [](unsigned id) { return (formats[id].flags & 1) != 0; };
    switch (family) {
    case 0: return supported(10) && supported(11) && supported(12);
    case 1: return supported(10);
    case 5: return supported(25) && supported(26) && supported(27);
    case 7: return supported(23) && supported(24);
    case 8: return supported(28);
    default: return false;
    }
}

const DisplayFormat* __cdecl FallbackFormat(const Display*, const DisplayFormat& input)
{
    input.Classify();
    if (input.id >= 29 || (formats[input.id].flags & 1)) return nullptr;
    return &formats[input.id].convertTo;
}

void __cdecl SetupFormats(Display*, const Options* options)
{
    InitializeFormats(!options || options->Get("DisableOpenGLExtensions"));
}

// 0x25d0: SaveMipMap needs the driver's actual compressed block, not an estimated byte count.
bool __cdecl CompressBitmap(Display*, Bitmap*& output, const Bitmap& input, DFormatId target, DFormatId image)
{
    if (static_cast<unsigned>(target) >= 29 || static_cast<unsigned>(image) >= 29 ||
        formats[target].flags != 3 || !ext.GetCompressedTexImage || !input.IsValid() ||
        input.width <= 0 || input.height <= 0) return false;
    const auto& original = formats[image];
    const auto* source = original.flags & 1 ? &original : original.link;
    if (!source || source->flags != 1) return false;
    const DisplayFormat layout(image);
    const unsigned bytes = layout.depthBits ? sizeof(float) : layout.bits >> 3;
    const unsigned row = bytes * input.width;
    const unsigned stride = input.GetPitch() ? input.GetPitch() : row;
    if (!bytes || stride < row || std::uint64_t(stride) * (input.height - 1) + row > input.GetNumBytes()) return false;
    void* data = input.GetPtr();
    int pitch = stride / bytes;
    if (source != &original) {
        int x = 0, y = 0;
        if (!Convert(layout, original.convertTo, data, pitch, x, y, input.width, input.height)) return false;
    }

    GLuint name = 0;
    glGetError();
    glGenTextures(1, &name);
    if (glGetError() || !name) return false;
    glBindTexture(GL_TEXTURE_2D, name);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glPixelStorei(GL_UNPACK_ALIGNMENT, source == &original && !(stride % 4) ? 4 : 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, formats[target].internalFormat, input.width, input.height, 0,
                 source->format, source->type, data);
    glPopClientAttrib();
    GLint compressed = 0, size = 0;
    if (!glGetError()) glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, 0x86a1, &compressed);
    if (compressed) glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, 0x86a0, &size);
    Bitmap* result = nullptr;
    if (size > 0) {
        result = new Bitmap;
        if (result) {
            result->Init({input.width, input.height}, 0, Bitmap::UNSPECIFIED, nullptr, size);
            if (result->IsValid()) ext.GetCompressedTexImage(GL_TEXTURE_2D, 0, result->GetPtr());
        }
    }
    glDeleteTextures(1, &name);
    if (glGetError() || !result || !result->IsValid()) {
        delete result;
        return false;
    }
    output = result;
    return true;
}

}  // namespace

void InstallFormatSlots(void** table)
{
    table[0x20 / 4] = reinterpret_cast<void*>(&SupportsCompression);
    table[0x24 / 4] = reinterpret_cast<void*>(&FallbackFormat);
    table[0x148 / 4] = reinterpret_cast<void*>(&CompressBitmap);
    table[0x23c / 4] = reinterpret_cast<void*>(&SetupFormats);
}

}  // namespace GL
}  // namespace Jet
