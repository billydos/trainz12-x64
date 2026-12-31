#include "NormalState.h"
#include "Desktop.h"
#include "DragNDropState.h"
#include "Region.h"
#include <jet/KernelStandard.h>

namespace Jet::UI {

NormalState::NormalState() : State(PString("Normal")) {}

void __cdecl NormalState::Open(const Mouse& mouse, State* from)
{
    State::Open(mouse, from);
}

void __cdecl NormalState::Close(const Mouse&, State*)
{
    SetFocus(nullptr);
}

void __cdecl NormalState::Delta(const Mouse&, const Point& delta)
{
    if (focus.object && !focus.object->IsDisabled()) GetParent()->Delta(GetStack(), delta);
}

void __cdecl NormalState::Moved(const Mouse& mouse, const Point& delta)
{
    State::Moved(mouse, delta);
    Region* hit = FindRegionAt(mouse.pos, 1);
    const bool held = (mouse.buttons & 3) != 0;
    if (!focus.object) {
        if (hit && !(held && IsSticky())) SetFocus(hit);
    } else if (focus.object != hit && !(held && focus.object->IsSticky())) {
        SetFocus(hit);
    } else {
        // A sticky control keeps the path while the pointer leaves and re-enters it.
        if (focus.object == hit) {
            if (!focus.object->IsFocus()) {
                GetParent()->GotFocus(GetStack());
                focus.object->SetFocus(true);
            }
        } else if (focus.object->IsFocus()) {
            focus.object->SetFocus(false);
            GetParent()->LostFocus(GetStack());
        }
        if (!focus.object->IsDisabled()) {
            if (focus.object->IsMoveEvents()) GetParent()->Move(GetStack(), mouse.pos);
            if (focus.object->IsDeltaEvents()) GetParent()->Delta(GetStack(), deltaPos);
        }
    }
    if (!focus.object) BackgroundMoved(mouse, delta);
}

void __cdecl NormalState::LDown(const Mouse& mouse)
{
    State::LDown(mouse);
    if (!focus.object) return BackgroundLDown(mouse);
    if (focus.object->IsDisabled()) return;

    Region* main = focus.object->GetMainControl();
    if (!keyFocus || (keyFocus != main && !keyFocus->IsChildOf(main))) SetKeyFocus(main);
    if (!focus.object->IsLeftClick()) return;
    if (focus.object->IsRepeatLeft()) repeatTime = Time::Ms() + 400;
    GetParent()->LDown(GetStack(), mouse.pos);
}

void __cdecl NormalState::LUp(const Mouse& mouse)
{
    State::LUp(mouse);
    if (!focus.object) return BackgroundLUp(mouse);
    if (focus.object->IsDisabled()) return;
    Region* hit = FindRegionAt(mouse.pos, 1);
    if (focus.object->IsLeftClick()) GetParent()->LUp(GetStack(), mouse.pos, focus.object == hit);
    if (focus.object != hit) SetFocus(hit);
}

void __cdecl NormalState::RDown(const Mouse& mouse)
{
    if (!focus.object) return BackgroundRDown(mouse);
    if (focus.object->IsDisabled()) return;
    ResetDelta();
    if (!focus.object->IsRightClick()) return;
    if (focus.object->IsRepeatRight()) repeatTime = Time::Ms() + 400;
    GetParent()->RDown(GetStack(), mouse.pos);
}

void __cdecl NormalState::RUp(const Mouse& mouse)
{
    State::RUp(mouse);
    if (!focus.object) return BackgroundRUp(mouse);
    if (focus.object->IsDisabled()) return;
    Region* hit = FindRegionAt(mouse.pos, 1);
    if (focus.object->IsRightClick()) GetParent()->RUp(GetStack(), mouse.pos);
    if (focus.object != hit) SetFocus(hit);
}

void __cdecl NormalState::UpdateAutomatic(const Mouse& mouse)
{
    if (!focus.object || focus.object->IsDisabled()) {
        State::UpdateAutomatic(mouse);
        return BackgroundUpdateAutomatic(mouse);
    }

    // Both buttons use one repeat deadline. Fast mode bypasses it altogether.
    auto repeatDue = [this] {
        if (Time::Ms() <= repeatTime) return false;
        repeatTime = Time::Ms() + 40;
        return true;
    };
    if ((mouse.buttons & 1) && focus.object->IsLeftClick() &&
        (focus.object->IsFastLeft() || (focus.object->IsRepeatLeft() && repeatDue())))
        GetParent()->LDown(GetStack(), mouse.pos);
    if ((mouse.buttons & 2) && focus.object->IsRightClick() &&
        (focus.object->IsFastRight() || (focus.object->IsRepeatRight() && repeatDue())))
        GetParent()->RDown(GetStack(), mouse.pos);
}

// Release saves a path independently of current focus. If invalidated before
// the click, consume it rather than dispatching it to the background.
static bool CanClick(FocusStack& path)
{
    const bool cancelled = (path.flags & 2) != 0;
    path.flags &= ~3;
    return !cancelled && (!path.object || !path.object->IsDisabled());
}

void __cdecl NormalState::LClick(const Mouse& mouse)
{
    if (!CanClick(left)) return;
    if (!left.object) return BackgroundLClick(mouse);
    if (left.object->IsLeftClick()) (*left.top)->LClick(left.top - 1, mouse.pos);
}

void __cdecl NormalState::DoubleLClick(const Mouse& mouse)
{
    if (!CanClick(left)) return;
    if (!left.object) return BackgroundDoubleLClick(mouse);
    if (left.object->IsLeftClick()) (*left.top)->DoubleLClick(left.top - 1, mouse.pos);
}

void __cdecl NormalState::RClick(const Mouse& mouse)
{
    if (!CanClick(right)) return;
    if (!right.object) return BackgroundRClick(mouse);
    if (right.object->IsRightClick()) (*right.top)->RClick(right.top - 1, mouse.pos);
}

void __cdecl NormalState::DoubleRClick(const Mouse& mouse)
{
    if (!CanClick(right)) return;
    if (!right.object) return BackgroundDoubleRClick(mouse);
    if (right.object->IsRightClick()) (*right.top)->DoubleRClick(right.top - 1, mouse.pos);
}

Region* __cdecl NormalState::FindDragObject(Region* region)
{
    while (region && !region->IsDraggable()) region = region->Parent();
    return region;
}

void __cdecl NormalState::LDragBegin(const Point& point)
{
    Region* hit = FindRegionAt(point, 1);
    if (!hit) return;
    Region* source = FindDragObject(hit);
    if (!source) return;
    if (DNDPack* pack = source->Drag(GetMouse())) {
        auto* drag = static_cast<DragNDropState*>(desktop->FindState(PString("DragNDrop")));
        drag->Open(pack);
    }
}

} // namespace Jet::UI
