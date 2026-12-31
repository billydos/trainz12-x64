#include "Tab.h"
#include "ControlLayout.h"

#include "Scroller.h"
#include "Switch.h"

namespace Jet::UI {
namespace {

const PString kTabSwitch("TabSwitch"), kView("View"), kClick("OnClick"), kOverlap("ButtonOverlap");
const PString kSplitRatio("SplitRatio"), kMinHeight("MinViewHeight"), kBarWidth("SplitBarWidth"),
              kOrientation("Orientation");

}  // namespace

Tab::Tab() : button(nullptr), sheet(nullptr), overlap(0)
{
    SetEvents(false);
    SetDroppable(true);
}

Tab::~Tab() = default;

bool __cdecl Tab::Init()
{
    button = static_cast<Switch*>(FindChild(kTabSwitch, true));
    if (!button) return false;
    sheet = static_cast<Scroller*>(FindChild(kView, true));
    if (!sheet) return false;
    button->SetCallback(kClick, CallBack(this, &Tab::TabSelect));
    button->ClearRelative();
    sheet->SetSubControl(true);
    button->SetSubControl(true);
    return Value::Init();
}

void __cdecl Tab::SetDefaults()
{
    SetSize(Size{200, 150});
    sheet = new Scroller;
    Add(sheet);
    sheet->SetDefaults();
    sheet->SetName(kView);
    sheet->SetSubControl(true);
    sheet->SetSize(Size{w, h - 12});
    sheet->SetPos(Point{0, 12});
    sheet->SetVerSliderMode(Scroller::SliderHidden);
    sheet->SetHozSliderMode(Scroller::SliderHidden);

    button = NewSwitch();
    Add(button);
    button->SetDefaults();
    button->SetName(kTabSwitch);
    button->SetSubControl(true);
    button->SetOnText(PString("Tab On"));
    button->SetOffText(PString("Tab Off"));
    button->SetSize(Size{48, 12});
    button->Init();
    button->SetSwOn(false);
}

void __cdecl Tab::SetNewDefaults() { SetDefaultGraphics(PString("Tab")); }

void __cdecl Tab::SetDefaultGraphics(const PString& graphics)
{
    Region::SetDefaultGraphics(graphics);
    button->SetDefaultGraphics(WithSuffix(graphics, "Caption"));
    sheet->SetDefaultGraphics(WithSuffix(graphics, "Sheet"));
}

void __cdecl Tab::SetCallback(const PString& event, const CallBack& callback)
{
    if (event == kClick) button->SetCallback(event, callback);
    else Region::SetCallback(event, callback);
}

void __cdecl Tab::ClampResize(Rect& rect, Rect::Handle handle)
{
    Region::ClampResize(rect, handle);
    if (rect.w < button->w) rect.w = button->w;
    if (rect.h < button->h) rect.h = button->h;
}

void __cdecl Tab::Newsize()
{
    const int height = h - button->h;
    sheet->ResizeTo(Size{w, height < 0 ? 0 : height});
    GControl::Newsize();
}

void __cdecl Tab::NewsizeSub(Region* child)
{
    if (child != sheet) Newsize();
}

void __cdecl Tab::SetTabHeight(unsigned height)
{
    int top = static_cast<int>(height - overlap);
    if (top < 0) top = 0;
    sheet->SetSize(Size{w, h < top ? 0 : h - top});
    sheet->MoveTo(Point{0, top});
}

void __cdecl Tab::TabSelect() { Select(); }
void __cdecl Tab::DoDrop(DNDPack* pack) { sheet->DoDrop(pack); }
bool __cdecl Tab::DragGotFocus(DNDPack* pack, bool flag) { return sheet->DragGotFocus(pack, flag); }

void __cdecl Tab::SetTabVisible(bool visible)
{
    button->SetSwOn(visible);
    button->SetDirty();
    sheet->SetVisible(visible);
}

void Tab::ApplySelection(bool selected)
{
    SetTabVisible(selected);
    // Retail writes the switch again after the sheet's visibility callback.
    button->SetSwOn(selected);
    button->SetListSelected(selected);
    button->UpdateState();
    SetDirty();
}

void __cdecl Tab::Select()
{
    GControl::Select();
    ApplySelection(true);
}

void __cdecl Tab::Unselect() { ApplySelection(false); }

void __cdecl Tab::Unlink()
{
    SetTabVisible(true);
    SetTabButtonPos(Point{0, 0});
    Region::Unlink();
}

bool __cdecl Tab::GetProperties(ConfigData& data, bool all) const
{
    data(kOverlap) << overlap;
    return Base::GetProperties(data, all);
}

bool __cdecl Tab::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    data(kOverlap) >> overlap;
    return Base::SetProperties(data, tree);
}

void __cdecl Tab::RefreshConfig() { Newsize(); }

void __cdecl Tab::SetCaption(const PString& text)
{
    button->SetOnText(text);
    button->SetOffText(text);
}

PString __cdecl Tab::GetCaption() const { return button->GetOnText(); }
Scroller* __cdecl Tab::GetTabSheet() const { return sheet; }
void __cdecl Tab::SetTabButtonPos(const Point& pos) { button->SetPos(pos); }
const Size __cdecl Tab::GetTabButtonSize() const { return {button->w, button->h}; }
bool __cdecl Tab::IsTabVisible() const { return sheet->IsVisible(); }
bool __cdecl Tab::IsOn() const { return button->IsOn(); }

SplitWin::SplitWin()
    : splitRatio(0.5f), barWidth(4), minViewHeight(0), orientation(Horizontal), dragOrigin(0),
      bar(nullptr), first(nullptr), second(nullptr)
{
    SetSubControl(false);
}

SplitWin::~SplitWin() = default;

bool __cdecl SplitWin::Init()
{
    if (!Value::Init()) return false;
    if (!bar) bar = static_cast<Static*>(FindChild(PString("SplitBar"), false));
    if (!first) first = static_cast<Scroller*>(FindChild(PString("FirstView"), false));
    if (!second) second = static_cast<Scroller*>(FindChild(PString("SecondView"), false));
    Recalc();
    return true;
}

void __cdecl SplitWin::SetDefaults()
{
    Base::SetDefaults();
    SetSize(Size{320, 200});
    SetPos(Point{0, 0});

    auto addChild = [this](Region* child, const char* childName, bool draggable) {
        Add(child);
        child->SetName(PString(childName));
        child->SetSubControl(true);
        child->SetSubRemovable(true);
        child->SetSubMovable(false);
        child->SetDraggable(draggable);
    };
    bar = static_cast<Static*>(CreateInstance(PString("Static")));
    bar->SetDefaults();
    addChild(bar, "SplitBar", true);
    bar->SetSticky(true);

    auto addView = [&addChild](Scroller*& view, const char* childName) {
        view = static_cast<Scroller*>(CreateInstance(PString("Scroller")));
        view->SetDefaults();
        addChild(view, childName, false);
        view->SetFramed(false);
        view->SetModeFixed(true);
        view->SetVerSliderMode(Scroller::SliderVisible);
        view->SetHozSliderMode(Scroller::SliderHidden);
    };
    addView(first, "FirstView");
    addView(second, "SecondView");
    Recalc();
}

void __cdecl SplitWin::SetNewDefaults() { SetDefaultGraphics(PString("SplitWin")); }

void __cdecl SplitWin::SetDefaultGraphics(const PString& graphics)
{
    Region::SetDefaultGraphics(graphics);
    bar->SetDefaultGraphics(WithSuffix(graphics, "Bar"));
    first->SetDefaultGraphics(WithSuffix(graphics, "FirstView"));
    second->SetDefaultGraphics(WithSuffix(graphics, "SecondView"));
}

void __cdecl SplitWin::Newsize()
{
    GControl::Newsize();
    ValidateSplitRatio();
    Recalc();
}

SplitWin::Orientation __cdecl SplitWin::GetOrientation() const { return orientation; }
int __cdecl SplitWin::GetSplitBarWidth() const { return barWidth; }
float __cdecl SplitWin::GetSplitRatio() const { return splitRatio; }
int __cdecl SplitWin::GetMinViewHeight() const { return minViewHeight; }

void __cdecl SplitWin::ValidateMinViewHeight()
{
    // The limit uses width even when the panes are stacked vertically.
    const float limit = static_cast<float>(w - barWidth) * 0.5f;
    if (static_cast<float>(minViewHeight) > limit) minViewHeight = static_cast<int>(limit);
    if (minViewHeight < 0) minViewHeight = 0;
}

void __cdecl SplitWin::ValidateBarWidth()
{
    const int limit = (orientation == Horizontal ? h : w) - 1;
    if (barWidth > limit) barWidth = limit;
    if (barWidth < 1) barWidth = 1;
}

void __cdecl SplitWin::ValidateSplitRatio()
{
    const int span = (orientation == Horizontal ? h : w) - barWidth;
    const float lower = static_cast<float>(minViewHeight) / static_cast<float>(span);
    const float upper = static_cast<float>(span - minViewHeight) / static_cast<float>(span);
    if (splitRatio < lower) splitRatio = lower;
    if (splitRatio > upper) splitRatio = upper;
}

bool __cdecl SplitWin::SetOrientation(Orientation value)
{
    if (orientation != value) {
        orientation = value;
        OrientationChanged();
    }
    return true;
}

bool __cdecl SplitWin::SetSplitBarWidth(int width)
{
    if (barWidth != width) {
        barWidth = width;
        ValidateBarWidth();
        SplitBarWidthChanged();
    }
    return true;
}

bool __cdecl SplitWin::SetSplitRatio(float ratio)
{
    if (splitRatio != ratio) {
        splitRatio = ratio;
        ValidateSplitRatio();
        SplitRatioChanged();
    }
    return true;
}

void __cdecl SplitWin::SetMinViewHeight(int height)
{
    if (minViewHeight == height) return;
    minViewHeight = height;
    ValidateMinViewHeight();
    ValidateSplitRatio();
    SplitRatioChanged();
    MinViewHeightChanged();
}

void __cdecl SplitWin::MinViewHeightChanged() { Recalc(); }
void __cdecl SplitWin::OrientationChanged() { Recalc(); }
void __cdecl SplitWin::SplitBarWidthChanged() { Recalc(); }
void __cdecl SplitWin::SplitRatioChanged() { Recalc(); }

void __cdecl SplitWin::Recalc()
{
    if (!bar) return;
    if (orientation == Horizontal) {
        bar->SetPos(Point{0, static_cast<int>((h - barWidth) * splitRatio)});
        bar->ResizeTo(Size{w, barWidth});
    } else {
        bar->SetPos(Point{static_cast<int>((w - barWidth) * splitRatio), 0});
        bar->ResizeTo(Size{barWidth, h});
    }
    if (first) {
        if (orientation == Horizontal) {
            first->MoveTo(Point{0, 0});
            first->ResizeTo(Size{w, bar->y});
        } else {
            first->SetPos(Point{0, 0});
            first->ResizeTo(Size{bar->x, h});
        }
    }
    if (second) {
        if (orientation == Horizontal) {
            second->SetPos(Point{0, bar->y + bar->h});
            second->ResizeTo(Size{w, h - first->h - bar->h});
        } else {
            second->SetPos(Point{bar->x + bar->w, 0});
            second->ResizeTo(Size{w - first->w - bar->w, h});
        }
    }
}

void __cdecl SplitWin::MoveSplitBarDelta(const Point& delta)
{
    const bool horizontal = orientation == Horizontal;
    const int move = dragOrigin - (horizontal ? bar->y : bar->x) + (horizontal ? delta.y : delta.x);
    const int span = (horizontal ? h : w) - barWidth;
    SetSplitRatio(splitRatio + static_cast<float>(move) / static_cast<float>(span));
}

bool __cdecl SplitWin::GetProperties(ConfigData& data, bool all) const
{
    data(kSplitRatio) << splitRatio;
    data(kMinHeight) << minViewHeight;
    data(kBarWidth) << barWidth;
    data(kOrientation) << static_cast<int>(orientation);
    return Base::GetProperties(data, all);
}

bool __cdecl SplitWin::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    data(kSplitRatio) >> splitRatio;
    data(kBarWidth) >> barWidth;
    data(kMinHeight) >> minViewHeight;
    int value = orientation;
    data(kOrientation) >> value;
    orientation = static_cast<Orientation>(value);
    return Base::SetProperties(data, tree);
}

void __cdecl SplitWin::RefreshConfig()
{
    ValidateBarWidth();
    ValidateMinViewHeight();
    ValidateSplitRatio();
    Recalc();
    Region::RefreshConfig();
}

bool __cdecl SplitWin::LDown(Region** path, const Point& point)
{
    if (*path != bar) return Region::LDown(path, point);
    if (!bar->IsDeltaEvents()) {
        dragOrigin = orientation == Horizontal ? bar->y : bar->x;
        bar->SetDeltaEvents(true);
    }
    return true;
}

bool __cdecl SplitWin::LUp(Region** path, const Point& point, bool click)
{
    if (*path != bar) return Region::LUp(path, point, click);
    bar->SetDeltaEvents(false);
    return true;
}

bool __cdecl SplitWin::Delta(Region** path, const Point& delta)
{
    if (*path != bar) return Region::Delta(path, delta);
    MoveSplitBarDelta(delta);
    return true;
}

}  // namespace Jet::UI
