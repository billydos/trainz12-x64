#include "State.h"
#include "Desktop.h"
#include "DragNDropState.h"
#include "Region.h"
#include "RegionSelect.h"
#include "../RectMath.h"

namespace Jet::UI {
namespace {

// 0x10011410 treats an empty span independently on each axis.
void Extend(int& start, int& size, int other, int extent)
{
    if (size <= 0) {
        start = other;
        size = extent;
    } else if (extent > 0) {
        const int end = start + size > other + extent ? start + size : other + extent;
        if (other < start) start = other;
        size = end - start;
    }
}

void Extend(Rect& bounds, const Rect& rect)
{
    Extend(bounds.x, bounds.w, rect.x, rect.w);
    Extend(bounds.y, bounds.h, rect.y, rect.h);
}

int Align(int mode, int start, int extent, int pos, int size)
{
    switch (mode) {
    case 1: return start;
    case 2: return start + extent / 2 - size / 2;
    case 3: return start + extent - 1 - size;
    default: return pos;
    }
}

Region* RegionById(SelectBase* item)
{
    // Slot 10 returns the region address on Win32; unsigned long cannot hold a Win64 pointer.
    if constexpr (sizeof(Region*) > sizeof(unsigned long))
        return static_cast<RegionSelect*>(item)->GetRegion();
    return reinterpret_cast<Region*>(item->Id());
}

}  // namespace

void __cdecl State::Select_Unselect()
{
    while (auto* item = selectedList.First()) {
        selectedList.Remove(item);
        item->Unhilite();
        item->Unselect();
        delete item;
    }
    hSelection = nullptr;
    hPos = {};
}

void __cdecl State::Select_Select()
{
    while (auto* item = selectingList.First()) {
        selectingList.Remove(item);
        item->Select();
        selectedList.Add(item);
    }
    while (auto* pending = unselectingList.First()) {
        unselectingList.Remove(pending);
        // 0x10010291 detaches the pending node but destroys only the matching selection.
        for (auto* item = selectedList.First(); item; item = selectedList.Next(item)) {
            const auto id = pending->Id();
            if (item->Id() != id) continue;
            if (item == hSelection) hSelection = nullptr;
            item->Unselect();
            selectedList.Remove(item);
            delete item;
            break;
        }
    }
}

void __cdecl State::Select_Reset()
{
    selectingList.Clear();
    unselectingList.Clear();
    Select_Unselect();
}

void __cdecl State::Select_SetVisible(bool visible)
{
    for (auto* item = selectedList.First(); item; item = selectedList.Next(item)) {
        if (visible) item->Hilite();
        else item->Unhilite();
    }
}

void __cdecl State::Select_Update()
{
    while (auto* item = selectingList.First()) {
        selectingList.Remove(item);
        item->Unhilite();
        delete item;
    }
    while (auto* item = unselectingList.First()) {
        unselectingList.Remove(item);
        item->Hilite();
        delete item;
    }
    Select_UpdateRegions();
    Select_UpdateUBITs();
}

void __cdecl State::Select_Update(Region* region)
{
    if (!region) return;
    auto* item = new RegionSelect(region);
    if (region->IsSelected()) {
        item->Unhilite();
        unselectingList.Add(item);
    } else {
        item->Hilite();
        selectingList.Add(item);
    }
}

void __cdecl State::Select_UpdateRegions()
{
    Select_UpdateRegions(First(), GetDesktopRect());
}

void __cdecl State::Select_UpdateRegions(Region* region, const Rect& parent)
{
    for (; region; region = region->Next()) {
        if (region->IsDeleted() || !region->IsEditable()) continue;
        const Rect clip = Intersect(parent, {parent.x + region->x, parent.y + region->y, region->w, region->h});
        if (clip.w <= 0 || clip.h <= 0) continue;
        if (auto* child = region->FirstChild()) Select_UpdateRegions(child, clip);
        if (!region->IsEvents() || region->IsSubControl() || !Select_IsVisible(region)) continue;
        if (clip.x > selectionRect.x && clip.x + clip.w < selectionRect.x + selectionRect.w &&
            clip.y > selectionRect.y && clip.y + clip.h < selectionRect.y + selectionRect.h)
            Select_Update(region);
    }
}

void __cdecl State::PrePaint()
{
    for (auto* item = selectedList.First(); item;) {
        auto* next = selectedList.Next(item);
        if (!item->IsVisible()) {
            item->Unhilite();
            item->Unselect();
            selectedList.Remove(item);
            delete item;
        }
        item = next;
    }
}

void __cdecl State::Paint()
{
    if (!handlesActive) return;
    const auto paint = [](SelectBase* item) {
        if (item == hSelection) item->Paint(hPos);
        else item->Paint();
    };
    for (auto* item = selectedList.First(); item; item = selectedList.Next(item))
        if (!item->IsDragging() && item->IsHilited()) paint(item);
    for (auto* item = selectingList.First(); item; item = selectingList.Next(item)) paint(item);
}

void __cdecl State::Select_Del()
{
    for (auto* item = selectedList.First(); item;) {
        if (!item->Del()) {
            item = selectedList.Next(item);
            continue;
        }
        item->Unhilite();
        item->Unselect();
        auto* next = selectedList.Next(item);
        if (item == hSelection) hSelection = nullptr;
        selectedList.Remove(item);
        delete item;
        item = next;
    }
}

void __cdecl State::Select_Parent()
{
    for (auto* item = selectedList.First(); item; item = selectedList.Next(item)) {
        if (item->type != 1) continue;
        auto* region = RegionById(item);
        Select_Update(region);
        Select_Update(region->Parent());
    }
    Select_Select();
}

void __cdecl State::Select_Clone()
{
    for (auto* item = selectedList.First(); item; item = selectedList.Next(item)) item->Clone();
}

void __cdecl State::Select_OnDrag(bool dragging)
{
    for (auto* item = selectedList.First(); item; item = selectedList.Next(item)) item->OnDrag(dragging);
}

void __cdecl State::Select_Cut()
{
    Select_Copy();
    Select_Del();
}

void __cdecl State::Select_Copy()
{
    auto* first = selectedList.First();
    if (!first) return;
    clipboard.Clear();
    Rect bounds = first->GetRect();
    for (auto* item = selectedList.Next(first); item; item = selectedList.Next(item)) Extend(bounds, item->GetRect());
    const Point center{bounds.x + bounds.w / 2, bounds.y + bounds.h / 2};
    for (auto* item = selectedList.First(); item; item = selectedList.Next(item)) {
        const Rect rect = item->GetRect();
        clipboard.Add(new ClipboardItem(item->GetConfigItem(), {center.x - rect.x, center.y - rect.y}));
    }
}

void __cdecl State::Select_Paste()
{
    bool pasted = false;
    for (auto* item = clipboard.First(); item; item = clipboard.Next(item)) {
        if (auto* region = CreateControl(item->data, false)) {
            const Mouse& mouse = GetMouse();
            if (!pasted) Select_Reset();
            pasted = true;
            Add(region, nullptr);
            region->InitGraphics();
            region->InitMissingGraphics();
            region->InitAll();
            region->SetSelected(false);
            region->SetHilited(false);
            region->MoveToAbs({mouse.pos.x - item->offset.x, mouse.pos.y - item->offset.y});
            Select_Update(region);
            region->SetVisible(true);
            region->anchor = *region;
        }
        // 0x10010D0D writes even entries that failed to create a control.
        auto* root = new ConfigData(PString(""));
        *root << new ConfigData(item->data);
        ConfigParser(root).Save("test.txt", false, 0);
    }
    if (pasted) {
        Select_Select();
        auto* drag = static_cast<DragNDropState*>(desktop->FindState(PString("DragNDrop")));
        drag->Open(selectedList, true);
        ResetMouseDelta();
    }
}

void __cdecl State::I_SelectChildren(Region* region)
{
    for (; region; region = region->Next()) {
        if (region->IsSelected()) continue;
        if (region->IsSubControl()) I_SelectChildren(region->FirstChild());
        else selectingList.Add(new RegionSelect(region));
    }
}

void __cdecl State::Select_SelectAll()
{
    auto* item = selectedList.First();
    if (!item || item->type != 1) return;
    if (auto* child = RegionById(item)->FirstChild()) {
        I_SelectChildren(child);
        Select_Select();
    }
}

void __cdecl State::Select_BringToFront()
{
    for (auto* item = selectedList.First(); item; item = selectedList.Next(item))
        if (item->type == 1) static_cast<RegionSelect*>(item)->GetRegion()->BringToFront();
}

void __cdecl State::Select_SetAlignment(int vertical, int horizontal)
{
    Rect bounds{};
    for (auto* item = selectedList.First(); item; item = selectedList.Next(item))
        if (item->type == 1) Extend(bounds, static_cast<RegionSelect*>(item)->GetRegion()->GetAbsRect());
    for (auto* item = selectedList.First(); item; item = selectedList.Next(item)) {
        if (item->type != 1) continue;
        auto* region = static_cast<RegionSelect*>(item)->GetRegion();
        const Point pos = region->GetAbsPos();
        region->MoveToAbs({Align(horizontal, bounds.x, bounds.w, pos.x, region->w),
                           Align(vertical, bounds.y, bounds.h, pos.y, region->h)});
    }
}

bool __cdecl State::Select_IsVisible(Region* region)
{
    for (; region; region = region->Parent())
        if (!region->IsVisible()) return false;
    return true;
}

void __cdecl State::Select_OnAutoResize(Region* region)
{
    for (auto* item = selectedList.First(); item; item = selectedList.Next(item)) {
        if (item->type == 1 && RegionById(item) == region) {
            item->OnAutoResize();
            return;
        }
    }
}

}  // namespace Jet::UI
