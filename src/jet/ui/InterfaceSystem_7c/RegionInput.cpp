#include "Region.h"
#include "Desktop.h"

namespace Jet::UI {
namespace {
const PString kGotFocus("OnGotFocus"), kLostFocus("OnLostFocus");
}  // namespace

// State passes a path ending in the next recipient, with a null sentinel at the other end.
bool __cdecl Region::LClick(Region** path, const Point& point)
{
    return *path && (*path)->LClick(path - 1, point);
}

bool __cdecl Region::RClick(Region** path, const Point& point)
{
    return *path && (*path)->RClick(path - 1, point);
}

bool __cdecl Region::DoubleLClick(Region** path, const Point& point)
{
    return *path && (*path)->DoubleLClick(path - 1, point);
}

bool __cdecl Region::DoubleRClick(Region** path, const Point& point)
{
    return *path && (*path)->DoubleRClick(path - 1, point);
}

bool __cdecl Region::LDown(Region** path, const Point& point)
{
    return *path && (*path)->LDown(path - 1, point);
}

bool __cdecl Region::LUp(Region** path, const Point& point, bool click)
{
    return *path && (*path)->LUp(path - 1, point, click);
}

bool __cdecl Region::RDown(Region** path, const Point& point)
{
    return *path && (*path)->RDown(path - 1, point);
}

bool __cdecl Region::RUp(Region** path, const Point& point)
{
    return *path && (*path)->RUp(path - 1, point);
}

bool __cdecl Region::Move(Region** path, const Point& point)
{
    return *path && (*path)->Move(path - 1, point);
}

bool __cdecl Region::Delta(Region** path, const Point& point)
{
    return *path && (*path)->Delta(path - 1, point);
}

bool __cdecl Region::GotFocus(Region** path)
{
    SetFocus(true);
    if (!IsDisabled()) gotFocus();
    return *path && (*path)->GotFocus(path - 1);
}

bool __cdecl Region::LostFocus(Region** path)
{
    SetFocus(false);
    if (!IsDisabled()) lostFocus();
    return *path && (*path)->LostFocus(path - 1);
}

bool __cdecl Region::GotKeyFocus()
{
    desktop->SetKeyFocus(Parent());
    return false;
}

void __cdecl Region::SetAcceptKeyFocus(bool accept)
{
    if (accept) flags2 &= ~RejectKeyFocus;
    else flags2 |= RejectKeyFocus;
    if (!accept && IsKeyFocus()) desktop->SetKeyFocus(nullptr);
}

bool __cdecl Region::InitAll()
{
    // A failed child stops sibling traversal, but only this region's Init determines the result.
    for (Region* child = FirstChild(); child; child = child->Next()) {
        if (!child->InitAll()) break;
    }
    return Init();
}

void __cdecl Region::SetDisabled(bool disabled)
{
    if (disabled) flags |= Disabled;
    else flags &= ~Disabled;
    for (Region* child = FirstChild(); child; child = child->Next()) {
        if (child->IsSubControl()) child->SetDisabled(disabled);
    }
    if (!IsSubControl()) SetDirty();
}

void __cdecl Region::SetStippled(bool stippled)
{
    if (stippled) flags |= Stippled;
    else flags &= ~Stippled;
    SetDirty();
}

void __cdecl Region::SetCallback(const PString& name, const CallBack& callback)
{
    if (name == kGotFocus) gotFocus = callback;
    else if (name == kLostFocus) lostFocus = callback;
}

// The base getter returns an empty handle even for the two focus callbacks.
CallBack __cdecl Region::GetCallback(const PString&) { return {}; }
void __cdecl Region::InitCallback(CallBack&) {}

// Base hooks share the retail return bodies at 2fd0, 3e100, 42550 and 8c00.
bool __cdecl Region::KeyPress(KeyboardEvent) { return false; }
bool __cdecl Region::CharInput(CharEvent) { return false; }
bool __cdecl Region::DragGotFocus(DNDPack*, bool) { return false; }
DNDPack* __cdecl Region::Drag(const Mouse&) { return nullptr; }
bool __cdecl Region::LostKeyFocus() { return true; }
bool __cdecl Region::Timer() { return true; }
bool __cdecl Region::IsOpaque() const { return true; }
void __cdecl Region::DragMoved(DNDPack*, const Point&) {}
void __cdecl Region::DragLostFocus(DNDPack*) {}
void __cdecl Region::DoDrop(DNDPack*) {}
void __cdecl Region::GotEditFocus(const Point&) {}
void __cdecl Region::LostEditFocus() {}
void __cdecl Region::NewDialog() {}
void __cdecl Region::NewsizeSub(Region*) {}
void __cdecl Region::PaintBackground(Bitmap&, const Rect&, const Rect&) {}
void __cdecl Region::PaintThis(Bitmap&, const Rect&, const Rect&) {}
void __cdecl Region::PaintFinal(Bitmap&, const Rect&, const Rect&) {}
void __cdecl Region::Printf(const char*, ...) {}
void __cdecl Region::SetAutoSize() {}
void __cdecl Region::SetDefaults() {}
void __cdecl Region::SetNewDefaults() {}
void __cdecl Region::Shutdown() {}
void __cdecl Region::UnlinkControl(Region*) {}
void __cdecl Region::ValidateChildId(Region*) {}

}  // namespace Jet::UI
