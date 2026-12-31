#pragma once

#include "../InterfaceResources_7c/FontResource.h"

#include <jet/RenderSystem.h>

namespace Jet {

class OSDSystem;

class OSDFont : public ReferenceCount {
public:
    JET_HEAP_OBJECT
    OSDFont(RenderKernel* kernel, OSDSystem* system, const FontInstance& font);
    OSDFont(RenderKernel* kernel, OSDSystem* system, const PString& name);
    ~OSDFont() override;
    bool operator==(const FontInstance& other) const;
    bool operator==(const PString& other) const;
    float __cdecl GetHeight() const;
    float __cdecl GetWidth(const char* text, unsigned length) const;
    void __cdecl ResetColorList() const;
    Point __cdecl Render(const Point& pos, const char* text, const Color& first, const Color& last) const;
    Point __cdecl Render(const Point& pos, const char* text, unsigned length, const Color& first,
                         const Color& last, const FontColors* tags) const;
    Vector2 __cdecl Render(const Vector2& pos, const char* text, unsigned length, const Color& first,
                           const Color& last, const FontColors* tags) const;

protected:
    void __cdecl CreateFontTexture(const Bitmap& bitmap);

    OSDSystem* system;
    PString name;
    FontInstance font;
    DisplayTexture* texture = nullptr;
    float height;
    char widths[256];
    mutable FastDynamicArray<unsigned, 13, Less<unsigned, unsigned>> colors;
    RenderKernel* kernel;
    float texelOffset;
};
JET_LAYOUT32(sizeof(OSDFont) == 0x130);

class OSDSystem : public ReferenceCount {
public:
    JET_HEAP_OBJECT
    OSDSystem();
    ~OSDSystem() override;

private:
    friend class OSD;
    friend class OSDFont;
    const OSDFont* GetFont(RenderKernel* kernel, const FontInstance& font);
    const OSDFont* GetFont(RenderKernel* kernel, const PString& name);
    template<class Key> const OSDFont* FindOrCreate(RenderKernel* kernel, const Key& key);
    void ReleaseFont(const OSDFont* font);

    FastDynamicArray<const OSDFont*, 13, Less<const OSDFont*, const OSDFont*>> fonts;
};
JET_LAYOUT32(sizeof(OSDSystem) == 0x0c);

class OSD : public Overlay {
public:
    OSD(const PString& name, int priority);
    OSD(LayerGroup* group, const PString& name, int priority);
    OSD(const OSD& other);
    OSD& operator=(const OSD& other);
    ~OSD() override;

    void __cdecl Init(const FontInstance& instance);
    void __cdecl Init(const PString& name);
    const OSDFont* GetFont();
    float __cdecl GetHeight() const;
    void __cdecl SetPos(const Point& value);
    const Point& __cdecl GetPos() const;
    void __cdecl SetColor(const Color& value);
    void __cdecl SetColor(float red, float blue, float green);
    const Color& __cdecl GetColor() const;
    void __cdecl SetOpacity(float value);
    float __cdecl GetOpacity() const;

protected:
    float __cdecl GetWidth(const char* text) const;
    void __cdecl ResetFontColorList();
    Point __cdecl RenderString(const char* text, unsigned length, FontColors* tags = nullptr);
    Point __cdecl RenderString(const Point& start, const char* text, unsigned length, FontColors* tags = nullptr);
    Point __cdecl RenderString(const Point& start, const Color& first, const Color& last,
                               const char* text, unsigned length, FontColors* tags = nullptr);
    Vector2 __cdecl RenderString(const Vector2& start, const char* text, unsigned length, FontColors* tags = nullptr);

    Point pos;
    Color color{1, 1, 1, 1};
    const OSDFont* font = nullptr;

private:
    static OSDSystem* osdSys;
    static void AcquireSystem();
    void SetFont(const OSDFont* value);
};
JET_LAYOUT32(sizeof(OSD) == 0x58);

}  // namespace Jet
