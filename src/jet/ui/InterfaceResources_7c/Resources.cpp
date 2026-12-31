#include "Border.h"
#include "Cursor.h"
#include "FontResource.h"
#include "Icon.h"
#include <jet/Config.h>

// Pure slots on FontBaseResource and FontFx share 0x10008dc0 in build 61388.
extern "C" int __cdecl _purecall() { return 0; }

namespace Jet {

CursorInstance::CursorInstance() = default;
CursorInstance::CursorInstance(const CursorInstance&) = default;
CursorInstance& CursorInstance::operator=(const CursorInstance&) = default;
CursorInstance::~CursorInstance() = default;

CursorResource::CursorResource(const PString& name, const ResourceDatabase* owner)
    : BitmapFrameBaseResource(name, owner) {}
CursorResource::CursorResource(const CursorResource&) = default;
CursorResource& CursorResource::operator=(const CursorResource&) = default;
CursorResource::~CursorResource() = default;

const Bitmap* __cdecl CursorResource::GetBitmap() const { return image.GetBitmap(); }
const Rect __cdecl CursorResource::GetArea() const { return image.GetArea(); }
const Point __cdecl CursorResource::GetOffset() const { return hotspot; }

Resource::Result __cdecl CursorResource::IsAllLoaded() const
{
    const Result status = Resource::IsAllLoaded();
    return status.code ? status : image.IsAllLoaded();
}

Resource::Result __cdecl CursorResource::LoadTxt(const char* name)
{
    static const PString kCursor("Cursor"), kHotSpot("HotSpot"), kFile("File");
    const PString file = Owner()->GetFileName(PString(name));
    ConfigParser parser;
    if (parser.Parse(file.Text()).code) return Result(1);
    const ConfigData& cursor = parser.Root()(kCursor);
    hotspot = {0, 0};
    cursor(kHotSpot) >> hotspot;
    PString path;
    cursor(kFile) >> path;
    if (!path.Length()) return Result(1);
    String resourceName(File::Path(path.Text()).text);
    ConvertResourceName(resourceName);
    image.Init(Owner(), PString(static_cast<const char*>(resourceName)));
    return Result(image ? 0 : 1);
}

class FontResourceType : public ResourceType<FontResource> {
public:
    using ResourceType<FontResource>::ResourceType;

    const Resource* __cdecl CreateOnTheFly(const PString& name, const ResourceDatabase* owner) const override
    {
        File::Path path(name.Text());
        path.SetExt(nullptr);
        if (File::Exists(owner->GetFileName(PString(path.text)).Text())) return Create(name, owner);
        auto* font = new FontResource(name, owner);
        font->SetOnTheFly(true);
        return font;
    }
};

extern "C" void __cdecl JetGetPluginsInterfaceResources()
{
    const UId group("4C414E80-BBDA-11d4-9AD7-0001025364B8");
    new ResourceType<CursorResource>(PString("cursor.txt"), UId("4C414E86-BBDA-11d4-9AD7-0001025364B8"), group);
    new ResourceType<IconResource>(PString("icon.txt"), UId("4C414E87-BBDA-11d4-9AD7-0001025364B8"), group);
    new ResourceType<BitmapBorderResource>(PString("bmborder.txt"), UId("4C414E88-BBDA-11d4-9AD7-0001025364B8"), group);
    new FontResourceType(PString("font"), UId("4C414E89-BBDA-11d4-9AD7-0001025364B8"), group);
}

}  // namespace Jet
