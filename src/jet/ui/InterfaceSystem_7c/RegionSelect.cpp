#include "RegionSelect.h"

#include "Dialog.h"
#include "EditBox.h"
#include "State.h"

#include <jet/Render2DCore.h>

#include <cfloat>
#include <cmath>

namespace Jet::UI {

const PString& SelectBase::GetName() const
{
    static const PString empty("");
    return empty;
}

float SelectBase::GetClosestHandle(const Mouse&, Rect::Handle&) { return FLT_MAX; }
ConfigData SelectBase::GetConfigItem() { return ConfigData(PString("")); }

RegionSelect::RegionSelect(Region* owner) : SelectBase(1), region(owner) {}
// 0x100f0 / 0x10130 copy both intrusive links and the box pointer verbatim.
RegionSelect::RegionSelect(const RegionSelect&) = default;
RegionSelect& RegionSelect::operator=(const RegionSelect&) = default;
RegionSelect::~RegionSelect() { delete box; }

Region* RegionSelect::GetRegion() const { return region; }
unsigned long RegionSelect::Id() { return static_cast<unsigned long>(reinterpret_cast<size_t>(region)); }
bool RegionSelect::IsDragging() const { return region->IsDragging(); }
bool RegionSelect::IsHilited() const { return region->IsHilited(); }
bool RegionSelect::IsDirty() const { return region->IsDirty(); }
bool RegionSelect::IsVisible() const { return region->IsVisible(); }

void RegionSelect::Select()
{
    region->SetSelected(true);
    Hilite();
}

void RegionSelect::Unselect()
{
    region->SetSelected(false);
    Unhilite();
}

int RegionSelect::Priority() const
{
    const Dialog* dialog = region->GetDialog();
    return dialog ? dialog->GetDepth() : 3000;
}

void RegionSelect::Hilite()
{
    region->SetHilited(true);
    if (!box) box = new SelectionBox(PString("Selection"), Priority(), true);
    box->SetRect(GetRect());
}

void RegionSelect::Unhilite()
{
    region->SetHilited(false);
    delete box;
    box = nullptr;
}

void RegionSelect::Reset() { region->ResetAnchor(); }
void RegionSelect::ToggleRelativeFlag(Rect::Handle handle) { region->ToggleRelativeFlag(handle); }

void RegionSelect::MoveDelta(const Point& delta)
{
    region->MoveDelta(delta);
    if (box) box->SetRect(GetRect());
}

bool RegionSelect::Del()
{
    if (region->IsSubControl() && !region->IsSubRemovable()) return false;
    if (Region* parent = region->GetParent()) parent->UnlinkControl(region);
    region->Terminate();
    return true;
}

void RegionSelect::UpdateBox()
{
    box->SetRect(GetRect());
    box->SetPriority(Priority());
}

void RegionSelect::OnDrag(bool dragging)
{
    if (!box) return;
    box->SetVisible(!dragging);
    if (!dragging) UpdateBox();
}

void RegionSelect::Resize(const Point& delta, Rect::Handle handle)
{
    region->Resize(delta, handle);
    region->UpdateRelativeFlags();
    if (auto* edit = dynamic_cast<EditBox*>(region)) edit->SetAutoExpand(false);
    if (box) UpdateBox();
}

void RegionSelect::OnAutoResize()
{
    if (box) box->SetRect(GetRect());
}

// Both Paint overloads only walk the parent offsets; the layer renders the selection.
void RegionSelect::Paint() { region->GetAbsPos(); }
void RegionSelect::Paint(Rect::Handle) { region->GetAbsPos(); }
Rect RegionSelect::GetRect() const { return region->GetAbsRect(); }

int RegionSelect::IsOverlaps(const Rect& other) const
{
    const Rect r = GetRect();
    const int dx = other.x > r.x ? r.x + r.w - other.x - 1 : other.x + other.w - r.x - 1;
    const int dy = other.y > r.y ? r.y + r.h - other.y - 1 : other.y + other.h - r.y - 1;
    return dx >= 0 && dy >= 0;
}

void RegionSelect::GetClosestHandleAt(float& distance, Rect::Handle& handle, const Point& mouse,
                                      const Point& point, Rect::Handle candidate)
{
    const unsigned dx = static_cast<unsigned>(point.x) - mouse.x;
    const unsigned dy = static_cast<unsigned>(point.y) - mouse.y;
    const int squared = static_cast<int>(dx * dx + dy * dy);
#if defined(_M_IX86)
    // Compare the unrounded x87 root against the last stored float (0x11a7c).
    float* best = &distance;
    bool closer;
    __asm {
        mov eax, best
        fild squared
        fsqrt
        fld dword ptr [eax]
        fcomip st, st(1)
        seta closer
        jbe done
        fst dword ptr [eax]
    done:
        fstp st(0)
    }
    if (closer) handle = candidate;
#else
    const double d = std::sqrt(static_cast<double>(squared));
    if (distance > d) {
        distance = static_cast<float>(d);
        handle = candidate;
    }
#endif
}

float RegionSelect::GetClosestHandle(const Mouse& mouse, Rect::Handle& handle)
{
    const Rect r = region->GetAbsRect();
    const int right = r.x + r.w - 1, bottom = r.y + r.h - 1;
    float distance = FLT_MAX;
    GetClosestHandleAt(distance, handle, mouse.pos, {right, bottom}, Rect::BottomRight);
    if (r.w <= 10 && r.h <= 10) return distance;
    GetClosestHandleAt(distance, handle, mouse.pos, {r.x, r.y}, Rect::TopLeft);
    GetClosestHandleAt(distance, handle, mouse.pos, {right, r.y}, Rect::TopRight);
    GetClosestHandleAt(distance, handle, mouse.pos, {r.x, bottom}, Rect::BottomLeft);
    if (r.w > 10) {
        const int x = r.x + r.w / 2;
        GetClosestHandleAt(distance, handle, mouse.pos, {x, r.y}, Rect::Top);
        GetClosestHandleAt(distance, handle, mouse.pos, {x, bottom}, Rect::Bottom);
    }
    if (r.h > 10) {
        const int y = r.y + r.h / 2;
        GetClosestHandleAt(distance, handle, mouse.pos, {r.x, y}, Rect::Left);
        GetClosestHandleAt(distance, handle, mouse.pos, {right, y}, Rect::Right);
    }
    return distance;
}

const PString& RegionSelect::GetName() const
{
    const PString& name = region->GetName();
    if (name.Text()) return name;
    static const PString fallback("Region");
    return fallback;
}

ConfigData RegionSelect::GetConfigItem()
{
    static const PString node("Node");
    ConfigData item(node);
    region->GetProperties(item, true);
    return item;
}

bool __cdecl RegionSelect::GetProperties(ConfigData& data, bool all) const
{
    return region->GetProperties(data, all);
}

bool __cdecl RegionSelect::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    const bool result = region->SetProperties(data, tree);
    region->RefreshConfig();
    return result;
}

}  // namespace Jet::UI
