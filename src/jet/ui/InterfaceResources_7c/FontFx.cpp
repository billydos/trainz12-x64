#include "FontFx.h"

#include <windows.h>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace Jet {
namespace {

using Widths = std::unique_ptr<int[], decltype(&Alloc::Delete)>;

Widths NewWidths(unsigned count)
{
    if (count > UINT_MAX / sizeof(int)) return Widths(nullptr, &Alloc::Delete);
    return Widths(static_cast<int*>(Alloc::New(count * sizeof(int))), &Alloc::Delete);
}

} // namespace

FontFxBitmap::FontFxBitmap() = default;
FontFxBitmap::~FontFxBitmap() { Done(); }
FontFxTT::FontFxTT() = default;
FontFxTT::~FontFxTT() { Done(); }

// Both providers terminate the effect chain (0x10005080). Bitmap setup is entirely in Load.
void FontFxBitmap::Add(FontFx*) {}
void FontFxTT::Add(FontFx*) {}
bool FontFxBitmap::Init(const char*) { return true; }

void FontFxBitmap::Done()
{
    if (widths) Alloc::Delete(widths);
    widths = nullptr;
    DeleteFontBitmap(cache);
    cache = nullptr;
    count = 0;
    height = 0;
}

bool FontFxBitmap::Load(const char* fileName)
{
    return Load(PString(fileName), PString());
}

bool FontFxBitmap::Load(const PString& fileName, const PString& basePath)
{
    Bitmap source;
    return source.Load(fileName, basePath, false) && Load(source);
}

// A single row uses full ARGB separators. Only a closing separator commits a character.
bool FontFxBitmap::LoadDR(Bitmap& source)
{
    const unsigned marker = source.Pixel({0, 0}).argb;
    const unsigned background = source.Pixel({1, 1}).argb;
    unsigned separators = 0;
    for (int x = 0; x < source.width; ++x)
        if (source.Pixel({x, 0}).argb == marker) ++separators;

    auto advances = NewWidths(separators);
    if (!advances && separators) return false;
    int start = 1, widest = 0, chars = 0;
    for (int x = 1; x < source.width; ++x) {
        if (source.Pixel({x, 0}).argb != marker) continue;
        const int width = x - start;
        advances[chars++] = width;
        if (width > widest) widest = width;
        start = x + 1;
    }
    const int h = source.height;
    if (static_cast<long long>(chars) * h > INT_MAX) return false;
    Bitmap* strip = NewFontBitmap({widest, chars * h}, source.GetFormat());
    if (!strip) return false;
    strip->Clear(background);
    start = 1;
    for (int i = 0; i < chars; ++i) {
        strip->Image(source, {0, i * h}, {start, 0, advances[i], h}, 0);
        start += advances[i] + 1;
    }
    Done();
    cache = strip;
    widths = advances.release();
    count = chars;
    height = h;
    return true;
}

bool FontFxBitmap::Load(Bitmap& source)
{
    const auto rgb = [&](int x, int y) { return source.Pixel({x, y}).argb & 0xffffffu; };
    const unsigned marker = rgb(0, 0);
    const unsigned background = rgb(1, 1);
    int stepX = 1, stepY = 1;
    // Bound the original unbounded horizontal search on malformed sheets.
    while (stepX < source.width && rgb(stepX, 1) != marker) ++stepX;
    if (stepX >= source.width && marker != 0xffffffu) return false;
    while (stepY < source.height && rgb(1, stepY) != marker) ++stepY;
    const int columns = source.width / stepX, rows = source.height / stepY;
    if (rows == 1) return LoadDR(source);

    const int w = stepX - 1, h = stepY - 1;
    if (static_cast<long long>(rows) * columns > INT_MAX) return false;
    const int chars = rows * columns;
    if (static_cast<long long>(chars) * h > INT_MAX) return false;
    auto advances = NewWidths(chars);
    if (!advances && chars) return false;
    Bitmap* strip = NewFontBitmap({w, chars * h}, source.GetFormat());
    if (!strip) return false;
    strip->Clear(background);
    int i = 0;
    for (int row = 0; row < rows; ++row) {
        const int y = row * stepY;
        for (int col = 0; col < columns; ++col) {
            const int x = col * stepX;
            // The marker run encodes the advance, not the width of the copied cell.
            int advance = 0;
            if (rgb(x, y) == marker) {
                do ++advance; while (advance < w && rgb(x + advance, y) == marker);
            }
            advances[i] = advance;
            strip->Image(source, {0, i * h}, {x + 1, y + 1, w, h}, 0);
            ++i;
        }
    }
    Done();
    cache = strip;
    widths = advances.release();
    count = chars;
    height = h;
    return true;
}

Bitmap* FontFxBitmap::GetCacheBitmap() { return cache; }
int FontFxBitmap::GetHeight() { return height; }

bool FontFxBitmap::GetCharPos(Point& pos, unsigned ch)
{
    if (ch >= count) return false;
    pos = {0, static_cast<int>(ch * height)};
    return true;
}

bool FontFxBitmap::GetABC(Font::ABC& abc, unsigned ch)
{
    if (ch >= count) return false;
    abc = {0, widths[ch], 0};
    return true;
}

void FontFxTT::Done()
{
    FontFxTT::EndCacheChars();
    if (font) DeleteObject(font);
    font = nullptr;
    if (dib) DeleteObject(dib);
    dib = nullptr;
    DeleteFontBitmap(glyph);
    glyph = nullptr;
}

bool FontFxTT::Init(const char* args)
{
    if (!args) return false;
    while (*args == ' ') ++args;
    const char* comma = std::strchr(args, ',');
    char face[260];
    if (!comma || comma == args || comma - args >= sizeof(face)) return false;
    std::memcpy(face, args, comma - args);
    face[comma - args] = '\0';

    char* end;
    const unsigned long size = std::strtoul(comma + 1, &end, 10);
    if (!size) return false;
    unsigned long tint = 0xffffffffu, flags = 0;
    while (*end == ' ' || *end == ',') ++end;
    if (*end) {
        tint = std::strtoul(end, &end, 16);
        while (*end == ' ' || *end == ',') ++end;
        if (*end) flags = std::strtoul(end, nullptr, 10);
    }
    return Load(face, static_cast<int>(size), tint, static_cast<Font::Flags>(flags));
}

bool FontFxTT::Load(const char* face, int size, unsigned long tint, Font::Flags flags)
{
    Done();
    cachedChar = 0x7fffffffu;
    const int logicalHeight = static_cast<int>(0u - size * 100u) / 72;
    font = CreateFontA(logicalHeight, 0, 0, 0, (flags & Font::Bold) ? FW_BOLD : FW_NORMAL,
                       (flags & Font::Italic) != 0, (flags & Font::Underline) != 0, (flags & Font::StrikeOut) != 0,
                       DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, PROOF_QUALITY, DEFAULT_PITCH, face);
    if (!font) return false;
    dc = CreateCompatibleDC(nullptr);
    if (!dc) return false;
    SelectObject(dc, font);
    TEXTMETRICA metrics;
    if (GetTextMetricsA(dc, &metrics)) {
        color = tint;
        height = metrics.tmHeight;
        maxWidth = metrics.tmMaxCharWidth;
        // TMPF_FIXED_PITCH is inverted. TS12 keeps this bit set across subsequent loads.
        if (!(metrics.tmPitchAndFamily & TMPF_FIXED_PITCH)) fixedPitch = true;
        if ((metrics.tmPitchAndFamily & TMPF_TRUETYPE) || fixedPitch) {
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = maxWidth;
            info.bmiHeader.biHeight = -height;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            void* pixels;
            dib = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
            if (dib) glyph = NewFontBitmap({maxWidth, height}, Bitmap::ARGB, static_cast<unsigned char*>(pixels));
        }
    }
    FontFxTT::EndCacheChars();
    return glyph != nullptr;
}

int FontFxTT::GetMaxCharWidth() { return maxWidth; }
int FontFxTT::GetHeight() { return height; }

bool FontFxTT::BeginCacheChars()
{
    if (dc) return true;
    dc = CreateCompatibleDC(nullptr);
    if (!dc) return false;
    SelectObject(dc, dib);
    SelectObject(dc, font);
    SetBkColor(dc, 0);
    SetTextColor(dc, 0xffffff);
    return true;
}

void FontFxTT::EndCacheChars()
{
    if (dc) DeleteDC(dc);
    dc = nullptr;
}

bool FontFxTT::GetABC(Font::ABC& abc, unsigned ch)
{
    if (fixedPitch) {
        abc = {0, maxWidth, 0};
        return true;
    }
    const bool temporary = !dc;
    if (temporary && !BeginCacheChars()) return false;
    static_assert(sizeof(Font::ABC) == sizeof(::ABC));
    const bool ok = GetCharABCWidthsA(dc, ch, ch, reinterpret_cast<LPABC>(&abc)) != 0;
    if (temporary) EndCacheChars();
    return ok;
}

bool FontFxTT::CacheChar(Font::ABC* abc, Bitmap* dest, Point pos, unsigned ch)
{
    if (!abc->b) return true;
    const bool temporary = !dc;
    if (temporary && !BeginCacheChars()) return false;
    const char bytes[] = {static_cast<char>(ch >> 8), static_cast<char>(ch), 0};
    const int start = bytes[0] ? 0 : 1;
    TextOutA(dc, -abc->a, 0, bytes + start, 2 - start);
    glyph->Colorize({(color & 0xff000000u) ? color : color | 0xff000000u});
    cachedChar = ch;
    if (dest != glyph) dest->Image(*glyph, pos, {0, 0, abc->b, height}, 0);
    if (temporary) EndCacheChars();
    return true;
}

bool FontFxTT::GetRawImage(Font::ABC* abc, const Bitmap** image, Point& pos, unsigned ch)
{
    pos = {0, 0};
    if (ch != cachedChar && !CacheChar(abc, glyph, pos, ch)) return false;
    *image = glyph;
    return true;
}

} // namespace Jet
