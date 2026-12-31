#include "Region.h"
#include "Desktop.h"
#include "Dialog.h"
#include "RegionDisplay.h"
#include "State.h"

namespace Jet::UI {
namespace {

bool SameRect(const Rect& a, const Rect& b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

void MoveClamped(Region& region, Rect target, bool delta)
{
    region.ClampPos(target);
    if (SameRect(region, target)) return;
    if (!region.IsCanvas()) region.SetDirty();
    static_cast<Rect&>(region) = target;
    region.NewPos();
    if (!region.IsCanvas()) {
        if (delta) region.SetDirty(false);
        region.SetDirty();
    }
}

// The original switch ignores opposite edges and unknown handle bits.
bool ValidHandle(Rect::Handle handle)
{
    return static_cast<unsigned>(handle) <= Rect::BottomRight && (handle & 3) != 3;
}

int RelativeEdge(int extent, int offset, bool fixed)
{
    if (fixed) return extent - offset;
    return static_cast<int>(static_cast<unsigned>(extent) * offset) >> 10;
}

}  // namespace

void __cdecl Region::GetPos(int& outX, int& outY) const
{
    outX = x;
    outY = y;
}

void __cdecl Region::GetSize(int& width, int& height) const
{
    width = w;
    height = h;
}

void __cdecl Region::SetPos(int px, int py) { SetPos(Point{px, py}); }
void __cdecl Region::SetSize(int width, int height) { SetSize(Size{width, height}); }
void __cdecl Region::ResizeTo(int width, int height) { ResizeTo(Size{width, height}); }

void __cdecl Region::SetPos(const Point& pos)
{
    if (x == pos.x && y == pos.y) return;
    if (!canvas) SetDirty();
    x = pos.x;
    y = pos.y;
    if (!canvas) SetDirty();
    // 0x3e906 compares the static types Region* and Dialog, never the parent's dynamic type.
    if (canvas) canvas->SetPos(pos);
}

void __cdecl Region::Move(const Point& delta)
{
    MoveClamped(*this, {x + delta.x, y + delta.y, w, h}, true);
}

void __cdecl Region::MoveDelta(const Point& delta)
{
    MoveClamped(*this, {anchor.x + delta.x, anchor.y + delta.y, w, h}, true);
}

void __cdecl Region::MoveTo(const Point& pos)
{
    MoveClamped(*this, {pos.x, pos.y, w, h}, false);
}

void __cdecl Region::MoveToAbs(const Point& pos)
{
    const Rect parent = GetAbsParentRect();
    const Point target{pos.x - parent.x, pos.y - parent.y};
    if (x == target.x && y == target.y) return;
    if (!canvas) SetDirty();
    x = target.x;
    y = target.y;
    NewPos();
    if (!canvas) SetDirty();
}

void __cdecl Region::SetSize(const Size& size)
{
    if (w == size.w && h == size.h) return;
    if (size.w < w || size.h < h) {
        SetDirty();
        SetRegionClean();
    }
    w = size.w;
    h = size.h;
    SetDirty();
    if (canvas) canvas->Resize({w, h});
}

void __cdecl Region::ResizeTo(const Size& size)
{
    if (w == size.w && h == size.h) return;
    SetDirty();
    SetRegionClean();
    w = size.w;
    h = size.h;
    Newsize();
    SetDirty();
}

void __cdecl Region::Resize(const Size& delta)
{
    if (!delta.w && !delta.h) return;
    if (delta.w < 0 || delta.h < 0) {
        SetDirty();
        SetRegionClean();
    }
    w += delta.w;
    h += delta.h;
    Newsize();
    SetDirty();
}

void __cdecl Region::Resize(const Point& delta, Rect::Handle handle)
{
    Rect target = *this;
    if (ValidHandle(handle)) {
        if (handle & Rect::Left) {
            target.x = anchor.x + delta.x;
            target.w = anchor.w - delta.x;
        } else if (handle & Rect::Right) {
            target.w = anchor.w + delta.x;
        }
        if (handle & Rect::Top) {
            target.y = anchor.y + delta.y;
            target.h = anchor.h - delta.y;
        } else if (handle & Rect::Bottom) {
            target.h = anchor.h + delta.y;
        }
    }
    ClampResize(target, handle);
    if (SameRect(*this, target)) return;
    SetDirty();
    if (x != target.x || y != target.y) {
        x = target.x;
        y = target.y;
        NewPos();
    }
    if (w != target.w || h != target.h) {
        w = target.w;
        h = target.h;
        Newsize();
    }
    SetRegionClean();
    SetDirty();
}

void __cdecl Region::ClampPos(Rect& rect)
{
    if (!IsSubControl() && !(desktop->GetMouse().modifiers & 4)) {
        if (Dialog* dialog = GetDialog()) {
            Point pos{rect.x, rect.y};
            dialog->SnapXYToGrid(pos);
            rect.x = pos.x;
            rect.y = pos.y;
        }
    } else if (Region* parent = Parent()) {
        if (rect.x < 0) rect.x = 0;
        if (rect.y < 0) rect.y = 0;
        if (rect.x + rect.w - 1 > parent->w) rect.x = parent->w - rect.w;
        if (rect.y + rect.h - 1 > parent->h) rect.y = parent->h - rect.h;
    }
}

void __cdecl Region::ClampResize(Rect& rect, Rect::Handle handle)
{
    if (rect.w < 0) rect.w = 0;
    if (rect.h < 0) rect.h = 0;
    if (IsSubControl()) return;

    Region* parent = Parent();
    const Point origin = parent ? parent->GetAbsPos() : Point{};
    Dialog* dialog = GetDialog();
    if (!dialog || (desktop->GetMouse().modifiers & 4)) return;

    Point first{origin.x + rect.x, origin.y + rect.y};
    Point last{first.x + rect.w - 1, first.y + rect.h - 1};
    dialog->SnapXYToGrid(first);
    dialog->SnapXYToGrid(last);
    if (!ValidHandle(handle)) return;
    if (handle & Rect::Left) {
        rect.w -= first.x - origin.x - rect.x;
        rect.x = first.x - origin.x;
    } else if (handle & Rect::Right) {
        rect.w = last.x - origin.x - rect.x + 1;
    }
    if (handle & Rect::Top) {
        rect.h -= first.y - origin.y - rect.y;
        rect.y = first.y - origin.y;
    } else if (handle & Rect::Bottom) {
        rect.h = last.y - origin.y - rect.y + 1;
    }
}

Rect::Handle __cdecl Region::LookupResizeHandle(const Point& pos)
{
    const Point origin = GetAbsPos();
    const Point local{pos.x - origin.x, pos.y - origin.y};
    int handle = local.x < 5 ? Rect::Left : local.x > w - 5 ? Rect::Right : Rect::None;
    handle |= local.y < 5 ? Rect::Top : local.y > h - 5 ? Rect::Bottom : Rect::None;

    // Corner distances use the region's parent-space corners even after subtracting GetAbsPos().
    unsigned nearest = 10 * 10;
    auto corner = [&](int cx, int cy, Rect::Handle candidate) {
        const unsigned dx = static_cast<unsigned>(local.x) - cx;
        const unsigned dy = static_cast<unsigned>(local.y) - cy;
        const unsigned distance = dx * dx + dy * dy;
        if (distance < nearest) {
            nearest = distance;
            handle = candidate;
        }
    };
    corner(x, y, Rect::TopLeft);
    corner(x + w - 1, y, Rect::TopRight);
    corner(x, y + h - 1, Rect::BottomLeft);
    corner(x + w - 1, y + h - 1, Rect::BottomRight);
    return static_cast<Rect::Handle>(handle);
}

void __cdecl Region::Newsize()
{
    if (canvas) canvas->Resize({w, h});
    for (Region* child = Child(); child; child = child->Next()) {
        if (!child->IsRelative()) continue;
        const Rect& offsets = child->GetOffsRect();
        const int px = child->IsRelativeX() ? RelativeEdge(w, offsets.x, child->IsFixedX()) : child->x;
        const int py = child->IsRelativeY() ? RelativeEdge(h, offsets.y, child->IsFixedY()) : child->y;
        const int width = child->IsRelativeW() ? RelativeEdge(w, offsets.w, child->IsFixedW()) - px : child->w;
        const int height = child->IsRelativeH() ? RelativeEdge(h, offsets.h, child->IsFixedH()) - py : child->h;
        child->ResizeTo(Size{width, height});
        child->SetPos(Point{px, py});
    }
}

void __cdecl Region::ToggleRelativeFlag(Rect::Handle handle)
{
    if (IsSubControl()) return;
    switch (handle) {
    case Rect::Top:    IsRelativeY() ? ClearRelativeY() : SetFixedY(); break;
    case Rect::Bottom: IsRelativeH() ? ClearRelativeH() : SetFixedH(); break;
    case Rect::Left:   IsRelativeX() ? ClearRelativeX() : SetFixedX(); break;
    case Rect::Right:  IsRelativeW() ? ClearRelativeW() : SetFixedW(); break;
    default: break;
    }
}

void __cdecl Region::UpdateRelativeFlags()
{
    if (!Parent()) return;
    if (IsFixedX()) SetFixedX();
    if (IsFixedY()) SetFixedY();
    if (IsFixedW()) SetFixedW();
    if (IsFixedH()) SetFixedH();
}

}  // namespace Jet::UI
