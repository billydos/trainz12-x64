#include "GControl.h"

#include "DND.h"
#include "Desktop.h"
#include "Dialog.h"
#include "Group.h"
#include "Tab.h"

namespace Jet::UI {
namespace {

Group* DoubleClickGroup(Region* parent)
{
    if (parent && parent->IsClassType(typeid(Tab))) parent = parent->Parent();
    return dynamic_cast<Group*>(parent);
}

}  // namespace

GControl::GControl()
{
    SetDraggable(true);
}

GControl::~GControl() = default;

bool __cdecl GControl::GotFocus(Region** path)
{
    if (auto* group = dynamic_cast<Group*>(Parent())) group->FocusObject(this);
    return Base::GotFocus(path);
}

void __cdecl GControl::Newsize()
{
    Region* parent = Parent();
    if (parent && !parent->IsNewsizeLock()) parent->NewsizeSub(this);
    Region::Newsize();
}

void __cdecl GControl::NewPos()
{
    if (auto* group = dynamic_cast<Group*>(Parent())) group->NewPosSub(this);
    Region::NewPos();
}

void __cdecl GControl::Select()
{
    Region* parent = Parent();
    if (parent && parent->IsClassType(typeid(Tab))) static_cast<Tab*>(parent)->Select();
    else if (auto* group = dynamic_cast<Group*>(parent)) group->SelectObject(this, false);
}

void __cdecl GControl::DoubleClickSelect()
{
    if (Group* group = DoubleClickGroup(Parent())) group->SelectObject(this, true);
}

bool __cdecl GControl::IsGroupDoubleClick() const
{
    Group* group = DoubleClickGroup(Parent());
    return !group || group->IsDoubleClick();
}

// The base hooks share the retail return bodies at 8c00 and 2fd0.
void __cdecl GControl::SelectSame() {}
void __cdecl GControl::Unselect() {}
void __cdecl GControl::SetColumn(int, int) {}
bool __cdecl GControl::IsOn() const { return false; }
Size __cdecl GControl::GetAutoSize() const { return {w, h}; }

void __cdecl GControl::SetCallback(const PString& name, const CallBack& callback)
{
    static const PString drag("OnDrag"), got("OnDragGotFocus"), lost("OnDragLostFocus");
    if (name == drag) onDrag = callback;
    else if (name == got) onDragGotFocus = callback;
    else if (name == lost) onDragLostFocus = callback;
    else Region::SetCallback(name, callback);
}

DNDPack* __cdecl GControl::Drag(const Mouse&)
{
    if (IsEditMode()) return new DNDControlsPack(this, false);
    onDrag();
    return nullptr;
}

bool __cdecl GControl::DragGotFocus(DNDPack*, bool)
{
    // Retail requires an attached target on entry, but not on focus loss.
    if (!GetDialog()->IsEditable()) onDragGotFocus();
    return false;
}

void __cdecl GControl::DragLostFocus(DNDPack*)
{
    Dialog* dialog = GetDialog();
    if (dialog && !dialog->IsEditable()) onDragLostFocus();
}

void __cdecl GControl::DoDrop(DNDPack*)
{
    // The retail handler walks to the root without dispatching a drop.
    GetDialog();
}

Custom::Custom() : properties(PString("")) {}
Custom::~Custom() = default;

void __cdecl Custom::SetDefaults()
{
    Base::SetDefaults();
    InitBorders();
}

void __cdecl Custom::InitBorders()
{
    const ResourceDatabase* db = GetResourceDatabase();
    border.Init(db);
    icon.Init(db);
}

void __cdecl Custom::InitGraphics()
{
    InitBorders();
    Base::InitGraphics();
}

void __cdecl Custom::InitMissingGraphics()
{
    Base::InitMissingGraphics();
    if (!border) border.InitDefault(GetDesktop()->database, PString("DefaultCustom.bmborder"));
    if (!icon) icon.InitDefault(GetDesktop()->database, PString("DefaultCustom.icon"));
}

void __cdecl Custom::PaintBackground(Bitmap& bitmap, const Rect& area, const Rect& clip)
{
    border.Render(bitmap, area, clip);
    icon.Render(bitmap, area, clip, nullptr, "");
}

bool __cdecl Custom::GetProperties(ConfigData& data, bool all) const
{
    data = properties;
    return Base::GetProperties(data, all);
}

bool __cdecl Custom::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    properties = data;
    return Base::SetProperties(data, tree);
}

int __cdecl Custom::GetTopOffset() const { return 0; }

Sep::Sep() = default;
Sep::~Sep() = default;

void __cdecl Sep::SetDefaults()
{
    Base::SetDefaults();
    ResizeTo(Size{64, 4});
}

void __cdecl Sep::PaintThis(Bitmap&, const Rect&, const Rect&) {}

void __cdecl Sep::ClampResize(Rect& rect, Rect::Handle handle)
{
    Region::ClampResize(rect, handle);
    if (rect.w < 4) rect.w = 4;
    if (rect.h < 4) rect.h = 4;
}

}  // namespace Jet::UI
