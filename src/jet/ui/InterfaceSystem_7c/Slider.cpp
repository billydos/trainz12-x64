#include "Slider.h"
#include "Button.h"

#include <algorithm>
#include <cstring>

namespace Jet::UI {
namespace {
const PString kButton("Button"), kOnDown("OnDown");
}

Spin::Spin() : decButton(nullptr), incButton(nullptr)
{
    flags |= TabStop;
}

Spin::~Spin() = default;

bool __cdecl Spin::Init()
{
    Value::Init();
    decButton = static_cast<Button*>(FindChild(PString("Dec"), false));
    if (!decButton) return false;
    incButton = static_cast<Button*>(FindChild(PString("Inc"), false));
    if (!incButton) return false;
    decButton->SetCallback(kOnDown, GetCallback(PString("DoDec")));
    incButton->SetCallback(kOnDown, GetCallback(PString("DoInc")));
    return true;
}

void __cdecl Spin::SetButtonCallback(const char* button, const CallBack& callback)
{
    if (std::strcmp(button, "Inc") == 0) incButton->SetCallback(kOnDown, callback);
    else if (std::strcmp(button, "Dec") == 0) decButton->SetCallback(kOnDown, callback);
}

void __cdecl Spin::SetDefaults()
{
    Progress::SetDefaults();
    auto addButton = [this](Button*& button, const char* name, const char* text) {
        auto* child = static_cast<Button*>(CreateInstance(kButton));
        child->SetDefaults();
        button = child;
        button->SetRepeatLeft(true);
        button->SetFastRight(true);
        button->SetName(PString(name));
        button->SetSubControl(true);
        button->SetValue(text);
        button->SetReadOnly(true);
        Add(button);
    };
    addButton(decButton, "Dec", "-");
    addButton(incButton, "Inc", "+");
    SetOrientation(TopToBottom);
    ResizeTo({16, 32});
}

void __cdecl Spin::Newsize()
{
    GControl::Newsize();
    if (IsVertical()) {
        decButton->ResizeTo({w, h >> 1});
        incButton->ResizeTo({w, h - decButton->h});
        incButton->MoveTo({0, h - decButton->h});
    } else {
        decButton->ResizeTo({w >> 1, h});
        incButton->ResizeTo({w - decButton->w, h});
        incButton->MoveTo({w - decButton->w, 0});
    }
}

// Spin has no track: the two child buttons paint the entire control.
void __cdecl Spin::PaintThis(Bitmap&, const Rect&, const Rect&) {}

void __cdecl Spin::SetNewDefaults() { SetDefaultGraphics(PString("Spin")); }

void __cdecl Spin::SetDefaultGraphics(const PString& prefix)
{
    Region::SetDefaultGraphics(prefix);
    incButton->SetDefaultGraphics(WithSuffix(prefix, "Inc"));
    decButton->SetDefaultGraphics(WithSuffix(prefix, "Dec"));
}

void __cdecl Spin::Inc()
{
    const int old = currentItem;
    currentItem = std::min(currentItem + increment, totalItems - displayedItems);
    if (old != currentItem) onChange();
    SetDirty();
}

void __cdecl Spin::Dec()
{
    const int old = currentItem;
    currentItem = std::max(currentItem - increment, 0);
    if (old != currentItem) onChange();
    SetDirty();
}

const PString __cdecl Spin::GetValueString() const
{
    PString result;
    result.Setf("%d", currentItem);
    return result;
}

int __cdecl Spin::GetValueInt() const { return currentItem; }

void __cdecl Spin::SetValueInt(int value)
{
    currentItem = std::min(std::max(value, 0), totalItems - 1);
    SetDirty();
}

Slider::Slider()
{
    flags |= Sticky;
    displayedItems = totalItems = increment = 1;
    currentItem = dragStart = 0;
}

Slider::~Slider() = default;

bool __cdecl Slider::Init()
{
    Spin::Init();
    return true;
}

void __cdecl Slider::SetDefaults()
{
    Spin::SetDefaults();
    ResizeTo({100, 12});
    decButton->SetValue("");
    decButton->SetAutoExpand(false);
    incButton->SetValue("");
    incButton->SetAutoExpand(false);
    SetOrientation(LeftToRight);
    SetTotalItems(20);
    SetDisplayedItems(3);
}

void __cdecl Slider::SetNewDefaults() { SetDefaultGraphics(PString("Slider")); }
void __cdecl Slider::SetDefaultGraphics(const PString& prefix) { Spin::SetDefaultGraphics(prefix); }

void __cdecl Slider::SetOrientation(Mode mode)
{
    orientation = mode;
    const int side = std::min(w, h);
    incButton->MoveTo(IsVertical() ? Point{0, h - side} : Point{w - side, 0});
    decButton->MoveTo({0, 0});
    incButton->ResizeTo({side, side});
    decButton->ResizeTo({side, side});
}

void __cdecl Slider::ClampResize(Rect& rect, Rect::Handle handle)
{
    Progress::ClampResize(rect, handle);
    if (IsVertical()) {
        rect.w = std::max(rect.w, 8);
        rect.h = std::max(rect.h, 16);
    } else if (orientation == LeftToRight || orientation == RightToLeft) {
        rect.w = std::max(rect.w, 16);
        rect.h = std::max(rect.h, 8);
    }
}

void __cdecl Slider::Newsize()
{
    const int side = std::min(w, h);
    if (IsVertical()) incButton->SetPos({0, h - side});
    else incButton->MoveTo({w - side, 0});
    incButton->SetSize({side, side});
    decButton->SetSize({side, side});
}

Rect __cdecl Slider::GetRect()
{
    if (IsVertical()) return {0, decButton->h, w, h - decButton->h - incButton->h};
    return {decButton->w, 0, w - decButton->w - incButton->w, h};
}

bool __cdecl Slider::LDown(Region** path, const Point& point)
{
    const Rect track = GetRect();
    if (*path) return (*path)->LDown(path - 1, point);
    const bool vertical = IsVertical();
    if (vertical || orientation == LeftToRight || orientation == RightToLeft) {
        const int length = vertical ? track.h : track.w;
        const int pos = vertical ? point.y : point.x;
        auto edge = [&](int item) {
            const Point origin = GetAbsPos();
            return (vertical ? origin.y + track.y : origin.x + track.x) + item * length / totalItems;
        };
        const int first = edge(currentItem);
        const int last = edge(currentItem + displayedItems);
        if (pos < first) {
            DecPage();
            return true;
        }
        if (pos > last) {
            IncPage();
            return true;
        }
    }
    if (!(flags & DeltaEvents)) {
        dragStart = currentItem;
        flags |= DeltaEvents;
    }
    return true;
}

bool __cdecl Slider::LUp(Region** path, const Point& point, bool click)
{
    return Progress::LUp(path, point, click);
}

bool __cdecl Slider::Delta(Region** path, const Point& delta)
{
    if (*path) return (*path)->Delta(path - 1, delta);
    const Rect track = GetRect();
    const int offset = IsVertical() ? delta.y * totalItems / track.h : delta.x * totalItems / track.w;
    const int item = std::min(std::max(dragStart + offset, 0), totalItems - displayedItems);
    if (item != currentItem) {
        currentItem = item;
        onChange(PString("int"), &currentItem);
        SetDirty();
    }
    return false;
}

void __cdecl Slider::PaintThis(Bitmap& bitmap, const Rect& bounds, const Rect& clip)
{
    Rect thumb = GetRect();
    if (w <= 0 || h <= 0) return;
    thumb.x += bounds.x;
    thumb.y += bounds.y;
    const bool vertical = IsVertical();
    const int length = vertical ? thumb.h : thumb.w;
    // Reverse modes anchor the thumb at the far end. Only right-to-left shifts the rounding by one item.
    const int item = currentItem + (orientation == RightToLeft);
    const int start = item * length / totalItems;
    const int extent = (item + displayedItems) * length / totalItems - start;
    if (vertical) {
        thumb.y += orientation == BottomToTop ? length - extent : start;
        thumb.h = extent;
    } else {
        thumb.x += orientation == RightToLeft ? length - extent : start;
        thumb.w = extent;
    }
    DrawBarAt(bitmap, thumb, clip);
}

}  // namespace Jet::UI
