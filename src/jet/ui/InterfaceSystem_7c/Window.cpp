#include "Window.h"
#include "ControlLayout.h"

#include "Button.h"
#include "DND.h"
#include "Desktop.h"
#include "Dialog.h"
#include "Menu.h"
#include "Scroller.h"

#include <cstdlib>

namespace Jet::UI {
namespace {

const PString kPrevIcon("PrevIcon"), kMinSize("MinSize"), kCaption("Caption"), kFixed("Fixed");
const PString kFramed("Framed"), kCloseable("Closeable"), kResizable("Resizeable"), kCenter("Center"), kSnap("Snap");
const PString kOnClick("OnClick"), kOnClose("OnClose"), kOnRollUp("OnRollUp");
const PString kOldFrame("OldFrame"), kOldHeight("OldHeight");

int SnapDelta(int start, int end)
{
    // If both edges snap, take the smaller correction; ties favor the far edge.
    if (!start || !end) return start + end;
    return std::abs(start) < std::abs(end) ? start : end;
}

bool TabStopAvailable(const Region* region)
{
    return region->IsTabStop() && region->IsVisible() && region->IsAcceptKeyFocus();
}

}  // namespace

int Window::snapSize = 10;

Window::Window()
    : resizeHandle(Rect::None), caption(true), fixed(false), framed(true), closeable(true), moving(true),
      resizing(false), resizable(true), snap(false), centered(false), minSize{1, 1}, prevIcon{100, 100},
      title(nullptr), closeButton(nullptr), view(nullptr)
{
    JET_LAYOUT32(offsetof(Window, resizeHandle) == 0xb8 && offsetof(Window, menus) == 0x104);
    flags = (flags & ~(DeltaEvents | SubControl | Dragging)) | Events | Droppable;
    menuSize.w = 0;
}

Window::~Window() = default;
Window* __cdecl Window::IsWindow() { return this; }

bool __cdecl Window::IsCaption() { return caption; }
bool __cdecl Window::IsFixed() { return fixed; }
bool __cdecl Window::IsFramed() { return framed; }
bool __cdecl Window::IsCloseable() { return closeable; }
bool __cdecl Window::IsResizing() { return resizing; }
bool __cdecl Window::IsMoving() { return moving; }
bool __cdecl Window::IsResizable() { return resizable; }
bool __cdecl Window::IsSnapOn() { return snap; }
bool __cdecl Window::IsCenter() const { return centered; }
void __cdecl Window::SetCaption(bool value) { caption = value; }
void __cdecl Window::SetFixed(bool value) { fixed = value; }
void __cdecl Window::SetFramed(bool value) { framed = value; }
void __cdecl Window::SetCloseable(bool value) { closeable = value; }
void __cdecl Window::SetMoving(bool value) { moving = value; }
void __cdecl Window::SetResizing(bool value) { resizing = value; moving = !value; }
void __cdecl Window::SetResizable(bool value) { resizable = value; }
void __cdecl Window::SetSnapMode(bool value) { snap = value; }
void __cdecl Window::SetCenter(bool value) { centered = value; }

// Both exports are folded into the single RET at RVA 0x8c00.
void __cdecl Window::Calculate() {}
void __cdecl Window::ShowSnapLines() {}

void __cdecl Window::SetCaption(const PString& text)
{
    if (title) title->SetValueString(text);
}

void __cdecl Window::SetDefaults()
{
    Base::SetDefaults();
    minSize = {40, 40};
    SetSize(Size{300, 200});
    SetPos(Point{0, 0});

    title = static_cast<Static*>(CreateInstance(PString("Static")));
    title->SetDefaults();
    Add(title);
    title->SetName(PString("Title"));
    title->SetSubControl(true);
    title->SetSubRemovable(true);
    title->SetSubMovable(true);
    title->SetValue("Title");

    closeButton = static_cast<Button*>(CreateInstance(PString("Button")));
    closeButton->SetDefaults();
    Add(closeButton);
    closeButton->SetName(PString("Close"));
    closeButton->SetCallback(kOnClick, GetCallback(PString("DoClose")));
    closeButton->SetSubControl(true);
    closeButton->SetSubRemovable(true);
    closeButton->SetSubMovable(true);
    closeButton->SetValueString(PString());
    closeButton->SetReadOnly(true);
    closeButton->SetSubMovable(true);

    view = static_cast<Scroller*>(CreateInstance(PString("Scroller")));
    view->SetDefaults();
    view->SetName(PString("View"));
    view->SetSubControl(true);
    view->SetFramed(false);
    view->SetDraggable(false);
    view->SetSubMovable(false);
    view->SetModeFixed(true);
    view->SetVerSliderMode(Scroller::SliderHidden);
    view->SetHozSliderMode(Scroller::SliderHidden);
    Add(view);
    BindKey(KeyboardEvent{0x450080}, GetCallback(PString("DoClose")));
}

void __cdecl Window::SetNewDefaults() { SetDefaultGraphics(PString("Window")); }

void __cdecl Window::SetDefaultGraphics(const PString& name)
{
    Region::SetDefaultGraphics(name);
    title->SetDefaultGraphics(WithSuffix(name, "Caption"));
    closeButton->SetDefaultGraphics(WithSuffix(name, "Close"));
    view->SetDefaultGraphics(WithSuffix(name, "View"));
}

bool __cdecl Window::Init()
{
    if (IsVisible() && !IsCanvas()) InitDisplay();
    if (!title) title = static_cast<Static*>(FindChild(PString("Title"), false));
    if (!closeButton) {
        closeButton = static_cast<Button*>(FindChild(PString("Close"), false));
        if (closeButton) closeButton->SetCallback(kOnClick, GetCallback(PString("DoClose")));
    }
    if (!view) view = static_cast<Scroller*>(FindChild(PString("View"), false));
    if (title) {
        title->SetAutoSize();
        title->SetAutoExpand(false);
        if (closeButton) closeButton->SetSize(Size{title->h, title->h});
        title->SetPos(Point{0, 0});
        if (closeButton) closeButton->SetPos(Point{w - closeButton->w, 0});
        title->SetSize(Size{w - (closeButton ? closeButton->w : 0), title->h});
        SetCaptionVisible(caption);
    }
    UpdateViewLocation();
    if (centered) Center();
    closeButton->SetFixedX();
    title->SetFixedW();
    view->SetFixedW();
    view->SetFixedH();
    view->SetLockedView(true);
    Base::Init();
    ForceDirty();
    SetDrawn(true);
    snap = false;
    return true;
}

void __cdecl Window::Newsize() { Region::Newsize(); }

void __cdecl Window::RefreshConfig()
{
    Newsize();
    Region::RefreshConfig();
}

void __cdecl Window::Center()
{
    if (Region* owner = Parent()) MoveTo({owner->w / 2 - w / 2, owner->h / 2 - h / 2});
}

void Window::SetCaptionVisible(bool visible)
{
    if (title) title->SetVisible(visible);
    if (Region* button = FindChild(PString("Close"), false)) button->SetVisible(visible && closeable);
    UpdateViewLocation();
}

void __cdecl Window::ShowCaption() { SetCaptionVisible(true); }
void __cdecl Window::HideCaption() { SetCaptionVisible(false); }

Point __cdecl Window::GetViewPos() const
{
    return title && title->IsVisible() ? Point{1, title->y + title->h} : Point{0, 0};
}

Size __cdecl Window::GetViewSize() const
{
    return title && title->IsVisible() ? Size{w - 2, h - title->h - title->y - 1} : Size{w, h};
}

Rect __cdecl Window::GetViewRect() const
{
    const Size size = GetViewSize();
    const Point pos = GetViewPos();
    return {pos.x, pos.y, size.w, size.h};
}

void __cdecl Window::UpdateViewLocation()
{
    if (!view) return;
    const Rect bounds = GetViewRect();
    view->ResizeTo(Size{bounds.w, bounds.h});
    view->MoveTo({bounds.x, bounds.y});
}

void __cdecl Window::AddItem(GControl* item) { view->AddControl(item); }

bool __cdecl Window::GotKeyFocus()
{
    GetDesktop()->SetKeyFocus(nullptr);
    return false;
}

bool __cdecl Window::GotFocus(Region** path)
{
    Region* child = *path;
    Region* end = nullptr;
    if (!IsFocus()) {
        SetFocus(true);
        if (title) title->GotFocus(&end);
        Base::GotFocus(&end);
    } else if (title && child == title) {
        return true;
    }
    return child && child->GotFocus(path - 1);
}

bool __cdecl Window::LostFocus(Region** path)
{
    Region* child = *path;
    Region* end = nullptr;
    if (IsFocus()) {
        SetFocus(false);
        if (title) title->LostFocus(&end);
        Base::LostFocus(&end);
    }
    if (child && child != title) return child->LostFocus(path - 1);
    if (!moving && !resizing) SetDeltaEvents(false);
    return false;
}

void Window::StartDrag(bool resize)
{
    if (State* state = GetDesktop()->GetState()) state->SetFocus(this);
    GetDesktop()->SetKeyFocus(this);
    BringToFront();
    if (resize) SetResizing(true);
    else SetMoving(true);
    ResetAnchor();
    SetDeltaEvents(true);
    CalculateSnapLines();
    if (!resize) onMove();
}

void __cdecl Window::StartMove() { if (!fixed) StartDrag(false); }
void __cdecl Window::StartResize() { if (resizable) StartDrag(true); }

bool __cdecl Window::LDown(Region** path, const Point& point)
{
    if (*path && *path != title && (*path)->LDown(path - 1, point)) return true;
    resizeHandle = resizable ? LookupResizeHandle(point) : Rect::None;
    SetSticky(true);
    if (resizeHandle == Rect::None) StartMove();
    else StartResize();
    return true;
}

bool __cdecl Window::LUp(Region** path, const Point& point, bool click)
{
    if (*path && (*path)->LUp(path - 1, point, click)) return true;
    SetDeltaEvents(false);
    SetSticky(false);
    SetResizing(false);
    horizontal.RemoveAll();
    vertical.RemoveAll();
    return false;
}

bool __cdecl Window::Delta(Region** path, const Point& delta)
{
    if (*path) return (*path)->Delta(path - 1, delta);
    if (moving) MoveDelta(delta);
    else if (resizing) Resize(delta, resizeHandle);
    return true;
}

bool __cdecl Window::GotoNextTabStop()
{
    Region* boundary = Walk();
    Region* start = GetDesktop()->GetKeyFocus();
    if (!start || start == this) return false;
    for (Region* item = start->Walk(); item && item != start; item = item->Walk()) {
        if (item == boundary) item = FirstChild();
        if (TabStopAvailable(item)) {
            GetDesktop()->SetKeyFocus(item);
            return true;
        }
    }
    return false;
}

bool __cdecl Window::GotoPrevTabStop()
{
    Region* boundary = Prev();
    Region* start = GetDesktop()->GetKeyFocus();
    if (!start || start == this) return false;
    for (Region* item = start->WalkPrev(); item != start; item = item->WalkPrev()) {
        if (item == boundary) item = LastChild();
        if (TabStopAvailable(item)) {
            GetDesktop()->SetKeyFocus(item);
            return true;
        }
    }
    return false;
}

bool __cdecl Window::KeyPress(KeyboardEvent key)
{
    if ((key.data & 0xff0080) != 0x100080) return false;
    return (key.data & 4) ? GotoPrevTabStop() : GotoNextTabStop();
}

void __cdecl Window::DoClose()
{
    if (GetDesktop()->IsEditMode() || IsDeleted()) return;
    Terminate();
    onClose();
}

void __cdecl Window::SetCallback(const PString& event, const CallBack& callback)
{
    if (event == kOnClose) onClose = callback;
    else Region::SetCallback(event, callback);
}

CallBack __cdecl Window::GetCallback(const PString& event)
{
    if (!event.Compare("DoClose")) return CallBack(this, &Window::DoClose);
    return Region::GetCallback(event);
}

DNDPack* __cdecl Window::Drag(const Mouse&)
{
    return IsEditMode() && !IsSubControl() ? new DNDControlsPack(this, false) : nullptr;
}

bool __cdecl Window::DragGotFocus(DNDPack* pack, bool flag)
{
    return dynamic_cast<DNDControlsPack*>(pack) && view && view->DragGotFocus(pack, flag);
}

void __cdecl Window::DragLostFocus(DNDPack* pack)
{
    if (dynamic_cast<DNDControlsPack*>(pack) && view) view->DragLostFocus(pack);
}

void __cdecl Window::DoDrop(DNDPack* pack) { view->DoDrop(pack); }

Window::DockedMenu::DockedMenu(Menu* item) : menu(item)
{
    menu->SetDocked(true);
    arrangement = menu->GetArrangement();
    menu->SetArrangement(Group::Horizontal);
}

Window::DockedMenu::~DockedMenu()
{
    menu->SetArrangement(static_cast<Group::Arrange>(arrangement));
    menu->SetDocked(false);
}

void __cdecl Window::UpdateMenuSizes()
{
    // Retail walks the list without changing the entries (RVA 0x2c340).
    for (DockedMenu* entry = menus.First(); entry; entry = menus.Next(entry)) {}
}

void __cdecl Window::RemoveMenuFromBar(Menu* menu)
{
    menu->ClearRelative();
    for (DockedMenu* entry = menus.First(); entry; entry = menus.Next(entry)) {
        if (entry->menu == menu) {
            menus.Remove(entry);
            delete entry;
            return;
        }
    }
}

void __cdecl Window::DropMenuBarToFrame(Menu* menu)
{
    Add(menu);
    menus.Add(new DockedMenu(menu));
    menu->SetDocked(true);
    Newsize();
}

int __cdecl Window::CheckFrameDropForBound(const Rect& bounds)
{
    const Point origin = GetAbsPos();
    const int left = origin.x + (view ? view->x : 5);
    const int top = origin.y + (title ? title->y : 5);
    // The frame uses the view's inclusive right coordinate as its width.
    const int width = view ? view->x + view->w - 1 : w - 5;
    const int height = view ? view->y : 5;
    return (left > bounds.x ? bounds.x + bounds.w - 1 >= left : left + width - 1 >= bounds.x) &&
           (top > bounds.y ? bounds.y + bounds.h - 1 >= top : top + height - 1 >= bounds.y);
}

void __cdecl Window::UnlinkControl(Region* child)
{
    if (child->IsClassType(typeid(Menu))) {
        auto* menu = static_cast<Menu*>(child);
        if (menu->IsDocked()) RemoveMenuFromBar(menu);
    } else if (child == title) title = nullptr;
    else if (child == closeButton) closeButton = nullptr;
}

void __cdecl Window::CalculateSnapLines()
{
    if (!snap) return;
    Region* root = GetDesktop()->context->regions.First();
    if (!root) return;
    horizontal.Add(0);
    horizontal.Add(root->h);
    vertical.Add(0);
    vertical.Add(root->w);
    do {
        for (Region* child = root->FirstChild(); child; child = child->Next()) {
            if (child == this || !dynamic_cast<Window*>(child)) continue;
            horizontal.Add(child->y);
            horizontal.Add(child->y + child->h - 1);
            vertical.Add(child->x);
            vertical.Add(child->x + child->w - 1);
        }
        if (!dynamic_cast<Dialog*>(root)) break;
        root = root->Next();
    } while (root);
}

Point __cdecl Window::SnapToLines(const Point& point)
{
    if (!snap) return point;
    const auto firstMatch = [](const FastDynamicArray<int>& lines, int value) {
        for (auto line = lines.First(); line != lines.End(); ++line)
            if (std::abs(value - *line) < snapSize) return *line;
        return value;
    };
    return {firstMatch(vertical, point.x), firstMatch(horizontal, point.y)};
}

void __cdecl Window::ClampResize(Rect& rect, Rect::Handle handle)
{
    if (!resizable) {
        rect = *this;
        return;
    }
    const Point origin = Parent() ? Parent()->GetAbsPos() : Point{};
    Point start{rect.x + origin.x, rect.y + origin.y};
    Point end{start.x + rect.w - 1, start.y + rect.h - 1};
    if (Dialog* dialog = GetDialog()) {
        dialog->SnapXYToGrid(start);
        dialog->SnapXYToGrid(end);
    }
    start = SnapToLines(start);
    end = SnapToLines(end);
    if (static_cast<unsigned>(handle) <= Rect::BottomRight && (handle & 3) != 3) {
        if (handle & Rect::Left) {
            rect.w -= start.x - origin.x - rect.x;
            rect.x = start.x - origin.x;
        } else if (handle & Rect::Right) rect.w = end.x - origin.x - rect.x + 1;
        if (handle & Rect::Top) {
            rect.h -= start.y - origin.y - rect.y;
            rect.y = start.y - origin.y;
        } else if (handle & Rect::Bottom) rect.h = end.y - origin.y - rect.y + 1;
    }
    if (rect.w < minSize.w) rect.w = minSize.w;
    if (rect.h < minSize.h) rect.h = minSize.h;
}

void __cdecl Window::ClampPos(Rect& rect)
{
    const Point origin = Parent() ? Parent()->GetAbsPos() : Point{};
    const Point start{rect.x + origin.x, rect.y + origin.y};
    const Point end{start.x + rect.w - 1, start.y + rect.h - 1};
    Point target = start;
    if (Dialog* dialog = GetDialog(); dialog && !(GetDesktop()->GetMouse().modifiers & 4))
        dialog->SnapXYToGrid(target);
    target = SnapToLines(target);
    const Point farTarget = SnapToLines(end);
    rect.x += SnapDelta(target.x - start.x, farTarget.x - end.x);
    rect.y += SnapDelta(target.y - start.y, farTarget.y - end.y);
}

bool __cdecl Window::GetProperties(ConfigData& data, bool all) const
{
    data(kPrevIcon) << prevIcon;
    data(kMinSize) << minSize;
    data(kCaption) << bool(caption);
    data(kFixed) << bool(fixed);
    data(kFramed) << bool(framed);
    data(kCloseable) << bool(closeable);
    data(kResizable) << bool(resizable);
    data(kCenter) << bool(centered);
    data(kSnap) << bool(snap);
    return Base::GetProperties(data, all);
}

bool __cdecl Window::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    bool show = caption, canClose = closeable, keepFixed = fixed, frame = framed;
    bool canResize = resizable, center = centered, doSnap = snap;
    data(kPrevIcon) >> prevIcon;
    data(kMinSize) >> minSize;
    data(kCaption) >> show;
    data(kFixed) >> keepFixed;
    data(kFramed) >> frame;
    data(kCloseable) >> canClose;
    data(kResizable) >> canResize;
    data(kCenter) >> center;
    data(kSnap) >> doSnap;
    fixed = keepFixed;
    framed = frame;
    resizable = canResize;
    centered = center;
    snap = doSnap;
    if (caption != show || closeable != canClose) {
        caption = show;
        closeable = canClose;
        SetCaptionVisible(show);
    }
    const bool success = Base::SetProperties(data, tree);
    SetDraggable(false);
    SetEvents(true);
    return success;
}

RollUp::RollUp() : rollButton(nullptr), rolled(false)
{
    JET_LAYOUT32(offsetof(RollUp, rollButton) == 0x110 && offsetof(RollUp, onRollUp) == 0x12c);
}

void __cdecl RollUp::SetDefaults()
{
    Window::SetDefaults();
    rollButton = NewButton();
    rollButton->SetDefaults();
    rollButton->SetName(PString("RollUp"));
    rollButton->SetCallback(kOnClick, GetCallback(PString("DoRollUp")));
    rollButton->SetValue("<");
    rollButton->SetSubControl(true);
    Add(rollButton);
    rollButton->SetFixedX();
}

bool __cdecl RollUp::Init()
{
    if (!rollButton) {
        rollButton = static_cast<Button*>(FindChild(PString("RollUp"), false));
        rollButton->SetCallback(kOnClick, GetCallback(PString("DoRollUp")));
    }
    return Window::Init();
}

void __cdecl RollUp::Newsize()
{
    Window::Newsize();
    if (title) title->ResizeTo(Size{title->w - closeButton->w, title->h});
    rollButton->ResizeTo(Size{closeButton->w, closeButton->h});
    rollButton->MoveTo({closeButton->x - rollButton->w, closeButton->y});
    if (!rolled) oldHeight = h;
}

void __cdecl RollUp::SetCallback(const PString& event, const CallBack& callback)
{
    if (event == kOnRollUp) onRollUp = callback;
    else Window::SetCallback(event, callback);
}

CallBack __cdecl RollUp::GetCallback(const PString& event)
{
    if (!event.Compare("DoRollUp")) return CallBack(this, &RollUp::DoRollUp);
    return Window::GetCallback(event);
}

void __cdecl RollUp::DoRollUp()
{
    BringToFront();
    SetDirty();
    rolled = !rolled;
    if (rollButton) rollButton->SetValue(rolled ? ">" : "<");
    SetDirty();
    if (!rolled) view->SetVisible(true);
    GetDesktop()->timer.Add(this, 33, Time::Ms() + 33);
    onRollUp();
}

bool __cdecl RollUp::Timer()
{
    if (rolled) {
        const int step = (h - title->h + 10) / 4 + 1;
        const bool finished = h - step < title->h + 10;
        SetDirty();
        if (finished) {
            h = title->h + 10;
            view->SetVisible(false);
        } else h -= step;
        return finished;
    }
    const int height = h + (oldHeight - h) / 4 + 1;
    h = height > oldHeight ? oldHeight : height;
    SetDirty();
    return height > oldHeight;
}

void __cdecl RollUp::ClampResize(Rect& rect, Rect::Handle handle)
{
    Window::ClampResize(rect, handle);
    if (rolled) rect.h = title->h + 10;
}

bool __cdecl RollUp::GetProperties(ConfigData& data, bool all) const
{
    data(kOldFrame) << oldFrame;
    data(kOldHeight) << oldHeight;
    return Window::GetProperties(data, all);
}

bool __cdecl RollUp::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    data(kOldFrame) >> oldFrame;
    data(kOldHeight) >> oldHeight;
    return Window::SetProperties(data, tree);
}

}  // namespace Jet::UI
