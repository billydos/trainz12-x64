#include "Font.h"

#include <jet/KernelStandard.h>
#include <climits>
#include <cstring>

namespace Jet {

int __cdecl Font::GetH() const {
    return height;
}

int __cdecl Font::GetH(const char* text) const {
    return GetH(text, INT_MAX);
}

int __cdecl Font::GetH(const char* text, int count) const {
    if (!text || !*text || count <= 0) return 0;
    int result = height;
    for (; count > 1 && *text; ++text, --count) {
        if (*text == '\n' && text[1]) result += height;
    }
    return result;
}

bool Font::MeasureChar(unsigned code, CharPar*& glyph, bool& active) const {
    if (GetParam(code, &glyph)) return true;
    if (!active) {
        if (!fx->BeginCacheChars()) return false;
        active = true;
    }
    // Missing glyphs are skipped; only a failed cache begin aborts the measurement.
    if (!NewChar(code, glyph)) glyph = nullptr;
    return true;
}

int __cdecl Font::GetW(unsigned code) const {
    CharPar* glyph;
    bool active = false;
    if (!MeasureChar(code, glyph, active) || !glyph) return 0;
    if (active) fx->EndCacheChars();
    return glyph->abc.a + glyph->abc.b + glyph->abc.c;
}

int __cdecl Font::GetW(const char* text) const {
    return GetW(text, INT_MAX);
}

int __cdecl Font::GetW(const char* text, int count) const {
    int width, unused;
    Font::GetWH(0, text, count, width, unused);
    return width;
}

int __cdecl Font::GetW(const Rect& rect, Just just, const char* text) const {
    const int width = GetW(text);
    const Point pos = AdjustPosForJust(rect, static_cast<Just>(just & 3), width, 0);
    return pos.x - rect.x + width;
}

int __cdecl Font::GetW(const Rect& rect, Just just, const char* text, int count) const {
    const Point pos = AdjustPosForJust(rect, static_cast<Just>(just & 3), GetW(text), 0);
    const int width = GetW(text, count);
    return pos.x - rect.x + width;
}

void __cdecl Font::GetWH(const char* text, int count, int& w, int& h) const {
    GetWH(0, text, count, w, h);
}

void __cdecl Font::GetWH(int flags, const char* text, int count, int& w, int& h) const {
    w = h = 0;
    if (!text) return;

    int advance = 0, widest = 0, total = 0;
    bool active = false, newline = false;
    while (count > 0 && *text) {
        --count;
        const unsigned code = GetChar(flags, text);
        if (code == '\n') {
            total += height;
            newline = true;
            if (advance > widest) widest = advance;
            advance = 0;
        } else {
            CharPar* glyph;
            if (!MeasureChar(code, glyph, active)) return;
            if (glyph) {
                newline = false;
                advance += glyph->abc.a + glyph->abc.b + glyph->abc.c;
            }
            if (!code) break; // A trailing escape consumed the terminator.
        }
    }
    w = advance > widest ? advance : widest;
    h = newline ? total : total + height;
    if (active) fx->EndCacheChars();
}

int Font::GetH(int flags, const char* text, int count, int* width) const {
    if (!(flags & 2)) {
        int h;
        GetWH(flags, text, count, *width, h);
        return h;
    }
    LineWidth local[100];
    LineWidth* lines = local;
    int size = 100;
    CalcWidths(*width, flags, text, count, &lines, &size);
    const int result = height * size;
    *width = 0;
    for (int i = 0; i < size; ++i) {
        if (lines[i].width > *width) *width = lines[i].width;
    }
    if (lines != local && lines) Alloc::Delete(lines);
    return result;
}

int Font::GetH(int flags, const char* text, int count, int width) const {
    if (!(flags & 2)) {
        int h;
        GetWH(flags, text, count, width, h);
        return h;
    }
    LineWidth local[100];
    LineWidth* lines = local;
    int size = 100;
    CalcWidths(width, flags, text, count, &lines, &size);
    const int result = height * size;
    if (lines != local && lines) Alloc::Delete(lines);
    return result;
}

Point Font::AdjustPosForJust(const Rect& rect, Just just, int w, int h) const {
    Point pos{rect.x, rect.y};
    if ((just & 3) == 2) pos.x += rect.w - w;
    if ((just & 3) == 3) pos.x += (rect.w - w) / 2;
    if ((just & 12) == 8) pos.y += rect.h - h;
    if ((just & 12) == 12) pos.y += (rect.h - h) / 2;
    return pos;
}

unsigned Font::GetWordWidth(int limit, int flags, unsigned code, const char*& text, int& count,
                            int& advance, int& width, int& overflow, bool& split, bool& active) const {
    width = overflow = 0;
    split = false;
    const char* splitText = nullptr;
    unsigned splitCode = 0;
    int splitCount = 0, splitBearing = 0;
    int bearing = 0;
    bool first = true;
    while (code && count >= 0 && code != '\n' && (!(flags & 2) || code != ' ')) {
        CharPar* glyph;
        if (!MeasureChar(code, glyph, active)) return 0;
        if (glyph) {
            const int ink = glyph->abc.a + glyph->abc.b;
            // Include the previous right bearing only between glyphs on the same line.
            if (first || (!split && width + ink + bearing <= limit)) {
                width += ink + bearing;
                first = false;
            } else {
                overflow += ink;
                if (!split) {
                    split = true;
                    splitText = text;
                    splitCount = count;
                    splitCode = code;
                    splitBearing = bearing;
                } else {
                    overflow += bearing;
                }
            }
            bearing = glyph->abc.c;
        }
        code = GetChar(flags, text);
        --count;
    }
    if ((flags & 6) != 2) {
        width += overflow;
        overflow = 0;
        split = false;
    }
    if (split) {
        text = splitText;
        count = splitCount;
        advance = width + splitBearing;
        return splitCode;
    }
    advance = width + bearing;
    while (code == ' ' && count >= 0) {
        CharPar* glyph;
        if (!MeasureChar(code, glyph, active)) return 0;
        if (glyph) advance += glyph->abc.a + glyph->abc.b + glyph->abc.c;
        code = GetChar(flags, text);
        --count;
    }
    return code;
}

void Font::NewWidths(LineWidth** lines, int& capacity, bool& owned) const {
    static_assert(sizeof(LineWidth) == 8);
    const unsigned size = static_cast<unsigned>(capacity) + 10;
    const unsigned bytes = size > UINT_MAX / sizeof(LineWidth) ? UINT_MAX : size * sizeof(LineWidth);
    auto* next = static_cast<LineWidth*>(Alloc::New(bytes));
    if (capacity > 0) std::memcpy(next, *lines, capacity * sizeof(LineWidth));
    capacity = static_cast<int>(size);
    if (owned && *lines) Alloc::Delete(*lines);
    *lines = next;
    owned = true;
}

int Font::CalcWidths(int limit, int flags, const char* text, int count, LineWidth** lines, int* size) const {
    int capacity = *size;
    *size = 0;
    if (!*text) return 0;

    bool owned = false, active = false, split = false, pending = false;
    int widest = 0;
    LineWidth word{};
    unsigned code = GetChar(flags, text);
    --count;
    while ((code && count >= 0) || pending) {
        int overflow = 0;
        if (!pending) {
            code = GetWordWidth(limit, flags, code, text, count, word.advance, word.width, overflow, split, active);
        }
        LineWidth line = word;
        word = {};
        pending = false;
        if (!overflow && line.advance <= limit) {
            // With a truncated input, retrying a nonempty lookahead past count would never advance.
            while (code && code != '\n' && count >= 0) {
                const char* start = text;
                const int remaining = count;
                const bool wasSplit = split;
                const unsigned next = GetWordWidth(limit - line.advance, flags, code, text, count,
                                                   word.advance, word.width, overflow, split, active);
                if (!wasSplit && split && overflow + word.advance <= limit) {
                    // The whole word fits on a fresh line. Retry it there instead of splitting it.
                    text = start;
                    count = remaining;
                    break;
                }
                code = next;
                if (line.advance + word.width > limit) {
                    pending = true;
                    break;
                }
                line.width = line.advance + word.width;
                line.advance += word.advance;
            }
        }
        if (!pending && code == '\n') {
            code = GetChar(flags, text);
            --count;
        }
        if (code || line.advance > 0) {
            if (*size >= capacity) NewWidths(lines, capacity, owned);
            (*lines)[(*size)++] = line;
        }
        if (widest < line.width) widest = line.width;
    }
    if (active) fx->EndCacheChars();
    return widest;
}

} // namespace Jet
