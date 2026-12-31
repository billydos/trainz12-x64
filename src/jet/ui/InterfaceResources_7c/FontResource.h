#pragma once

#include "Font.h"

#include <jet/KernelResources.h>
#include <jet/Resource.h>

namespace Jet {

class FontBaseResource : public Resource {
public:
    FontBaseResource(const PString& name, const ResourceDatabase* owner);
    FontBaseResource(const FontBaseResource& other);
    ~FontBaseResource() override;
    FontBaseResource& operator=(const FontBaseResource& other);
    void __cdecl SetOnTheFly(bool enabled);

    // Slots 18-32. MSVC reverses each group of overloaded virtuals.
    virtual unsigned long __cdecl GetPoints() const = 0;
    virtual unsigned long __cdecl GetColor() const = 0;
    virtual Font::Flags __cdecl GetFlags() const = 0;
    virtual int __cdecl GetH() const = 0;
    virtual int __cdecl GetH(int textFlags, const char* text, int length, int width) const = 0;
    virtual int __cdecl GetW(unsigned int ch) const = 0;
    virtual int __cdecl GetW(const char* text) const = 0;
    virtual int __cdecl GetW(const char* text, int length) const = 0;
    virtual int __cdecl GetW(const Rect& area, Just just, const char* text) const = 0;
    virtual int __cdecl GetW(const Rect& area, Just just, const char* text, int length) const = 0;
    virtual void __cdecl GetWH(int textFlags, const char* text, int length, int& w, int& h) const = 0;
    virtual void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                               Just just, const char* text, int length) const = 0;
    virtual void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                               Just just, const char* format, char* args) const = 0;
    virtual void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                               Just just, unsigned int ch, int count) const = 0;
    virtual void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                               Just just, int textFlags, const char* text, int length) const = 0;

protected:
    unsigned char onTheFly : 1;  // +0x5c
};
JET_LAYOUT32(sizeof(FontBaseResource) == 0x60);

class FontResource : public FontBaseResource {
public:
    FontResource(const PString& name, const ResourceDatabase* owner);
    FontResource(const FontResource& other);
    ~FontResource() override;
    FontResource& operator=(const FontResource& other);

    unsigned long __cdecl GetPoints() const override;
    unsigned long __cdecl GetColor() const override;
    Font::Flags __cdecl GetFlags() const override;
    int __cdecl GetH() const override;
    int __cdecl GetH(int textFlags, const char* text, int length, int width) const override;
    int __cdecl GetW(unsigned int ch) const override;
    int __cdecl GetW(const char* text) const override;
    int __cdecl GetW(const char* text, int length) const override;
    int __cdecl GetW(const Rect& area, Just just, const char* text) const override;
    int __cdecl GetW(const Rect& area, Just just, const char* text, int length) const override;
    void __cdecl GetWH(int textFlags, const char* text, int length, int& w, int& h) const override;
    void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                       Just just, const char* text, int length) const override;
    void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                       Just just, const char* format, char* args) const override;
    void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                       Just just, unsigned int ch, int count) const override;
    void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                       Just just, int textFlags, const char* text, int length) const override;
    virtual int __cdecl GetH(int textFlags, const char* text, int length, int* width) const;  // 33

protected:
    Result __cdecl Load(const char* name) override;
    bool __cdecl Unload() override;
    unsigned int __cdecl CalculateSize() const override;
    unsigned int __cdecl CalculateDataSize() const override;

private:
    bool Create();

    Font* font;             // +0x60
    unsigned long points;   // +0x64
    unsigned long color;    // +0x68
    Font::Flags fontFlags;  // +0x6c
};
JET_LAYOUT32(sizeof(FontResource) == 0x70);

class FontInstance : public BitmapInstance {
public:
    FontInstance();
    FontInstance(const FontInstance& other);
    ~FontInstance();
    FontInstance& operator=(const FontInstance& other);

    const PString __cdecl GetName() const;
    unsigned int __cdecl GetPoints() const;
    PackedColor __cdecl GetColor() const;
    Font::Flags __cdecl GetFlags() const;
    int __cdecl GetH() const;
    int __cdecl GetH(int textFlags, const char* text, int length, int width) const;
    int __cdecl GetW(unsigned int ch) const;
    int __cdecl GetW(const char* text) const;
    int __cdecl GetW(const char* text, int length) const;
    int __cdecl GetW(const Rect& area, Just just, const char* text) const;
    int __cdecl GetW(const Rect& area, Just just, const char* text, int length) const;
    void __cdecl GetWH(int textFlags, const char* text, int length, int& w, int& h) const;
    void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                       Just just, const char* text) const;
    void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                       Just just, const char* text, int length) const;
    void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                       Just just, const char* format, char* args) const;
    void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                       Just just, unsigned int ch, int count) const;
    void __cdecl Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                       Just just, int textFlags, const char* text) const;

private:
    const FontBaseResource* LockFont() const;
};
JET_LAYOUT32(sizeof(FontInstance) == 0x0c);

}  // namespace Jet
