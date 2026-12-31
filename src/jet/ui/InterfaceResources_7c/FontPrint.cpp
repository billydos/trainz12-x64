#include "Font.h"
#include "Border.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>

namespace Jet {
namespace {

struct GlyphRun {
    Bitmap& dst;
    Rect clip;
    const FontColors* colors;
    unsigned position = 0;
    FastDynamicArray<unsigned> stack;

    void Draw(const Bitmap& cache, const Font::CharPar& glyph, Point at, int height) {
        // Tag indices count submitted glyphs, not bytes, line breaks or clipped prefixes.
        if (colors) {
            for (auto i = colors->First(); i != colors->End(); ++i) {
                const FontColor& tag = *i;
                if (tag.position != position) continue;
                if (tag.open) stack.Push(tag.color);
                else if (!stack.IsEmpty()) stack.Pop();
            }
        }
        ++position;

        const Rect src{glyph.pos.x, glyph.pos.y, glyph.abc.b, height};
        if (stack.IsEmpty()) {
            dst.Image(cache, at, src, 0, clip);
        } else {
            Bitmap tinted(cache, src);
            unsigned argb = stack[0];
            if (!(argb & 0xff000000u)) argb |= 0xff000000u;
            tinted.ColorFill({argb});
            dst.Image(tinted, at, {0, 0, tinted.width, tinted.height}, 0, clip);
        }
    }
};

} // namespace

void __cdecl Font::Printf(Bitmap& dst, const Rect& rect, const Rect& clip, const FontColors* colors,
                          Just just, const char* format, ...) const {
    va_list args;
    va_start(args, format);
    Print(dst, rect, clip, colors, just, 0, format, args);
    va_end(args);
}

void __cdecl Font::Print(Bitmap& dst, const Rect& rect, const Rect& clip, const FontColors* colors,
                         Just just, const char* text) const {
    Print(dst, rect, clip, colors, just, 0, text);
}

void __cdecl Font::Print(Bitmap& dst, const Rect& rect, const Rect& clip, const FontColors* colors,
                         Just just, const char* format, char* args) const {
    Print(dst, rect, clip, colors, just, 0, format, args);
}

void __cdecl Font::Print(Bitmap& dst, const Rect& rect, const Rect& clip, const FontColors* colors,
                         Just just, const char* text, int count) const {
    Print(dst, rect, clip, colors, just, 0, text, count);
}

// The flagged formatting and NUL-terminated overloads dispatch to the unflagged counted slot (+0x1c).
void __cdecl Font::Printf(Bitmap& dst, const Rect& rect, const Rect& clip, const FontColors* colors,
                          Just just, int flags, const char* format, ...) const {
    va_list args;
    va_start(args, format);
    Font::Print(dst, rect, clip, colors, just, flags, format, args);
    va_end(args);
}

void __cdecl Font::Print(Bitmap& dst, const Rect& rect, const Rect& clip, const FontColors* colors,
                         Just just, int, const char* format, char* args) const {
    char local[1024];
    va_list copy;
    va_copy(copy, args);
    const int size = std::vsnprintf(local, sizeof local, format, copy);
    va_end(copy);
    if (size < 0) return;

    // Keep the original stack buffer for normal strings without overrunning it on long output.
    std::unique_ptr<char[]> extended;
    char* text = local;
    if (static_cast<unsigned>(size) >= sizeof local) {
        extended.reset(new char[size + 1u]);
        text = extended.get();
        if (std::vsnprintf(text, size + 1u, format, args) < 0) return;
    }
    Print(dst, rect, clip, colors, just, text, static_cast<int>(std::strlen(text)));
}

void __cdecl Font::Print(Bitmap& dst, const Rect& rect, const Rect& clip, const FontColors* colors,
                         Just just, int, const char* text) const {
    if (text) Print(dst, rect, clip, colors, just, text, static_cast<int>(std::strlen(text)));
}

void __cdecl Font::Print(Bitmap& dst, const Rect& rect, const Rect& clip, const FontColors* colors,
                         Just just, int flags, const char* text, int count) const {
    if (!text || count <= 0) return;
    GlyphRun run{dst, Intersect(dst, clip), colors};
    if (run.clip.w <= 0 || run.clip.h <= 0) return;

    LineWidth local[100];
    LineWidth* lines = local;
    int lineCount = 100;
    CalcWidths(rect.w, flags, text, count, &lines, &lineCount);
    int y = AdjustPosForJust(rect, static_cast<Just>(just & 12), 0, height * lineCount).y;
    bool active = false;
    unsigned code = GetChar(flags, text);
    for (int i = 0; i < lineCount && code && count > 0 && y < run.clip.y + run.clip.h; ++i, y += height) {
        const bool above = y + height < run.clip.y;
        int x = above ? 0 : AdjustPosForJust(rect, static_cast<Just>(just & 3), lines[i].width, 0).x;
        const int end = x + lines[i].advance;
        bool started = false;
        while (code && code != '\n' && count > 0) {
            CharPar* glyph = nullptr;
            // Above the clip, only wrapping needs glyph metrics to find the next line.
            if ((!above || (flags & 2)) && !MeasureChar(code, glyph, active)) {
                code = 0;
                break;
            }
            code = GetChar(flags, text);
            --count;
            if (!glyph) continue;

            const int left = x + glyph->abc.a;
            const int right = left + glyph->abc.b;
            if (!above) {
                if (right > run.clip.x) started = true;
                if (started && left < run.clip.x + run.clip.w) run.Draw(*cache, *glyph, {left, y}, height);
            }
            x = right + glyph->abc.c;
            if (x >= end) break;
        }
        if (code == '\n' && count > 0) {
            code = GetChar(flags, text);
            --count;
        }
    }
    if (active) fx->EndCacheChars();
    if (lines != local && lines) Alloc::Delete(lines);
}

void __cdecl Font::Print(Bitmap& dst, const Rect& rect, const Rect& clip, const FontColors* colors,
                         Just just, unsigned code, int count) const {
    GlyphRun run{dst, Intersect(dst, clip), colors};
    // Unlike the text overload, the repeated-character path rejects only two empty dimensions.
    if (run.clip.w <= 0 && run.clip.h <= 0) return;
    CharPar* glyph;
    bool active = false;
    if (!MeasureChar(code, glyph, active) || !glyph) return;
    if (active) fx->EndCacheChars();

    Point pos = AdjustPosForJust(rect, just, GetW(code) * count, height);
    if (pos.y + height < run.clip.y || pos.y >= run.clip.y + run.clip.h) return;
    const ABC& abc = glyph->abc;
    const int advance = abc.a + abc.b + abc.c;
    if (pos.x < run.clip.x) {
        while (count && pos.x + abc.a + abc.b <= run.clip.x) {
            pos.x += advance;
            --count;
        }
    }
    while (count && pos.x + abc.a < run.clip.x + run.clip.w) {
        run.Draw(*cache, *glyph, {pos.x + abc.a, pos.y}, height);
        pos.x += advance;
        --count;
    }
}

} // namespace Jet
