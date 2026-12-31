#include "State.h"
#include "Region.h"
#include "RegionSelect.h"
#include <jet/Render2DCore.h>

namespace Jet::UI {

Desktop* State::desktop;
Point State::deltaPos;
unsigned long State::timeLDown;
unsigned long State::selectAnimTime;
SelectBase* State::hSelection;
Rect::Handle State::hPos;
Region* State::editHidden;
bool State::handlesActive = true;
DLList<SelectBase> State::selectedList;
DLList<SelectBase> State::selectingList;
DLList<SelectBase> State::unselectingList;

Desktop* CallBackSystem::desktop;
CallBackSystem* CallBackSystem::current;

CallBackSystem::CallBackSystem()
{
    current = this;
}

namespace {

template<class T>
void ClearEntries(T*& first, T*& last, unsigned& count)
{
    while (first) {
        T* entry = first;
        first = entry->next;
        if (first) first->prev = nullptr;
        else last = nullptr;
        entry->next = entry->prev = nullptr;
        --count;
        delete entry;
    }
}

} // namespace

CallBackSystem::~CallBackSystem()
{
    ClearEntries(savedEvents, savedEventsTail, savedEventCount);
    ClearEntries(callbacks, callbacksTail, callbackCount);
    ClearEntries(events, eventsTail, eventCount);
}

void FocusStack::Reset()
{
    object = nullptr;
    top = nullptr;
    flags &= ~3;
}

void FocusStack::Set(Region* region)
{
    object = region;
    top = nullptr;
    if (region) {
        top = stack;
        *top = nullptr;
        do {
            *++top = region;
            region = region->Parent();
        } while (region);
    }
}

State::State(const PString& value) : name(value)
{
    focus.Reset();
    left.Reset();
    right.Reset();
    keyFocus = nullptr;
    deltaPos = {};
    hSelection = nullptr;
    hPos = {};
    selectionFlags &= ~3;
    selectionLayer = nullptr;
    selectionRect = {};
    bindings = new CallBackSystem;
    flags &= ~3;
    callbackSystem = nullptr;
    repeatTime = 0;
    toolTips = nullptr;
    previous = nullptr;
    forceEventContinue = false;
}

State::~State()
{
    delete bindings;
}

void __cdecl State::SetDesktop(Desktop* value)
{
    desktop = CallBackSystem::desktop = value;
}

const DLList<SelectBase>& __cdecl State::GetSelected() const { return selectedList; }
bool __cdecl State::IsHandlesActive() { return handlesActive; }
void __cdecl State::SetHandlesActive(bool active) { handlesActive = active; }
bool __cdecl State::IsSelectActive() { return true; }

bool __cdecl State::IsAnimate() const
{
    return selectedList.count && Time::Ms() - selectAnimTime > 80;
}

void __cdecl State::Animate() { selectAnimTime = Time::Ms(); }
void __cdecl State::SetSticky(bool value) { flags = (flags & ~2) | (value << 1); }
bool __cdecl State::IsSticky() const { return (flags & 2) != 0; }
void __cdecl State::SetRefresh(bool value) { flags = (flags & ~1) | static_cast<int>(value); }
bool __cdecl State::IsRefresh() { return (flags & 1) != 0; }
Region* __cdecl State::GetFocus() { return focus.object; }
Region* __cdecl State::GetObject() { return focus.object; }
Region* __cdecl State::GetKeyFocus() { return keyFocus; }
Region* __cdecl State::GetKeyObject() { return keyFocus; }
void __cdecl State::ResetDelta() { deltaPos = {}; }
void __cdecl State::ResetMouseDelta() { ResetDelta(); }
void __cdecl State::SetObjectStack(Region* region) { focus.Set(region); }
Region* __cdecl State::GetParent() { return focus.top ? *focus.top : nullptr; }
Region** __cdecl State::GetStack() { return focus.top ? focus.top - 1 : nullptr; }
bool __cdecl State::IsSelection() const { return (selectionFlags & 1) != 0; }
bool __cdecl State::IsAutoSelection() const { return (selectionFlags & 2) != 0; }
void __cdecl State::SetAutoSelection(bool value) { selectionFlags = (selectionFlags & ~2) | (value << 1); }
void __cdecl State::OnAutoResize(Region* region) { Select_OnAutoResize(region); }
void __cdecl State::Done() { ResetSelection(); }

void __cdecl State::ResetSelection()
{
    Select_Reset();
    delete selectionLayer;
    selectionFlags &= ~1;
    selectionLayer = nullptr;
}

// The base hooks share a bare return at RVA 8c00. I_BringToFront is thiscall (a840).
void __cdecl State::BeginSelection() {}
void __cdecl State::BindEvent(const PString&, InputUIExtensionState, const CallBack&) {}
void __cdecl State::Cancel() {}
void __cdecl State::Close(const Mouse&, State*) {}
void __cdecl State::Delta(const Mouse&, const Point&) {}
void __cdecl State::DoubleLClick(const Mouse&) {}
void __cdecl State::DoubleRClick(const Mouse&) {}
void __cdecl State::EndSelection() {}
void __cdecl State::Init() {}
void __cdecl State::LClick(const Mouse&) {}
void __cdecl State::LDragBegin(const Point&) {}
void __cdecl State::LDragEnd(const Point&) {}
void __cdecl State::PaintSelection() {}
void __cdecl State::RClick(const Mouse&) {}
void __cdecl State::RDown(const Mouse&) {}
void __cdecl State::Select_DirtyAll() {}
void __cdecl State::Select_UpdateUBITs() {}
void __cdecl State::Update(const Mouse&) {}
void __cdecl State::Update(float) {}
void __cdecl State::UpdateToolTips() {}
void State::I_BringToFront(Region*) {}

} // namespace Jet::UI
