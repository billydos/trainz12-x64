#include "State.h"
#include "Desktop.h"
#include "Region.h"
#include "RegionSelect.h"
#include <jet/Render2DCore.h>

namespace Jet::UI {

Region* __cdecl State::First() const { return desktop->context->regions.First(); }
Region* __cdecl State::Last() const { return desktop->context->regions.Last(); }

Dialog* __cdecl State::LoadDialog(const char* path, bool flag) { return desktop->LoadDialog(path, flag, false); }
bool __cdecl State::SaveDialog(Dialog* dialog) { return desktop->SaveDialog(dialog); }

static void RefreshMouse(Desktop* desktop)
{
    if (State* active = desktop->GetState()) {
        active->Refresh();
        active->Moved(desktop->mouse, Point{});
    }
}

void __cdecl State::Add(Region* region, Region* parent)
{
    desktop->context->regions.Add(region, parent);
    RefreshMouse(desktop);
}

// The State exports use the opposite order to the intrusive tree (0x481e0, 0x48240).
void __cdecl State::InsertAfter(Region* region, Region* anchor)
{
    desktop->context->regions.InsertBefore(region, anchor);
    RefreshMouse(desktop);
}

void __cdecl State::InsertBefore(Region* region, Region* anchor)
{
    desktop->context->regions.InsertAfter(region, anchor);
    RefreshMouse(desktop);
}

void __cdecl State::Free(Region* region) { desktop->Free(region); }

const Rect __cdecl State::GetDesktopRect() const
{
    return {0, 0, desktop->context->width, desktop->context->height};
}

const Mouse& __cdecl State::GetMouse() const { return desktop->GetMouse(); }

Region* __cdecl State::CreateControl(const ConfigData& data, bool flag)
{
    return Desktop::CreateControl(data, flag);
}

void __cdecl State::SetMouseLock(bool lock) { desktop->SetMouseLock(lock); }
Desktop* __cdecl State::GetDesktop() const { return desktop; }
void __cdecl State::AddDialog(Dialog* dialog) { desktop->AddDialog(dialog); }

void __cdecl State::UpdateInterfaceArea(OptimalRects& area)
{
    for (auto* item = selectedList.First(); item; item = selectedList.Next(item)) {
        if (item->type != 1) continue;
        const Rect r = static_cast<RegionSelect*>(item)->GetRegion()->GetAbsRect();
        const int w = r.w > 1 ? 1 : r.w;
        const int h = r.h > 1 ? 1 : r.h;
        area.Invalidate({r.x, r.y, r.w, h});
        area.Invalidate({r.x, r.y, w, r.h});
        area.Invalidate({r.x + (r.w - w), r.y, w, r.h});
        area.Invalidate({r.x, r.y + (r.h - h), r.w, h});
    }
}

void __cdecl State::CheckVisible()
{
    if (!Select_IsVisible(keyFocus)) SetKeyFocus(nullptr);
    auto check = [this](FocusStack& stack) {
        if (!Select_IsVisible(stack.object)) {
            stack.Change(nullptr);
            if (stack.flags & 1) stack.flags |= 2;
        }
    };
    check(focus);
    check(left);
    check(right);
}

void __cdecl State::Invalidate(Region* region)
{
    if (hSelection && hSelection->Id() == static_cast<unsigned long>(reinterpret_cast<size_t>(region))) {
        hSelection = nullptr;
        hPos = {};
    }
    State::CheckFocus(region);
}

void __cdecl State::LoadToolTips(const PString& path) { toolTips = LoadDialog(path.Text(), false); }

bool __cdecl State::MouseActive()
{
    if (focus.object) return true;
    for (Region* region = Last(); region; region = region->Prev()) {
        if (region->IsVisible() && region->IsEvents()) return true;
    }
    return false;
}

const PString& __cdecl State::GetName() const { return name; }

void __cdecl State::SetSelection(bool enabled)
{
    if (enabled) {
        selectionLayer = new SelectionBox(PString("SelectionBox"), 2800, true);
        selectionLayer->SetRect(selectionRect);
    } else {
        delete selectionLayer;
        selectionLayer = nullptr;
    }
    selectionFlags = (selectionFlags & ~1) | static_cast<int>(enabled);
}

bool __cdecl State::GetForceEventContinue() { return forceEventContinue; }
void __cdecl State::SetForceEventContinue(bool value) { forceEventContinue = value; }

}  // namespace Jet::UI
