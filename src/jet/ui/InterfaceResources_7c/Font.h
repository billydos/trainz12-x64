#pragma once

#include <jet/Bitmap.h>
#include <jet/Plugin.h>

namespace Jet {

Bitmap* NewFontBitmap(Size size, Bitmap::Format format = Bitmap::ARGB, unsigned char* pixels = nullptr);
void DeleteFontBitmap(Bitmap* bitmap);

enum Just : int { JustLeft = 1, JustRight = 2, JustCenter = 3, JustTop = 4, JustBottom = 8, JustMiddle = 12 };

struct FontColor {
    bool open;
    unsigned position, color;
};
using FontColors = FastDynamicArray<FontColor, 13, Less<FontColor, FontColor>>;
JET_LAYOUT32(sizeof(FontColor) == 12 && sizeof(FontColors::Chunk) == 0xa8);

inline bool ParseColor(String& tag, FontColor& entry)
{
    if (tag.Find('/', 0) != -1) {
        tag.Del(0, 1);
        return tag.Compare("color") == 0;
    }

    const int colon = tag.Find(':', 0);
    if (colon == -1) return false;
    // 0x100064bc takes the last eight bytes of the whole tag, not the text after ':'.
    String value(tag);
    if (value.Length() > 8) value.Del(0, value.Length() - 8);
    tag.Left(colon);
    if (tag.Compare("color") != 0) return false;
    entry.open = true;
    entry.color = Console::StringToHex(value, value.Length());
    return true;
}

class FontInformation {
public:
    FontInformation();
    FontInformation(const FontInformation&);
    FontInformation& operator=(const FontInformation&);
    ~FontInformation();
    void __cdecl ExtractTags(String& text);
    const FontColors* __cdecl GetColorList() const;

private:
    FontColors colors;
};
JET_LAYOUT32(sizeof(FontInformation) == 4);

class FontFx;

class Font {
public:
    enum Flags : int { Bold = 1, Underline = 2, Italic = 4, StrikeOut = 32 };
    struct ABC {
        int a, b, c;
    };
    struct CharPar {
        ABC abc;
        Point pos;
    };
    struct LineWidth {
        int advance, width;
    };

    JET_HEAP_OBJECT
    Font();
    Font(const Font&);
    Font& operator=(const Font&);
    virtual ~Font();
    void AddFx(FontFx* effect);
    void RemoveFx(FontFx* effect);
    unsigned GetMemorySize() const;
    virtual bool Init();
    virtual bool InitialCharset(unsigned first, unsigned last);
    virtual bool InitialCharset(const char* text);

    // MSVC puts each overload family in reverse declaration order.
    virtual void __cdecl Print(Bitmap&, const Rect&, const Rect&, const FontColors*, Just, unsigned, int) const;
    virtual void __cdecl Print(Bitmap&, const Rect&, const Rect&, const FontColors*, Just, const char*) const;
    virtual void __cdecl Print(Bitmap&, const Rect&, const Rect&, const FontColors*, Just, const char*, char*) const;
    virtual void __cdecl Print(Bitmap&, const Rect&, const Rect&, const FontColors*, Just, const char*, int) const;
    virtual void __cdecl Print(Bitmap&, const Rect&, const Rect&, const FontColors*, Just, int, const char*) const;
    virtual void __cdecl Print(Bitmap&, const Rect&, const Rect&, const FontColors*, Just, int, const char*, char*) const;
    virtual void __cdecl Print(Bitmap&, const Rect&, const Rect&, const FontColors*, Just, int, const char*, int) const;
    virtual void __cdecl Printf(Bitmap&, const Rect&, const Rect&, const FontColors*, Just, const char*, ...) const;
    virtual void __cdecl Printf(Bitmap&, const Rect&, const Rect&, const FontColors*, Just, int, const char*, ...) const;
    virtual void __cdecl GetWH(const char*, int, int&, int&) const;
    virtual void __cdecl GetWH(int, const char*, int, int&, int&) const;
    virtual int GetH(int, const char*, int, int) const;
    virtual int GetH(int, const char*, int, int*) const;
    int __cdecl GetH() const;
    int __cdecl GetH(const char*) const;
    int __cdecl GetH(const char*, int) const;
    virtual int __cdecl GetW(unsigned) const;
    virtual int __cdecl GetW(const char*) const;
    virtual int __cdecl GetW(const char*, int) const;
    virtual int __cdecl GetW(const Rect&, Just, const char*) const;
    virtual int __cdecl GetW(const Rect&, Just, const char*, int) const;

protected:
    void Done();
    unsigned GetChar(int flags, const char*& text) const;
    bool GetParam(unsigned code, CharPar** glyph) const;
    bool NewChar(unsigned code, CharPar* glyph) const;
    bool MeasureChar(unsigned code, CharPar*& glyph, bool& active) const;
    Point AdjustPosForJust(const Rect&, Just, int, int) const;
    unsigned GetWordWidth(int, int, unsigned, const char*&, int&, int&, int&, int&, bool&, bool&) const;
    void NewWidths(LineWidth**, int&, bool&) const;
    int CalcWidths(int, int, const char*, int, LineWidth**, int*) const;

    struct CharPage {
        CharPar* rows[16];
    };
    FontFx* fx;
    bool borrowed : 1;
    mutable Point cursor;
    mutable Bitmap* cache;
    mutable CharPage* pages[129];  // single-byte characters, then lead bytes 0x80..0xff
    int height;
};
JET_LAYOUT32(sizeof(Font) == 0x220 && sizeof(Font::CharPar) == 20 && sizeof(Font::LineWidth) == 8);

// The deleting destructor and DeleteThis are on PluginInstance's virtual ReferenceCount base.
class FontFx : public PluginInstance {
public:
    virtual bool Init(const char*) = 0;
    virtual void Add(FontFx* effect);
    virtual FontFx* GetNext() { return next; }
    virtual int GetHeight() = 0;
    virtual Bitmap* GetCacheBitmap() { return nullptr; }
    virtual bool GetCharPos(Point&, unsigned) { return false; }
    virtual int GetMaxCharWidth() { return 0; }
    virtual bool GetABC(Font::ABC&, unsigned) = 0;
    virtual bool CacheChar(Font::ABC*, Bitmap*, Point, unsigned) { return false; }
    virtual bool GetRawImage(Font::ABC*, const Bitmap**, Point&, unsigned) { return false; }
    virtual bool BeginCacheChars() { return true; }
    virtual void EndCacheChars() {}
    virtual bool Attach(Font*) { return true; }
    virtual void Detach(Font*) {}

protected:
    friend class Font;
    FontFx* next = nullptr;
};
JET_LAYOUT32(sizeof(FontFx) == 0x1c);

}  // namespace Jet
