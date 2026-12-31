#include "Border.h"

#include <jet/Config.h>
#include <jet/KernelResources.h>

#include <cstring>

namespace Jet {

namespace {

const PString kGroup("Group"), kImage("Image"), kIndent("Indent"), kJust("Just");
const PString kRepeat("Repeat");  // Interned at startup, but the loader derives repeat limits from Just.

// A pair of alignments on one axis: this image in the low nibble, its neighbour in the high nibble.
// A centre image divides the axis into thirds instead of halves. The far third rounds both values down.
constexpr bool LimitAxis(int& start, int& length, unsigned int pair)
{
    switch (pair & 0x33) {
    case 0x12: start += length / 2; length -= length / 2; break;
    case 0x13: start += length / 3; length -= length / 3; break;
    case 0x21: length /= 2; break;
    case 0x23: length = 2 * length / 3; break;
    case 0x31: length /= 3; break;
    case 0x32: start += 2 * length / 3; length /= 3; break;
    default: return false;
    }
    return true;
}

static_assert([] {
    int start = 10, length = 8;
    return LimitAxis(start, length, 0x32) && start == 15 && length == 2;
}());

}  // namespace

Rect Intersect(const Rect& a, const Rect& b)  // 0x10001020, also used by Font
{
    const int rightA = a.x + a.w - 1, rightB = b.x + b.w - 1;
    const int bottomA = a.y + a.h - 1, bottomB = b.y + b.h - 1;
    Rect r;
    r.x = a.x > b.x ? a.x : b.x;
    r.y = a.y > b.y ? a.y : b.y;
    r.w = (rightA < rightB ? rightA : rightB) - r.x + 1;
    r.h = (bottomA < bottomB ? bottomA : bottomB) - r.y + 1;
    // A negative extent clears the opposite coordinate, as in KernelResources.
    if (r.h < 0) r.x = r.h = 0;
    if (r.w < 0) r.y = r.w = 0;
    return r;
}

unsigned int ParseJustification(const char* text)
{
    if (_stricmp(text, "Left") == 0) return 1;
    if (_stricmp(text, "Centre") == 0 || _stricmp(text, "Center") == 0) return 3;
    if (_stricmp(text, "Right") == 0) return 2;
    if (_stricmp(text, "Top") == 0) return 4;
    if (_stricmp(text, "Middle") == 0) return 12;
    if (_stricmp(text, "Bottom") == 0) return 8;
    return 0;
}

BorderResource::BorderResource(const PString& name, const ResourceDatabase* owner) : Resource(name, owner) {}
BorderResource::BorderResource(const BorderResource&) = default;
BorderResource::~BorderResource() = default;
BorderResource& BorderResource::operator=(const BorderResource&) = default;

// 0x100010e0 is just ret 10h; the base has no artwork.
void BorderResource::Render(const ResourceDatabase*, Bitmap&, const Rect&, const Rect&) const {}

struct BitmapBorderResource::Image : Link {
    explicit Image(int group) : Link{}, group(group) {}
    JET_HEAP_OBJECT

    BitmapFrameBaseInstance frame;  // +0x04
    unsigned int just = 0;          // +0x10
    Size maxRepeat{};               // +0x14
    Rect indent{};                  // +0x1c left, top, right, bottom
    int group;                      // +0x2c
};

BitmapBorderResource::BitmapBorderResource(const PString& name, const ResourceDatabase* owner)
    : BorderResource(name, owner), images{&images}, count(0)
{
    JET_LAYOUT32(sizeof(Image) == 0x30);
}

BitmapBorderResource::~BitmapBorderResource() { BitmapBorderResource::Unload(); }

bool __cdecl BitmapBorderResource::Unload()
{
    while (count) {
        auto* image = static_cast<Image*>(images.next);
        images.next = image->next;
        image->next = nullptr;
        --count;
        delete image;
    }
    return true;
}

Resource::Result __cdecl BitmapBorderResource::LoadTxt(const char* name)
{
    const PString fileName = Owner()->GetFileName(PString(name));
    group = 0;
    current = nullptr;
    ConfigParser parser;
    if (parser.Parse(fileName.Text()).code != 0) return Result(1);
    const ConfigData& root = parser.Root();
    const int groups = root.Count(kGroup);
    for (int i = 0; i < groups; ++i) {
        if (!LoadGroup(root(kGroup, i))) return Result(1);
    }
    return Result(0);
}

bool __cdecl BitmapBorderResource::LoadGroup(const ConfigData& data)
{
    ++group;
    const int n = data.Count(kImage);
    for (int i = 0; i < n; ++i) {
        if (!LoadImage(data(kImage, i))) return false;
    }
    return true;
}

bool __cdecl BitmapBorderResource::LoadImage(const ConfigData& data)
{
    PString text;
    current = new Image(group);
    data(kImage) >> text;
    if (text.Length()) {
        String path(text.Text());
        ConvertResourceName(path);
        current->frame.Init(Owner(), PString(static_cast<const char*>(path)));
    }
    data(kIndent) >> current->indent;
    const int n = data.Count(kJust);
    for (int i = 0; i < n; ++i) {
        data(kJust, i) >> text;
        if (!text.Length()) continue;
        const unsigned int just = ParseJustification(text.Text());
        if (just & 3) current->maxRepeat.w = 1;
        if (just & 12) current->maxRepeat.h = 1;
        current->just |= just;
    }
    Link* tail = &images;
    while (tail->next != &images) tail = tail->next;
    current->next = &images;
    tail->next = current;
    ++count;
    current = nullptr;
    return true;
}

void BitmapBorderResource::Render(const ResourceDatabase*, Bitmap& dest, const Rect& area, const Rect& clip) const
{
    if (Lock().code == 0) {
        const Link* first = images.next;
        for (const Link* p = first; p != &images; p = p->next) {
            const auto& image = *static_cast<const Image*>(p);
            while (first != &images && static_cast<const Image*>(first)->group != image.group) first = first->next;
            const Rect& inset = image.indent;
            Rect target = {area.x + inset.x, area.y + inset.y, area.w - inset.w - inset.x, area.h - inset.h - inset.y};
            for (const Link* q = first; q != &images; q = q->next) {
                const auto& other = *static_cast<const Image*>(q);
                if (other.group != image.group) break;
                if (q == p) continue;
                const unsigned int pair = (other.just << 4) + image.just;
                Rect horizontal = area, vertical = area;
                if (LimitAxis(horizontal.x, horizontal.w, pair)) target = Intersect(horizontal, target);
                if (LimitAxis(vertical.y, vertical.h, pair >> 2)) target = Intersect(vertical, target);
            }
            image.frame.Render(dest, target, clip, image.just, image.maxRepeat);
        }
    }
    Unlock();  // 0x1000179c, even on a failed lock
}

}  // namespace Jet
