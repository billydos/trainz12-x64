#pragma once

#include <jet/Math.h>
#include <jet/Resource.h>

namespace Jet {

class Bitmap;
class ConfigData;

Rect Intersect(const Rect& a, const Rect& b);
unsigned int ParseJustification(const char* text);

class BorderResource : public Resource {
public:
    BorderResource(const PString& name, const ResourceDatabase* owner);
    BorderResource(const BorderResource& o);
    ~BorderResource() override;
    BorderResource& operator=(const BorderResource& o);

    virtual void Render(const ResourceDatabase* orig, Bitmap& dest, const Rect& area, const Rect& clip) const;  // 18
};
JET_LAYOUT32(sizeof(BorderResource) == 0x5c);

class BitmapBorderResource : public BorderResource {
public:
    BitmapBorderResource(const PString& name, const ResourceDatabase* owner);
    ~BitmapBorderResource() override;
    BitmapBorderResource(const BitmapBorderResource&) = delete;
    BitmapBorderResource& operator=(const BitmapBorderResource&) = delete;

    void Render(const ResourceDatabase* orig, Bitmap& dest, const Rect& area, const Rect& clip) const override;

private:
    Result __cdecl LoadTxt(const char* name) override;
    bool __cdecl Unload() override;
    virtual bool __cdecl LoadGroup(const ConfigData& data);  // 19
    virtual bool __cdecl LoadImage(const ConfigData& data);  // 20

    struct Link { Link* next; };
    struct Image;
    Link images;     // +0x5c circular sentinel
    int count;       // +0x60
    Image* current;  // +0x64 set during LoadImage
    int group;       // +0x68
};
JET_LAYOUT32(sizeof(BitmapBorderResource) == 0x6c);

}  // namespace Jet
