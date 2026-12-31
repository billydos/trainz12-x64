#pragma once

#include <jet/KernelResources.h>

namespace Jet {

class CursorInstance : public BitmapFrameBaseInstance {
public:
    CursorInstance();
    CursorInstance(const CursorInstance&);
    CursorInstance& operator=(const CursorInstance&);
    ~CursorInstance();
};

class CursorResource : public BitmapFrameBaseResource {
public:
    CursorResource(const PString& name, const ResourceDatabase* owner);
    CursorResource(const CursorResource&);
    CursorResource& operator=(const CursorResource&);
    ~CursorResource() override;
    Result __cdecl IsAllLoaded() const override;
    const Bitmap* __cdecl GetBitmap() const override;
    const Rect __cdecl GetArea() const override;
    const Point __cdecl GetOffset() const override;

protected:
    Result __cdecl LoadTxt(const char* name) override;

private:
    Point hotspot;
    BitmapBaseInstance image;
};
JET_LAYOUT32(sizeof(CursorResource) == 0x70 && sizeof(CursorInstance) == 0xc);
}  // namespace Jet
