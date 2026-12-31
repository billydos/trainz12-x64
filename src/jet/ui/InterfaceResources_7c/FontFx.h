#pragma once

#include "Font.h"

struct HDC__;
struct HFONT__;
struct HBITMAP__;

namespace Jet {

class FontFxBitmap : public FontFx {
public:
    FontFxBitmap();
    ~FontFxBitmap() override;
    bool Init(const char* args) override;
    void Add(FontFx* fx) override;
    int GetHeight() override;
    Bitmap* GetCacheBitmap() override;
    bool GetCharPos(Point& pos, unsigned ch) override;
    bool GetABC(Font::ABC& abc, unsigned ch) override;

    bool Load(const char* fileName);
    bool Load(const PString& fileName, const PString& basePath);
    bool Load(Bitmap& source);
    bool LoadDR(Bitmap& source);
    void Done();

private:
    Bitmap* cache = nullptr;  // +0x10, one vertical strip
    unsigned count = 0;
    int* widths = nullptr;
    int height = 0;
};
JET_LAYOUT32(sizeof(FontFxBitmap) == 0x2c);

class FontFxTT : public FontFx {
public:
    FontFxTT();
    ~FontFxTT() override;
    bool Init(const char* args) override;
    void Add(FontFx* fx) override;
    int GetHeight() override;
    int GetMaxCharWidth() override;
    bool GetABC(Font::ABC& abc, unsigned ch) override;
    bool CacheChar(Font::ABC* abc, Bitmap* dest, Point pos, unsigned ch) override;
    bool GetRawImage(Font::ABC* abc, const Bitmap** image, Point& pos, unsigned ch) override;
    bool BeginCacheChars() override;
    void EndCacheChars() override;

    bool Load(const char* face, int size, unsigned long color, Font::Flags flags);
    void Done();

private:
    HDC__* dc = nullptr;  // +0x10
    HFONT__* font = nullptr;
    HBITMAP__* dib = nullptr;
    Bitmap* glyph = nullptr;  // aliases the DIB pixels
    unsigned cachedChar;
    unsigned long color;
    int height;
    int maxWidth;
    bool fixedPitch = false;  // +0x30
};
JET_LAYOUT32(sizeof(FontFxTT) == 0x40);

} // namespace Jet
