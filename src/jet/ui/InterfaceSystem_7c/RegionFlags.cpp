#include "Region.h"
#include "Desktop.h"

namespace Jet::UI {

void __cdecl Region::SetDefaultGraphics(const PString& suffix)
{
    PString key(suffix);
    key.node = PString::Cache()->Ins(key.node, reinterpret_cast<const unsigned char*>("Default"), 0);
    defaultGraphics = key;
}

const PString& __cdecl Region::GetDefaultGraphics() const { return defaultGraphics; }
void __cdecl Region::SetName(const PString& value) { name = value; }
const PString& __cdecl Region::GetToolTip() { return toolTip; }
const PString& __cdecl Region::GetName() const { return name; }
void __cdecl Region::SetToolTip(const PString& value) { toolTip = value; }
const HotKeyList& __cdecl Region::GetHotKeys() const { return hotKeys; }
unsigned long __cdecl Region::GetId() const { return id; }
void __cdecl Region::SetId(unsigned long value) const { id = value; }
bool __cdecl Region::IsClassType(const type_info& type) const { return typeid(*this) == type; }
void __cdecl Region::SetDesktop(Desktop* value) { desktop = value; }
Desktop* __cdecl Region::GetDesktop() { return desktop; }
InterfaceSystem* __cdecl Region::GetInterfaceSystem() { return desktop; }
bool __cdecl Region::IsCanvas() const { return canvas != nullptr; }

void __cdecl Region::SetMask(Image& image)
{
    mask = image;
    SetMasked(true);
}

Region* __cdecl Region::Next() const { return static_cast<Region*>(next); }
Region* __cdecl Region::Prev() const { return static_cast<Region*>(prev); }
Region* __cdecl Region::FirstChild() const { return static_cast<Region*>(firstChild); }
Region* __cdecl Region::LastChild() const { return static_cast<Region*>(lastChild); }
Region* __cdecl Region::Child() const { return FirstChild(); }
Region* __cdecl Region::Parent() const { return static_cast<Region*>(parent); }
Region* __cdecl Region::GetParent() const { return Parent(); }
Region* __cdecl Region::Walk() const { return static_cast<Region*>(DLTreeNode::Walk()); }

Region* __cdecl Region::FirstNonDeletedChild() const
{
    Region* child = FirstChild();
    return child && child->IsDeleted() ? child->NextNonDeleted() : child;
}

Region* __cdecl Region::NextNonDeleted() const
{
    Region* sibling = Next();
    while (sibling && sibling->IsDeleted()) sibling = sibling->Next();
    return sibling;
}

const Rect __cdecl Region::GetAbsRect() const
{
    const int width = w, height = h;
    const Point pos = GetAbsPos();
    return {pos.x, pos.y, width, height};
}

Point __cdecl Region::GetPosOffs() const { return {0, 0}; }
void __cdecl Region::ResetAnchor() { anchor = *this; }
Rect& __cdecl Region::GetOffsRect() { return relative.offsets; }
void __cdecl Region::ClearRelative() { relative.active = 0; }
bool __cdecl Region::IsRelative() const { return relative.active != 0; }

// Clearing an axis disables it without discarding its fixed mode or saved offset.
#define RELATIVE_AXIS(Axis, field, bit) \
    void __cdecl Region::ClearRelative##Axis() { relative.active &= ~bit; } \
    bool __cdecl Region::IsRelative##Axis() const { return (relative.active & bit) != 0; } \
    bool __cdecl Region::IsFixed##Axis() const { return (relative.fixed & bit) != 0; } \
    void __cdecl Region::SetRelative##Axis(bool fixed, int offset) \
    { \
        relative.active |= bit; \
        if (fixed) relative.fixed |= bit; \
        else relative.fixed &= ~bit; \
        relative.offsets.field = offset; \
    }

RELATIVE_AXIS(X, x, 1)
RELATIVE_AXIS(Y, y, 2)
RELATIVE_AXIS(W, w, 4)
RELATIVE_AXIS(H, h, 8)
#undef RELATIVE_AXIS

// W and H store the right and bottom edges, not the dimensions.
void __cdecl Region::SetFixedX() { SetRelativeX(true, Parent()->w - x); }
void __cdecl Region::SetFixedY() { SetRelativeY(true, Parent()->h - y); }
void __cdecl Region::SetFixedW() { SetRelativeW(true, Parent()->w - w - x); }
void __cdecl Region::SetFixedH() { SetRelativeH(true, Parent()->h - h - y); }
void __cdecl Region::SetRelativeX() { SetRelativeX(false, (x << 10) / Parent()->w); }
void __cdecl Region::SetRelativeY() { SetRelativeY(false, (y << 10) / Parent()->h); }
void __cdecl Region::SetRelativeW() { SetRelativeW(false, ((w + x) << 10) / Parent()->w); }
void __cdecl Region::SetRelativeH() { SetRelativeH(false, ((h + y) << 10) / Parent()->h); }

void __cdecl Region::SetFixed()
{
    SetFixedX();
    SetFixedY();
    SetFixedW();
    SetFixedH();
}

void __cdecl Region::SetRelative()
{
    SetRelativeX();
    SetRelativeY();
    SetRelativeW();
    SetRelativeH();
}

#define REGION_SETTER(method, word, bit) \
    void __cdecl Region::Set##method(bool value) { if (value) word |= bit; else word &= ~bit; }
#define REGION_FLAG(word, bit) \
    REGION_SETTER(bit, word, bit) \
    bool __cdecl Region::Is##bit() const { return (word & bit) != 0; }

REGION_FLAG(flags, Sticky)
REGION_FLAG(flags, RepeatLeft)
REGION_FLAG(flags, FastLeft)
REGION_FLAG(flags, RepeatRight)
REGION_FLAG(flags, FastRight)
REGION_FLAG(flags, KeyFocus)
REGION_FLAG(flags, Focus)
REGION_FLAG(flags, MoveEvents)
REGION_FLAG(flags, DeltaEvents)
REGION_FLAG(flags, LeftClick)
REGION_FLAG(flags, RightClick)
REGION_FLAG(flags, TabStop)
REGION_FLAG(flags, Events)
REGION_FLAG(flags, Selected)
REGION_FLAG(flags, Deleted)
REGION_FLAG(flags, Masked)
REGION_FLAG(flags, SubControl)
REGION_FLAG(flags, Draggable)
REGION_FLAG(flags, Droppable)
REGION_FLAG(flags, Dragging)
REGION_FLAG(flags, Editable)
REGION_FLAG(flags, Hilited)
REGION_FLAG(flags, ListNode)
REGION_FLAG(flags, ListNodeOpen)
REGION_FLAG(flags, ListSelected)
REGION_FLAG(flags, SubMovable)
REGION_FLAG(flags, SubRemovable)
REGION_FLAG(flags2, Drawn)
REGION_FLAG(flags2, Busy)
REGION_FLAG(flags2, NewsizeLock)
REGION_FLAG(flags2, Shadow)
REGION_SETTER(Redraw, flags, Dirty)
REGION_SETTER(VisibleFlag, flags, Visible)
REGION_SETTER(Transparent, flags, Transparent)
#undef REGION_FLAG
#undef REGION_SETTER

bool __cdecl Region::IsVisible() const { return (flags & Visible) != 0; }
bool __cdecl Region::IsDirty() const { return (flags & Dirty) != 0; }
bool __cdecl Region::IsDisabled() const { return (flags & Disabled) != 0; }
bool __cdecl Region::IsStippled() const { return (flags & Stippled) != 0; }
bool __cdecl Region::IsEditHidden() const { return (flags2 & EditHidden) != 0; }
bool __cdecl Region::IsAcceptKeyFocus() const { return (flags2 & RejectKeyFocus) == 0; }
void __cdecl Region::SetRegionClean() { SetRedraw(false); }

void __cdecl Region::ForceDirty()
{
    if (w > 0 && h > 0 && !IsDrawn()) SetRegionDirty();
}

void __cdecl Region::SetDirty()
{
    if (w > 0 && h > 0 && !IsDirty() && IsDrawn()) SetRegionDirty();
}

void __cdecl Region::SetDirty(bool value)
{
    if (value) SetDirty();
    else SetRegionClean();
}

} // namespace Jet::UI
