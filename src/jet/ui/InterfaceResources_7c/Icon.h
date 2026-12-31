#pragma once

#include "FontResource.h"

#include <jet/KernelResources.h>

namespace Jet {

class ConfigData;

class IconResource : public Resource {
public:
    IconResource(const PString& name, const ResourceDatabase* owner);
    ~IconResource() override;

protected:
    Result __cdecl LoadTxt(const char* name) override;
    bool __cdecl Unload() override;
    unsigned int __cdecl CalculateSize() const override { return sizeof(IconResource); }
    virtual bool __cdecl LoadImage(const ConfigData& image);  // 18
    virtual bool __cdecl LoadText(const ConfigData& text);    // 19

private:
    friend class IconInstance;
    void LoadLayer(const ConfigData& layer, const PString& key, ResourceInstance& handle, Point& offset, unsigned& just);
    int CombinedHeight(int imageHeight, int textHeight) const;

    BitmapBaseInstance image;  // +0x5c
    Point imageOffset{};       // +0x68
    unsigned imageJust{};      // +0x70
    FontInstance font;         // +0x74
    Point textOffset{};        // +0x80
    unsigned textJust{};       // +0x88
    Size minSize{};            // +0x8c
};
JET_LAYOUT32(sizeof(IconResource) == 0x94);

class IconInstance : public ResourceInstance {
public:
    IconInstance();
    IconInstance(const IconInstance&);
    ~IconInstance();
    IconInstance& operator=(const IconInstance&);
    bool __cdecl operator==(const IconInstance& other) const;
    void __cdecl Init(const ResourceDatabase* db, const PString& name);
    void __cdecl Init(const ResourceDatabase* db, const PString& name, bool cache);

    void __cdecl Render(Bitmap&, const Rect&, const Rect&, const FontColors*, const char*) const;
    void __cdecl Render(Bitmap&, const Rect&, const Rect&, const FontColors*, const Point&, const char*) const;
    void __cdecl Render(Bitmap&, const Rect&, const Rect&, const FontColors*, int, const char*) const;
    void __cdecl Render(Bitmap&, const Rect&, const Rect&, const FontColors*, const Point&, int, const char*) const;
    Size __cdecl GetAutoSize(const char* text, bool flags) const;
    int __cdecl GetAutoHeight(int flags, const char* text, int width) const;
    int __cdecl GetW(const char* text, int length) const;
    int GetW(const Rect& area, const char* text, int length) const;

private:
    const IconResource* LockIcon() const;
    void RenderImpl(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                    const Point& offset, const int* flags, const char* text) const;
};
JET_LAYOUT32(sizeof(IconInstance) == 0x0c);

}  // namespace Jet
