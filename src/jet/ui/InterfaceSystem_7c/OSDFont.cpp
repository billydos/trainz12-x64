#include "OSD.h"
#include "OSDFontPlugin.h"

#include <jet/Render2DCore.h>
#include <jet/Texture.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <malloc.h>
#include <memory>

namespace Jet {
namespace {

constexpr int cellSize = 32;
constexpr int atlasSize = 16 * cellSize;
constexpr float texel = 1.0f / atlasSize;
static_assert(sizeof(SpriteVertex) == 24 && CHAR_MIN == -128);

// 0x333d7: the half-pixel subtraction rounds to float before FISTP uses the caller's rounding mode.
int PixelPosition(float position)
{
    const float biased = position - 0.5f;
#if defined(_M_IX86)
    int pixel;
    __asm {
        fld biased
        fistp pixel
    }
    return pixel;
#else
    return static_cast<int>(std::nearbyint(biased));
#endif
}

struct GlyphCoords {
    float u0, v0, u1, v1;
};

// 0x3364c: u is spilled before adding the width, but v stays on the x87 stack for the height.
GlyphCoords GlyphUV(unsigned ch, float bias, float width, float height)
{
    const float column = static_cast<float>(ch & 15) / 16.0f;
    const float row = static_cast<float>(ch >> 4) / 16.0f;
    float u0, v0, v1;
#if defined(_M_IX86)
    const float scale = texel;
    __asm {
        fld column
        fsub bias
        fstp u0
        fld row
        fsub bias
        fst v0
        fld height
        fmul scale
        faddp st(1), st
        fstp v1
    }
#else
    u0 = column - bias;
    const double v = static_cast<double>(row) - bias;
    v0 = static_cast<float>(v);
    v1 = static_cast<float>(v + static_cast<double>(height) * texel);
#endif
    return {u0, v0, u0 + width * texel, v1};
}

}  // namespace

OSDFont::OSDFont(RenderKernel* renderKernel, OSDSystem* owner, const FontInstance& source)
    : system(owner), font(source), kernel(renderKernel)
{
    Bitmap atlas({atlasSize, atlasSize}, Bitmap::ARGB, nullptr);
    atlas.Clear();
    height = static_cast<float>(source.GetH());
    for (int i = 0; i < 256; ++i) {
        const Rect cell{(i % 16) * cellSize, (i / 16) * cellSize, cellSize, cellSize};
        const unsigned code = static_cast<unsigned>(static_cast<char>(i));
        source.Print(atlas, cell, atlas, nullptr, Just{}, code, 1);
        widths[i] = static_cast<char>(source.GetW(code));
    }
    CreateFontTexture(atlas);
}

OSDFont::OSDFont(RenderKernel* renderKernel, OSDSystem* owner, const PString& fontName)
    : system(owner), name(fontName), kernel(renderKernel)
{
    auto release = [](OSDFontPlugin* plugin) { plugin->ReleaseReference(); };
    std::unique_ptr<OSDFontPlugin, decltype(release)> plugin(OSDFontPlugin::CreateInstance(fontName), release);
    if (plugin) {
        plugin->GetFontSizeData(height, widths);
        CreateFontTexture(*plugin->GetBitmap());
    }
}

OSDFont::~OSDFont()
{
    system->ReleaseFont(this);
    delete texture;
}

void __cdecl OSDFont::CreateFontTexture(const Bitmap& bitmap)
{
    Display* display = kernel->GetDisplay();
    texelOffset = display->TexelOffset() * texel;
    std::unique_ptr<DisplayTexture> created(VCall<DisplayTexture*>(display, 0x98));
    DisplayFormat format(DFORMAT_DEFAULT);
    const auto filter = static_cast<TextureFilter>(1);
    const auto wrap = static_cast<TextureWrap>(2);
    created->Create({bitmap.width, bitmap.height}, format, TextureDimension{}, 1, TextureAutoMip{}, 0, 1.0f,
                    TextureHint{}, filter, filter, filter, wrap, wrap, RenderTextureConstruct{});
    created->Load(0, format, bitmap, 0);
    texture = created.release();
}

bool OSDFont::operator==(const FontInstance& other) const
{
    return font ? font == other : name == other.GetName();
}

bool OSDFont::operator==(const PString& other) const { return name == other; }
float __cdecl OSDFont::GetHeight() const { return height; }
void __cdecl OSDFont::ResetColorList() const { colors.RemoveAll(); }

float __cdecl OSDFont::GetWidth(const char* text, unsigned length) const
{
    int widest = 0;
    unsigned line = 0;
    for (unsigned i = 0; text && i < length && text[i]; ++i) {
        const int ch = text[i];
        if (ch == '\n') {
            widest = std::max(widest, static_cast<int>(line));
            line = 0;
        } else if (ch == '\t') {
            line += cellSize + (line & (cellSize - 1));
        }
        // 0x33e58 sign-extends both bytes, even for controls. Keep the in-object prefix reads;
        // for 0x80..0xdb on Win32 use the atlas entry instead of reading before the object.
        constexpr int table = offsetof(OSDFont, widths);
        line += table + ch >= 0 ? reinterpret_cast<const char*>(this)[table + ch]
                                : widths[static_cast<unsigned char>(ch)];
    }
    widest = std::max(widest, static_cast<int>(line));
#if defined(_M_IX86)
    // Leave the exact integer in ST(0), including widths larger than 2^24.
    __asm fild widest
#else
    return static_cast<float>(widest);
#endif
}

Point __cdecl OSDFont::Render(const Point& pos, const char* text, const Color& first, const Color& last) const
{
    return Render(pos, text, INT_MAX, first, last, nullptr);
}

Point __cdecl OSDFont::Render(const Point& pos, const char* text, unsigned length, const Color& first,
                              const Color& last, const FontColors* tags) const
{
    const Vector2 start{static_cast<float>(pos.x), static_cast<float>(pos.y)};
    const Vector2 end = Render(start, text, length, first, last, tags);
    return {PixelPosition(end.x), PixelPosition(end.y)};
}

Vector2 __cdecl OSDFont::Render(const Vector2& pos, const char* text, unsigned length, const Color& first,
                                const Color& last, const FontColors* tags) const
{
    if (!length || !*text) return pos;
    Display* display = kernel->GetDisplay();
    const unsigned long top = Display::ConvertColor(first);
    const unsigned long bottom = Display::ConvertColor(last);
    Vector2 cursor = pos;

    if (length >= 256) length = static_cast<unsigned>(strnlen(text, length));
    if (length > UINT_MAX / (4 * sizeof(SpriteVertex))) throw std::bad_alloc();
    const unsigned vertexBytes = length * 4 * sizeof(SpriteVertex);
    const unsigned indexBytes = length * 6 * sizeof(unsigned short);
    using Block = std::unique_ptr<void, decltype(&Alloc::Delete)>;
    Block heapIndices(nullptr, Alloc::Delete), heapVertices(nullptr, Alloc::Delete);
    SpriteVertex* vertices;
    unsigned short* indices;
    if (length < 256) {
        vertices = static_cast<SpriteVertex*>(_alloca(vertexBytes));
        indices = static_cast<unsigned short*>(_alloca(indexBytes));
    } else {
        heapVertices.reset(Alloc::New(vertexBytes));
        heapIndices.reset(Alloc::New(indexBytes));
        vertices = static_cast<SpriteVertex*>(heapVertices.get());
        indices = static_cast<unsigned short*>(heapIndices.get());
    }

    unsigned vertexCount = 0, indexCount = 0;
    for (unsigned i = 0; i < length && text[i]; ++i) {
        const unsigned ch = static_cast<unsigned char>(text[i]);
        if (tags) {
            for (auto it = tags->First(); it != tags->End(); ++it) {
                const FontColor& tag = *it;
                if (tag.position != i) continue;
                if (tag.open) colors.Push(tag.color);
                else if (!colors.IsEmpty()) colors.Pop();
            }
        }
        if (ch == '\t') {
            cursor.x = static_cast<float>((static_cast<int>(cursor.x) & (cellSize - 1)) + cellSize);
        } else if (ch == '\n') {
            cursor.x = pos.x;
            cursor.y += height;
        } else if (ch == ' ') {
            cursor.x += widths[ch];
        } else {
            const float width = widths[ch];
            const float right = cursor.x + width, lower = cursor.y + height;
            const auto upperColor = colors.IsEmpty() ? top : colors[0];
            const auto lowerColor = colors.IsEmpty() ? bottom : colors[0];
            const auto uv = GlyphUV(ch, texelOffset, width, height);
            SpriteVertex* v = vertices + vertexCount;
            v[0] = {cursor.x, cursor.y, 0, upperColor, uv.u0, uv.v0};
            v[1] = {cursor.x, lower, 0, lowerColor, uv.u0, uv.v1};
            v[2] = {right, cursor.y, 0, upperColor, uv.u1, uv.v0};
            v[3] = {right, lower, 0, lowerColor, uv.u1, uv.v1};
            unsigned short* idx = indices + indexCount;
            idx[0] = static_cast<unsigned short>(vertexCount);
            idx[1] = idx[4] = static_cast<unsigned short>(vertexCount + 1);
            idx[2] = idx[3] = static_cast<unsigned short>(vertexCount + 2);
            idx[5] = static_cast<unsigned short>(vertexCount + 3);
            vertexCount += 4;
            indexCount += 6;
            cursor.x = right;
        }
    }
    if (vertexCount) {
        texture->Bind(0);
        const int declaration = display->GetDeclaration(0x13);  // PackedVertexPCT
        VCall<void>(display, 0xf0, declaration, 3, vertexCount / 2, vertices, vertexCount, indices, indexCount);
    }
    return cursor;
}

}  // namespace Jet
