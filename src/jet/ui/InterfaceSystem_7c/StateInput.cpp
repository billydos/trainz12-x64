#include "State.h"
#include "Desktop.h"
#include "Dialog.h"
#include "RegionSelect.h"
#include <jet/KernelStandard.h>
#include <jet/Render2DCore.h>
#include <cstdlib>

namespace Jet::UI {

void __cdecl State::Open(const Mouse& mouse, State* from)
{
    previous = from;
    focus.Reset();
    left.Reset();
    right.Reset();
    keyFocus = nullptr;
    Moved(mouse, {});
}

void __cdecl State::Moved(const Mouse& mouse, const Point& delta)
{
    deltaPos.x += delta.x;
    deltaPos.y += delta.y;
    if (IsSelection()) {
        selectionRect = {mouse.pos.x - (deltaPos.x > 0 ? deltaPos.x : 0),
                         mouse.pos.y - (deltaPos.y > 0 ? deltaPos.y : 0),
                         std::abs(deltaPos.x), std::abs(deltaPos.y)};
        selectionLayer->SetRect(selectionRect);
        Select_Update();
    }
    UpdateToolTips();
}

void __cdecl State::LUp(const Mouse&)
{
    left.Set(focus.object);
    left.flags |= 1;
    if (IsSelection()) {
        selectionRect = {};
        Select_Select();
        delete selectionLayer;
        selectionLayer = nullptr;
        selectionFlags &= ~1;
    }
}

void __cdecl State::LDown(const Mouse&)
{
    ResetDelta();
    timeLDown = Time::Ms();
}

void __cdecl State::RUp(const Mouse&)
{
    right.Set(focus.object);
    right.flags |= 1;
}

void __cdecl State::UpdateAutomatic(const Mouse& mouse)
{
    const int elapsed = static_cast<int>(Time::Ms() - timeLDown);
    if ((hSelection && !(mouse.modifiers & 4)) || IsSelection() || !IsAutoSelection() || !(mouse.buttons & 1))
        return;

    const int threshold = 26 - elapsed / 20;
    if (elapsed > 500 || std::abs(deltaPos.x) > threshold || std::abs(deltaPos.y) > threshold)
        SetSelection(true);
}

void __cdecl State::CheckFocus(Region* region)
{
    auto check = [region](FocusStack& path) {
        if (path.object && (path.object == region || path.object->IsChildOf(region))) {
            path.Change(nullptr);
            if (path.flags & 1) path.flags |= 2;
        }
    };
    check(focus);
    check(left);
    check(right);
}

void __cdecl State::CheckKeyFocus(Region* region)
{
    Region* end = region->Next();
    for (Region* current = region; current; current = current->Walk()) {
        if (current == keyFocus) {
            SetKeyFocus(region->Parent());
            return;
        }
        if (current == end) return;
    }
}

void __cdecl State::MonoStats(Console& console)
{
    auto printFocus = [&console](const char* label, Region* region) {
        if (!region) {
            console.Printf("%s: None\n", label);
            return;
        }
        const char* id = region->GetName().Text();
        const PString type = region->GetTypeName();
        console.Printf("%s: Type(%s) Name(%s)\n", label, type.Text() ? type.Text() : "Unknown", id ? id : "Unknown");
    };
    printFocus("Focus    ", focus.object);
    printFocus("Key Focus", keyFocus);

    auto printList = [&console](const char* label, const DLList<SelectBase>& list) {
        console.Printf("%s", label);
        for (auto* item = list.first; item; item = list.Next(item)) {
            if (const char* text = item->GetName().Text()) console.Printf(item->next ? "%s," : "%s", text);
        }
    };
    printList("Selected   : ", selectedList);
    printList("\nUnselecting: ", unselectingList);
    printList("\nSelecting  : ", selectingList);
    console.Print("\n");
    if (focus.object) {
        for (Region** path = GetStack(); *path; --path) (*path)->Dump(console);
    }
}

void __cdecl State::SetFocus(Region* region) { focus.Change(region); }

void FocusStack::Change(Region* region)
{
    if (object == region) return;

    // Both callbacks walk towards the leaf. Keep the old path alive while installing the new one.
    decltype(stack) old;
    Region** lost = nullptr;
    if (top) {
        lost = old + (top - stack);
        for (Region** p = stack; p <= top; ++p) old[p - stack] = *p;
    }
    Set(region);
    Region** gained = top;
    while (lost && gained && *lost && *lost == *gained) {
        --lost;
        --gained;
    }
    if (lost && *lost) (*lost)->LostFocus(lost - 1);
    if (gained && *gained) (*gained)->GotFocus(gained - 1);
}

void __cdecl State::SetKeyFocus(Region* region)
{
    if (region && !region->IsAcceptKeyFocus()) return;
    if (keyFocus) {
        keyFocus->LostKeyFocus();
        keyFocus->SetKeyFocus(false);
    }
    keyFocus = region;
    if (region) {
        region->SetKeyFocus(true);
        keyFocus->GotKeyFocus();
    }
}

void __cdecl State::Refresh() { flags |= 1; }

void __cdecl State::ResetAll()
{
    for (auto* item = selectedList.first; item; item = selectedList.Next(item)) item->Reset();
}

bool __cdecl State::KeyDown(KeyboardEvent event)
{
    for (Region* region = keyFocus; region; region = region->Parent()) {
        if (region->KeyPress(event) || CheckHotKeys(region->GetHotKeys(), event)) return true;
        if (dynamic_cast<Dialog*>(region)) {
            if (region->IsEvents()) return true;
            break;
        }
    }
    for (Region* region = Last(); region; region = region->Prev()) {
        if (!region->IsVisible()) continue;
        if (CheckHotKeys(region->GetHotKeys(), event)) return true;
        if (region->IsEvents()) break;
    }
    return CheckHotKeys(keys, event) || CheckDesktopHotKeys(event) || keyFocus != nullptr;
}

bool __cdecl State::CharInput(CharEvent event) { return keyFocus && keyFocus->CharInput(event); }

Region* __cdecl State::FindRegionAt(const Point& point, unsigned long mask)
{
    return desktop->FindRegionAt(point, mask);
}

} // namespace Jet::UI
