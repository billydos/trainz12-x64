#include "DragNDropState.h"
#include "DND.h"
#include "Desktop.h"
#include "Dialog.h"

namespace Jet::UI {

DragNDropState::DragNDropState() : State(PString("DragNDrop")) {}
DragNDropState::~DragNDropState() = default;

void __cdecl DragNDropState::Init()
{
    keys.Append({0x003f0080}, GetCallback(PString("DoNull")));
}

void __cdecl DragNDropState::Open(Region* region, bool terminateOnAbort)
{
    Open(new DNDControlsPack(region, terminateOnAbort));
}

void __cdecl DragNDropState::Open(const DLList<SelectBase>& selection, bool terminateOnAbort)
{
    pack = new DNDControlsPack(selection, terminateOnAbort);
    StartDrag();
}

void __cdecl DragNDropState::Open(DNDPack* payload)
{
    pack = payload;
    valid = false;
    StartDrag();
}

void DragNDropState::StartDrag()
{
    desktop->SetState(this);
    // SetState calls the virtual Open on a transition. Probe again even when already active.
    SetDragFocus(FindDropObject(desktop->GetMouse().pos));
    startFrame = frame;
}

void __cdecl DragNDropState::Open(const Mouse& mouse, State* from)
{
    // The base sees the saved state from the preceding drag, not the incoming one.
    State::Open(mouse, returnState);
    returnState = from;
    SetDragFocus(FindDropObject(mouse.pos));
    valid = false;
    startFrame = frame;
}

Region* __cdecl DragNDropState::FindDropObject(const Point& pos)
{
    Region* region = FindRegionAt(pos, 2);
    while (region && (!region->IsDroppable() || region->IsSubControl())) region = region->Parent();
    // Once a drop site is found, any ancestor can accept a rejected pack.
    while (region && !region->DragGotFocus(pack, false)) region = region->Parent();
    return region;
}

void __cdecl DragNDropState::SetDragFocus(Region* region)
{
    if (focus.object) focus.object->DragLostFocus(pack);
    focus.Set(region);
    Dialog* dialog = region ? region->GetDialog() : nullptr;
    valid = region && region->DragGotFocus(pack, true);
    pack->SetValid(valid);
    pack->NewDialog(dialog);
    if (dialog) dialog->BringToFront();
}

void __cdecl DragNDropState::Moved(const Mouse& mouse, const Point& delta)
{
    State::Moved(mouse, delta);
    Moved(mouse.pos);
}

void __cdecl DragNDropState::Moved(const Point& pos)
{
    Region* region = FindDropObject(pos);
    if (region != focus.object) SetDragFocus(region);
    else if (region) region->DragMoved(pack, pos);
    pack->Moved(deltaPos);
}

bool __cdecl DragNDropState::KeyDown(KeyboardEvent key)
{
    if (((key.data >> 16) & 0xff) == KC_ESC) {
        Abort();
        return true;
    }
    if (!CheckHotKeys(keys, key)) CheckDesktopHotKeys(key);
    return false;
}

void __cdecl DragNDropState::LDragEnd(const Point& pos)
{
    Moved(pos);
    DropIt();
}

void __cdecl DragNDropState::DropIt()
{
    if (startFrame == frame) return;
    if (focus.object && valid) {
        focus.object->DoDrop(pack);
        delete pack;
        Select_OnDrag(false);
        ResetAll();
        desktop->SetState(returnState);
    } else if (pack->DoAbort()) {
        Abort();
    }
}

void __cdecl DragNDropState::Abort()
{
    if (focus.object) focus.object->DragLostFocus(pack);
    Select_Reset();
    pack->Abort();
    Select_OnDrag(false);
    delete pack;
    desktop->SetState(returnState);
}

void __cdecl DragNDropState::Cancel() { Abort(); }
void __cdecl DragNDropState::LClick(const Mouse&) { DropIt(); }
void __cdecl DragNDropState::RClick(const Mouse&) { Abort(); }
void __cdecl DragNDropState::Update(float) { ++frame; }
void __cdecl DragNDropState::Animate() { State::Animate(); }
bool __cdecl DragNDropState::IsSelectActive() { return false; }

// These overrides share the bare return at RVA 8c00, suppressing the base selection behavior.
void __cdecl DragNDropState::LDown(const Mouse&) {}
void __cdecl DragNDropState::UpdateAutomatic(const Mouse&) {}
void __cdecl DragNDropState::Paint() {}

} // namespace Jet::UI
