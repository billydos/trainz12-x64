#pragma once

#include "../InterfaceResources_7c/FontResource.h"
#include "../InterfaceResources_7c/Icon.h"

namespace Jet::UI {

// The requested name is separate from the bound instance: InitDefault changes only the latter.
class Image : private BitmapBaseInstance {
public:
    Image();
    Image(const Image&);
    Image(const PString&);
    Image(const PString&, const Rect&);
    ~Image();
    Image& operator=(const Image&);
    Image& __cdecl operator=(const PString&);
    int __cdecl operator==(const Image&) const;
    int __cdecl operator!=(const Image&) const;
    __cdecl operator bool() const;
    bool operator!() const { return !static_cast<bool>(*this); }
    __cdecl operator PString&();
    __cdecl operator const PString&() const;
    operator const Size() const;

    void Init();
    void __cdecl Init(const ResourceDatabase* db);
    void __cdecl Init(const ResourceDatabase* db, const PString& name);
    void __cdecl Init(const ResourceDatabase* db, const PString& name, bool cache);
    void __cdecl InitDefault(const ResourceDatabase* db, const PString& name);
    void __cdecl InitDefault(const Image&);
    const PString& __cdecl GetName() const;
    const Rect __cdecl GetRect() const;
    const Size __cdecl GetSize() const;
    int __cdecl GetPixel(const Point& point);
    int __cdecl GetPixel(int x, int y);
    void __cdecl Draw(Bitmap&, const Rect& area, const Rect& clip) const;
    void __cdecl Draw(Bitmap&, const Rect& area, Just horizontal, Just vertical, const Rect& clip) const;

private:
    PString name;
};
JET_LAYOUT32(sizeof(Image) == 0x10);

class Icon : private IconInstance {
public:
    Icon();
    Icon(const Icon&);
    Icon(const char*);
    ~Icon();
    Icon& operator=(const Icon&);
    Icon& __cdecl operator=(const PString&);
    int __cdecl operator==(const Icon&) const;
    int __cdecl operator!=(const Icon&) const;
    __cdecl operator bool() const;
    bool operator!() const { return !static_cast<bool>(*this); }
    __cdecl operator PString&();
    __cdecl operator const PString&() const;

    void __cdecl Init(const ResourceDatabase* db);
    void __cdecl Init(const ResourceDatabase* db, const PString& name);
    void __cdecl Init(const ResourceDatabase* db, const PString& name, bool cache);
    void __cdecl InitDefault(const ResourceDatabase* db, const PString& name);
    void __cdecl InitDefault(const Icon&);
    void __cdecl Reset();
    Size __cdecl GetAutoSize(const char* text, bool flags) const;
    int __cdecl GetAutoHeight(int flags, const char* text, int width) const;
    int __cdecl GetW(const char* text) const;
    int __cdecl GetW(const char* text, int length) const;
    int __cdecl GetW(const char* text, const Rect* area) const;
    int __cdecl GetW(const char* text, int length, const Rect* area) const;
    void __cdecl Render(Bitmap&, const Rect&, const Rect&, const FontColors*, const char*) const;
    void __cdecl Render(Bitmap&, const Rect&, const Rect&, const FontColors*, const Point&, const char*) const;
    void __cdecl Render(Bitmap&, const Rect&, const Rect&, const FontColors*, int, const char*) const;
    void __cdecl Render(Bitmap&, const Rect&, const Rect&, const FontColors*, const Point&, int, const char*) const;

private:
    PString name;
};
JET_LAYOUT32(sizeof(Icon) == 0x10);

class IFont : private FontInstance {
public:
    IFont();
    IFont(const IFont&);
    IFont(const PString&);
    IFont(const PString& face, unsigned long points, unsigned long color, Font::Flags flags);
    ~IFont();
    IFont& operator=(const IFont&);
    IFont& __cdecl operator=(const PString&);
    int __cdecl operator==(const IFont&) const;
    int __cdecl operator!=(const IFont&) const;
    __cdecl operator bool() const;
    bool __cdecl operator!() const;
    __cdecl operator PString&();
    __cdecl operator const PString&() const;

    void __cdecl Init(const ResourceDatabase* db);
    void __cdecl Init(const ResourceDatabase* db, const PString& name);
    void __cdecl InitDefault(const ResourceDatabase* db, const PString& name);
    void __cdecl InitDefault(const IFont&);
    bool __cdecl IsAvailable() const;
    const PString& __cdecl GetName() const;
    PString __cdecl GetFaceName() const;
    unsigned long __cdecl GetPoints() const;
    PackedColor __cdecl GetColor() const;
    Font::Flags __cdecl GetFlags() const;
    int __cdecl GetH() const;
    int __cdecl GetW(unsigned ch) const;
    int __cdecl GetW(const char* text) const;
    int __cdecl GetW(const char* text, int length) const;
    int __cdecl GetLine(const char* text, int width) const;
    int __cdecl GetLine(const char* text, int length, int width) const;
    void __cdecl Print(Bitmap&, const Rect&, const Rect&, Just, const char*) const;
    void __cdecl Print(Bitmap&, const Rect&, const Rect&, Just, const char*, int) const;
    void __cdecl Print(Bitmap&, const Rect&, const Rect&, Just, unsigned ch, int count) const;
    void __cdecl Printf(Bitmap&, const Rect&, const Rect&, Just, const char* format, ...) const;

private:
    PString name;
};
JET_LAYOUT32(sizeof(IFont) == 0x10);

}  // namespace Jet::UI
