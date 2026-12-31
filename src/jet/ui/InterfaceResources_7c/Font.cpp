#include "Font.h"

#include <climits>
#include <memory>
#include <new>

namespace Jet {

Bitmap* NewFontBitmap(Size size, Bitmap::Format format, unsigned char* pixels)
{
    std::unique_ptr<void, decltype(&Alloc::Delete)> memory(Alloc::New(sizeof(Bitmap)), &Alloc::Delete);
    Bitmap* bitmap = ::new (memory.get()) Bitmap(size, format, pixels);
    memory.release();
    return bitmap;
}

void DeleteFontBitmap(Bitmap* bitmap)
{
    if (!bitmap) return;
    bitmap->~Bitmap();
    Alloc::Delete(bitmap);
}

void FontFx::Add(FontFx* effect)
{
    if (next) next->Add(effect);
    else next = effect;
}

Font::Font() : fx(nullptr), borrowed(false), cursor{}, cache(nullptr), pages{}, height(0) {}

// The exported copies are shallow: no duplication of pages or AddReference on the effect chain.
Font::Font(const Font&) = default;
Font& Font::operator=(const Font&) = default;

Font::~Font()
{
    Done();
    for (FontFx* effect = fx; effect;) {
        FontFx* next = effect->GetNext();
        effect->Detach(this);
        effect->ReleaseReference();
        effect = next;
    }
    fx = nullptr;
}

void Font::AddFx(FontFx* effect)
{
    effect->AddReference();
    if (fx) fx->Add(effect);
    else fx = effect;
}

void Font::RemoveFx(FontFx* effect)
{
    FontFx* previous = nullptr;
    for (FontFx* current = fx; current; current = current->GetNext()) {
        if (current == effect) {
            if (previous) previous->next = current->GetNext();
            else fx = nullptr;  // Removing the root drops the chain, unlike removing a filter.
            effect->Detach(this);
            effect->ReleaseReference();
            return;
        }
        previous = current;
    }
}

bool Font::Init()
{
    if (!fx) return false;
    Done();
    height = fx->GetHeight();
    cache = fx->GetCacheBitmap();
    if (cache) {
        borrowed = true;
    } else {
        cache = NewFontBitmap({fx->GetMaxCharWidth() * 32, height});
        cache->Clear(0);
        borrowed = false;
    }
    cursor = {};
    if (fx->Attach(this)) return true;
    if (!borrowed) {
        DeleteFontBitmap(cache);
        cache = nullptr;
    }
    fx = nullptr;
    return false;
}

void Font::Done()
{
    for (CharPage*& page : pages) {
        if (!page) continue;
        for (CharPar* row : page->rows) {
            if (row) Alloc::Delete(row);
        }
        Alloc::Delete(page);
        page = nullptr;
    }
    if (!borrowed) {
        DeleteFontBitmap(cache);
        cache = nullptr;
    }
}

unsigned Font::GetMemorySize() const
{
    unsigned size = sizeof(Font);
    if (cache) size += cache->GetBytesPerPixel() * cache->height * cache->width;
    return size;
}

unsigned Font::GetChar(int flags, const char*& text) const
{
    unsigned ch = static_cast<unsigned char>(*text);
    if (ch) ++text;
    if (ch == '\\' && (flags & 1)) {
        ch = static_cast<unsigned char>(*text++);
        if (ch == 'n') ch = '\n';
    }
    return ch;
}

bool Font::GetParam(unsigned code, CharPar** glyph) const
{
    const unsigned lead = (code >> 8) & 0xff;
    // TS12's page calculation would index before the array for non-DBCS lead bytes.
    if (lead && lead < 0x7f) {
        *glyph = nullptr;
        return false;
    }
    CharPage*& page = pages[lead ? lead - 0x7f : 0];
    if (!page) page = ::new (Alloc::New(sizeof(CharPage))) CharPage{};
    CharPar*& row = page->rows[(code >> 4) & 15];
    if (!row) {
        row = ::new (Alloc::New(16 * sizeof(CharPar))) CharPar[16];
        for (int i = 0; i < 16; ++i) row[i].pos.x = INT_MAX;
    }
    *glyph = row + (code & 15);
    return (*glyph)->pos.x != INT_MAX;
}

bool Font::NewChar(unsigned code, CharPar* glyph) const
{
    if (!glyph || !fx->GetABC(glyph->abc, code)) return false;
    if (borrowed) {
        if (fx->GetCharPos(glyph->pos, code)) return true;
    } else {
        if (cursor.x + glyph->abc.b > cache->width) {
            cursor.x = 0;
            cursor.y += height;
            if (cursor.y + height > cache->height) {
                Bitmap* larger = NewFontBitmap({cache->width, cache->height + height});
                larger->Clear(0);
                larger->CopyImage(*cache, {0, 0}, 0);
                DeleteFontBitmap(cache);
                cache = larger;
                if (cursor.x + glyph->abc.b > cache->width) {
                    glyph->abc = {};
                    return false;
                }
            }
        }
        glyph->pos = cursor;
        if (fx->CacheChar(&glyph->abc, cache, cursor, code)) {
            cursor.x += glyph->abc.b;
            return true;
        }
    }
    // Keep the position: a failed rasterization is cached with zero advance.
    glyph->abc = {};
    return false;
}

bool Font::InitialCharset(unsigned first, unsigned last)
{
    bool active = false;
    for (unsigned code = first; code <= last; ++code) {
        CharPar* glyph;
        if (!MeasureChar(code, glyph, active)) return false;
        if (code == last) break;
    }
    if (active) fx->EndCacheChars();
    return true;
}

bool Font::InitialCharset(const char* text)
{
    bool active = false;
    for (; text && *text; ++text) {
        CharPar* glyph;
        if (!MeasureChar(static_cast<unsigned char>(*text), glyph, active)) return false;
    }
    if (active) fx->EndCacheChars();
    return true;
}

}  // namespace Jet
