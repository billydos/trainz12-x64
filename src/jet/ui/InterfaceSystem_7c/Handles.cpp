#include "Handles.h"

#include <cstdarg>
#include <cstring>

namespace Jet::UI {

Image::Image() = default;
Image::Image(const Image&) = default;
Image::Image(const PString& value) : name(value) {}
Image::~Image() = default;
Image& Image::operator=(const Image&) = default;

// The legacy sub-rectangle constructor (0x23a50) leaves an empty image; Init() is a bare return (0x8c00).
Image::Image(const PString&, const Rect&) : Image() {}
void Image::Init() {}

Image& __cdecl Image::operator=(const PString& value)
{
    name = value;
    return *this;
}

int __cdecl Image::operator==(const Image& other) const { return resource == other.resource; }
int __cdecl Image::operator!=(const Image& other) const { return resource != other.resource; }
__cdecl Image::operator bool() const { return resource != nullptr; }
__cdecl Image::operator PString&() { return name; }
__cdecl Image::operator const PString&() const { return name; }
Image::operator const Size() const { return GetSize(); }

void __cdecl Image::Init(const ResourceDatabase* db)
{
    if (ResourceInstance::operator!=(name)) ResourceInstance::Init(db, name);
}

void __cdecl Image::Init(const ResourceDatabase* db, const PString& value)
{
    name = value;
    Init(db);
}

void __cdecl Image::Init(const ResourceDatabase* db, const PString& value, bool cache)
{
    name = value;
    if (ResourceInstance::operator!=(name)) ResourceInstance::Init(db, name, cache);
}

void __cdecl Image::InitDefault(const ResourceDatabase* db, const PString& value)
{
    if (ResourceInstance::operator!=(value)) ResourceInstance::Init(db, value, false);
}

void __cdecl Image::InitDefault(const Image& other) { BitmapBaseInstance::operator=(other); }
const PString& __cdecl Image::GetName() const { return name; }
const Rect __cdecl Image::GetRect() const { return GetArea(); }

const Size __cdecl Image::GetSize() const
{
    const Rect area = GetArea();
    return {area.w, area.h};
}

int __cdecl Image::GetPixel(const Point& point) { return static_cast<int>(GetBitmap()->Pixel(point).argb); }
int __cdecl Image::GetPixel(int x, int y) { return GetPixel({x, y}); }

void __cdecl Image::Draw(Bitmap& dest, const Rect& area, const Rect& clip) const
{
    Render(dest, area, clip);
}

void __cdecl Image::Draw(Bitmap& dest, const Rect& area, Just horizontal, Just vertical, const Rect& clip) const
{
    Render(dest, area, horizontal | vertical, clip);
}

Icon::Icon() = default;
Icon::Icon(const Icon&) = default;
Icon::Icon(const char* value) : name(value) {}
Icon::~Icon() = default;
Icon& Icon::operator=(const Icon&) = default;

Icon& __cdecl Icon::operator=(const PString& value)
{
    name = value;
    return *this;
}

int __cdecl Icon::operator==(const Icon& other) const { return resource == other.resource; }
int __cdecl Icon::operator!=(const Icon& other) const { return resource != other.resource; }
__cdecl Icon::operator bool() const { return resource != nullptr; }
__cdecl Icon::operator PString&() { return name; }
__cdecl Icon::operator const PString&() const { return name; }

void __cdecl Icon::Init(const ResourceDatabase* db)
{
    if (ResourceInstance::operator!=(name)) IconInstance::Init(db, name);
}

void __cdecl Icon::Init(const ResourceDatabase* db, const PString& value)
{
    name = value;
    Init(db);
}

void __cdecl Icon::Init(const ResourceDatabase* db, const PString& value, bool cache)
{
    name = value;
    if (ResourceInstance::operator!=(name)) IconInstance::Init(db, name, cache);
}

void __cdecl Icon::InitDefault(const ResourceDatabase* db, const PString& value)
{
    if (ResourceInstance::operator!=(value)) IconInstance::Init(db, value, false);
}

void __cdecl Icon::InitDefault(const Icon& other) { IconInstance::operator=(other); }
void __cdecl Icon::Reset() { ResourceInstance::Reset(); }
Size __cdecl Icon::GetAutoSize(const char* text, bool flags) const { return IconInstance::GetAutoSize(text, flags); }

int __cdecl Icon::GetAutoHeight(int flags, const char* text, int width) const
{
    return IconInstance::GetAutoHeight(flags, text, width);
}

int __cdecl Icon::GetW(const char* text) const { return GetW(text, static_cast<int>(std::strlen(text))); }
int __cdecl Icon::GetW(const char* text, int length) const { return IconInstance::GetW(text, length); }

int __cdecl Icon::GetW(const char* text, const Rect* area) const
{
    return GetW(text, static_cast<int>(std::strlen(text)), area);
}

int __cdecl Icon::GetW(const char* text, int length, const Rect* area) const
{
    return area ? IconInstance::GetW(*area, text, length) : GetW(text, length);
}

void __cdecl Icon::Render(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                          const char* text) const
{
    IconInstance::Render(dest, area, clip, colors, text);
}

void __cdecl Icon::Render(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                          const Point& offset, const char* text) const
{
    IconInstance::Render(dest, area, clip, colors, offset, text);
}

void __cdecl Icon::Render(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                          int flags, const char* text) const
{
    IconInstance::Render(dest, area, clip, colors, flags, text);
}

void __cdecl Icon::Render(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                          const Point& offset, int flags, const char* text) const
{
    IconInstance::Render(dest, area, clip, colors, offset, flags, text);
}

IFont::IFont() = default;
IFont::IFont(const IFont&) = default;
IFont::IFont(const PString& value) : name(value) {}
IFont::~IFont() = default;
IFont& IFont::operator=(const IFont&) = default;

IFont::IFont(const PString& face, unsigned long points, unsigned long color, Font::Flags flags)
{
    name.Setf("%s,%u,%x,%x.tga.font", face.Text(), static_cast<unsigned>(points), static_cast<unsigned>(color),
              static_cast<unsigned>(flags));
}

IFont& __cdecl IFont::operator=(const PString& value)
{
    name = value;
    return *this;
}

int __cdecl IFont::operator==(const IFont& other) const { return resource == other.resource; }
int __cdecl IFont::operator!=(const IFont& other) const { return resource != other.resource; }
__cdecl IFont::operator bool() const { return resource != nullptr; }
bool __cdecl IFont::operator!() const { return resource == nullptr; }
__cdecl IFont::operator PString&() { return name; }
__cdecl IFont::operator const PString&() const { return name; }

void __cdecl IFont::Init(const ResourceDatabase* db)
{
    if (ResourceInstance::operator!=(name)) ResourceInstance::Init(db, name);
}

void __cdecl IFont::Init(const ResourceDatabase* db, const PString& value)
{
    name = value;
    Init(db);
}

void __cdecl IFont::InitDefault(const ResourceDatabase* db, const PString& value)
{
    if (ResourceInstance::operator!=(value)) ResourceInstance::Init(db, value, false);
}

void __cdecl IFont::InitDefault(const IFont& other) { FontInstance::operator=(other); }
bool __cdecl IFont::IsAvailable() const { return resource != nullptr; }
const PString& __cdecl IFont::GetName() const { return name; }

PString __cdecl IFont::GetFaceName() const
{
    if (!name.node) return name;
    auto* cache = PString::Cache();
    int pos = cache->Find(name.node, ',', 0);
    if (pos == -1) pos = cache->Find(name.node, '.', 0);
    // Despite the method name, 0x4fb50 returns the suffix including the separator.
    if (pos == -1) return name;
    PString result;
    result.node = cache->Create(reinterpret_cast<const unsigned char*>(name.Text() + pos), name.Length() - pos);
    return result;
}

unsigned long __cdecl IFont::GetPoints() const { return FontInstance::GetPoints(); }
PackedColor __cdecl IFont::GetColor() const { return FontInstance::GetColor(); }
Font::Flags __cdecl IFont::GetFlags() const { return FontInstance::GetFlags(); }
int __cdecl IFont::GetH() const { return FontInstance::GetH(); }
int __cdecl IFont::GetW(unsigned ch) const { return FontInstance::GetW(ch); }
int __cdecl IFont::GetW(const char* text) const { return FontInstance::GetW(text); }
int __cdecl IFont::GetW(const char* text, int length) const { return FontInstance::GetW(text, length); }

static int LineLength(const IFont& font, const char* text, int length, int width, bool bounded)
{
    unsigned advance = 0;
    int count = 0, space = 0;
    while ((!bounded || count < length) && text[count] && text[count] != '\n') {
        advance += font.GetW(static_cast<unsigned char>(text[count]));
        if (static_cast<int>(advance) > width) break;
        if (text[count] == ' ') space = count;
        // Only the unbounded overload charges a second advance, this time with a sign-extended byte.
        if (!bounded) advance += font.GetW(static_cast<unsigned>(static_cast<signed char>(text[count])));
        ++count;
    }
    return space > 0 && text[count] && text[count] != '\n' ? space : count;
}

int __cdecl IFont::GetLine(const char* text, int width) const { return LineLength(*this, text, 0, width, false); }

int __cdecl IFont::GetLine(const char* text, int length, int width) const
{
    return LineLength(*this, text, length, width, true);
}

void __cdecl IFont::Print(Bitmap& dest, const Rect& area, const Rect& clip, Just just, const char* text) const
{
    Print(dest, area, clip, just, text, static_cast<int>(std::strlen(text)));
}

void __cdecl IFont::Print(Bitmap& dest, const Rect& area, const Rect& clip, Just just, const char* text, int length) const
{
    FontInstance::Print(dest, area, clip, nullptr, just, text, length);
}

void __cdecl IFont::Print(Bitmap& dest, const Rect& area, const Rect& clip, Just just, unsigned ch, int count) const
{
    FontInstance::Print(dest, area, clip, nullptr, just, ch, count);
}

void __cdecl IFont::Printf(Bitmap& dest, const Rect& area, const Rect& clip, Just just, const char* format, ...) const
{
    va_list args;
    va_start(args, format);
    FontInstance::Print(dest, area, clip, nullptr, just, format, args);
    va_end(args);
}

}  // namespace Jet::UI
