#include "Icon.h"
#include "Border.h"

#include <jet/Config.h>

#include <algorithm>
#include <climits>
#include <cstring>

namespace Jet {
namespace {

const PString kIcon("Icon"), kImage("Image"), kBitmap("Bitmap"), kOffset("Offset"), kJust("Just");
const PString kMinSize("MinSize"), kText("Text"), kFont("Font");

// Centered on one axis but aligned differently on the other: reserve space for both layers.
constexpr bool Separate(unsigned image, unsigned text, unsigned center, unsigned other)
{
    return (image & text & center) == center && ((image ^ text) & other) != 0;
}
static_assert(Separate(JustCenter | JustTop, JustCenter | JustBottom, JustCenter, JustMiddle));
static_assert(!Separate(JustLeft | JustTop, JustCenter | JustBottom, JustCenter, JustMiddle));

}  // namespace

IconResource::IconResource(const PString& name, const ResourceDatabase* owner) : Resource(name, owner) {}
IconResource::~IconResource() = default;

Resource::Result __cdecl IconResource::LoadTxt(const char* name)
{
    const PString fileName = Owner()->GetFileName(PString(name));
    ConfigParser parser;
    if (parser.Parse(fileName.Text()).code != 0) return Result(1);
    const ConfigData& icon = parser.Root()(kIcon);
    const ConfigData& bitmap = icon(kImage);
    if (&bitmap != &ConfigData::unknownItem && !LoadImage(bitmap)) return Result(1);
    icon(kMinSize) >> minSize;
    const ConfigData& text = icon(kText);
    if (&text != &ConfigData::unknownItem && !LoadText(text)) return Result(1);
    return Result(0);
}

void IconResource::LoadLayer(const ConfigData& layer, const PString& key, ResourceInstance& handle, Point& offset,
                             unsigned& just)
{
    PString value;
    layer(key) >> value;
    if (value.Length()) {
        String path(value.Text());
        ConvertResourceName(path);
        handle.Init(GetDB(), PString(static_cast<const char*>(path)));
    }
    const int count = layer.Count(kJust);
    for (int i = 0; i < count; ++i) {
        layer(kJust, i) >> value;
        if (value.Length()) just |= ParseJustification(value.Text());
    }
    layer(kOffset) >> offset;
}

bool __cdecl IconResource::LoadImage(const ConfigData& layer)
{
    LoadLayer(layer, kBitmap, image, imageOffset, imageJust);
    return true;
}

bool __cdecl IconResource::LoadText(const ConfigData& layer)
{
    LoadLayer(layer, kFont, font, textOffset, textJust);
    return true;
}

bool __cdecl IconResource::Unload()
{
    font.Reset();
    textJust = 0;
    textOffset = {};
    image.Reset();
    imageJust = 0;
    imageOffset = {};
    minSize = {};
    return true;
}

int IconResource::CombinedHeight(int imageHeight, int textHeight) const
{
    const int height = Separate(imageJust, textJust, JustCenter, JustMiddle) ? imageHeight + textHeight
                                                                           : std::max(imageHeight, textHeight);
    return std::max(height, minSize.h);
}

IconInstance::IconInstance() = default;
IconInstance::IconInstance(const IconInstance&) = default;
IconInstance::~IconInstance() = default;
IconInstance& IconInstance::operator=(const IconInstance&) = default;

bool __cdecl IconInstance::operator==(const IconInstance& other) const { return resource == other.resource; }

void __cdecl IconInstance::Init(const ResourceDatabase* db, const PString& name) { ResourceInstance::Init(db, name); }

void __cdecl IconInstance::Init(const ResourceDatabase* db, const PString& name, bool cache)
{
    ResourceInstance::Init(db, name, cache);
}

const IconResource* IconInstance::LockIcon() const
{
    return Lock().code == 0 ? static_cast<const IconResource*>(resource) : nullptr;
}

void __cdecl IconInstance::Render(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                  const char* text) const
{
    RenderImpl(dest, area, clip, colors, {}, nullptr, text);
}

void __cdecl IconInstance::Render(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                  const Point& offset, const char* text) const
{
    RenderImpl(dest, area, clip, colors, offset, nullptr, text);
}

void __cdecl IconInstance::Render(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                  int flags, const char* text) const
{
    RenderImpl(dest, area, clip, colors, {}, &flags, text);
}

void __cdecl IconInstance::Render(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                  const Point& offset, int flags, const char* text) const
{
    RenderImpl(dest, area, clip, colors, offset, &flags, text);
}

void IconInstance::RenderImpl(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                              const Point& offset, const int* flags, const char* text) const
{
    const IconResource* icon = LockIcon();
    if (!icon) return;
    const Rect imageArea{area.x + icon->imageOffset.x, area.y + icon->imageOffset.y, area.w, area.h};
    icon->image.Render(dest, imageArea, icon->imageJust, clip);
    if (text && *text) {
        const int x = offset.x + icon->textOffset.x;
        const int y = offset.y + icon->textOffset.y;
        const Rect textArea{area.x + x, area.y + y, area.w - x, area.h - y};
        const Just just = static_cast<Just>(icon->textJust);
        if (flags) icon->font.Print(dest, textArea, clip, colors, just, *flags, text);
        else icon->font.Print(dest, textArea, clip, colors, just, text);
    }
    Unlock();
}

Size __cdecl IconInstance::GetAutoSize(const char* text, bool flags) const
{
    const IconResource* icon = LockIcon();
    if (!icon) return {};
    Size image{}, label{};
    if (icon->image.Lock().code == 0) {
        const Rect area = icon->image.GetArea();
        image = {area.w + icon->imageOffset.x, area.h + icon->imageOffset.y};
    }
    icon->image.Unlock();
    if (icon->font.Lock().code == 0) {
        if (text) icon->font.GetWH(flags, text, static_cast<int>(std::strlen(text)), label.w, label.h);
        label.h = std::max(label.h, icon->font.GetH()) + icon->textOffset.y;
        label.w += icon->textOffset.x;
        icon->font.Unlock();
    }
    const int width = Separate(icon->imageJust, icon->textJust, JustMiddle, JustCenter) ? image.w + label.w
                                                                                      : std::max(image.w, label.w);
    const Size size{std::max(width, icon->minSize.w), icon->CombinedHeight(image.h, label.h)};
    Unlock();
    return size;
}

int __cdecl IconInstance::GetAutoHeight(int flags, const char* text, int width) const
{
    const IconResource* icon = LockIcon();
    if (!icon) return 0;
    int image = 0, label = 0;
    if (icon->image.Lock().code == 0) {
        image = icon->image.GetArea().h + icon->imageOffset.y;
        icon->image.Unlock();
    }
    if (icon->font.Lock().code == 0) {
        if (text) label = icon->font.GetH(flags, text, INT_MAX, width - icon->textOffset.x);
        label += icon->textOffset.y;
        icon->font.Unlock();
    }
    const int height = icon->CombinedHeight(image, label);
    Unlock();
    return height;
}

// FontInstance::GetW releases the handle's single lock. The initial check makes a missing font measure zero.
int __cdecl IconInstance::GetW(const char* text, int length) const
{
    const IconResource* icon = LockIcon();
    if (!icon) return 0;
    const int width = icon->font.Lock().code == 0 ? icon->font.GetW(text, length) : 0;
    Unlock();
    return width;
}

int IconInstance::GetW(const Rect& area, const char* text, int length) const
{
    const IconResource* icon = LockIcon();
    if (!icon) return 0;
    int width = 0;
    if (icon->font.Lock().code == 0)
        width = icon->font.GetW(area, static_cast<Just>(icon->textJust), text, length);
    Unlock();
    return width;
}

}  // namespace Jet
