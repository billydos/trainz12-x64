#include "Row.h"

#include "Button.h"
#include "Desktop.h"

namespace Jet::UI {
namespace {

const PString kSelectNormal("SelectNormalBorder"), kSelectFocus("SelectFocusBorder");
constexpr char kSelectSuffix[] = ",select.bmborder";
constexpr char kSelectFocusSuffix[] = ",select,focus.bmborder";

}  // namespace

Row::Row() : on(false)
{
    SetModeFixed(true);
    flags |= Draggable | Droppable;
}

Row::~Row() = default;

bool __cdecl Row::GetProperties(ConfigData& data, bool all) const
{
    const PString& normal = selectNormalBorder;
    const PString& focus = selectFocusBorder;
    if (!all || normal.Text()) data(kSelectNormal) << normal;
    if (!all || focus.Text()) data(kSelectFocus) << focus;
    return Group::GetProperties(data, all);
}

bool __cdecl Row::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    const ConfigData& normal = data(kSelectNormal);
    if (&normal != &ConfigData::unknownItem) normal >> static_cast<PString&>(selectNormalBorder);
    const ConfigData& focus = data(kSelectFocus);
    if (&focus != &ConfigData::unknownItem) focus >> static_cast<PString&>(selectFocusBorder);
    return Group::SetProperties(data, tree);
}

bool __cdecl Row::LDown(Region**, const Point&) { return true; }
bool __cdecl Row::LUp(Region**, const Point&, bool) { return true; }

bool __cdecl Row::LClick(Region**, const Point&)
{
    Select();
    return true;
}

bool __cdecl Row::DoubleLClick(Region**, const Point&)
{
    DoubleClickSelect();
    return true;
}

bool __cdecl Row::GotFocus(Region** region)
{
    if (!IsFocus()) {
        SetFocus(true);
        SetDirty();
    }
    return GControl::GotFocus(region);
}

bool __cdecl Row::LostFocus(Region** region)
{
    if (IsFocus()) {
        SetFocus(false);
        SetDirty();
    }
    return Base::LostFocus(region);
}

bool __cdecl Row::IsOn() const { return on; }

void __cdecl Row::Select()
{
    on = true;
    GControl::Select();
    UpdateBorderState();
}

void __cdecl Row::DoubleClickSelect()
{
    on = true;
    GControl::DoubleClickSelect();
    UpdateBorderState();
}

void __cdecl Row::SelectSame()
{
    on = true;
    UpdateBorderState();
}

void __cdecl Row::Unselect()
{
    on = false;
    UpdateBorderState();
}

const Border* __cdecl Row::GetCurrentBorderState() const
{
    if (IsDisabled()) return &disabledBorder;
    if (IsOn()) return IsFocus() ? &selectFocusBorder : &selectNormalBorder;
    return Base::GetCurrentBorderState();
}

void __cdecl Row::SetDefaults()
{
    SetSize(100, 20);
    InitControlGraphics();
    InitBorders();
}

void __cdecl Row::SetNewDefaults() { SetDefaultGraphics(PString("Row")); }
void __cdecl Row::SetDefaultGraphics(const PString& key) { Region::SetDefaultGraphics(key); }

void __cdecl Row::InitControlGraphics()
{
    const ResourceDatabase* db = GetResourceDatabase();
    selectNormalBorder.Init(db);
    selectFocusBorder.Init(db);
}

void __cdecl Row::InitGraphics()
{
    InitControlGraphics();
    Base::InitGraphics();
}

void __cdecl Row::InitMissingGraphics()
{
    Base::InitMissingGraphics();
    const PString& key = GetDefaultGraphics();
    if (!selectNormalBorder && key.Text())
        selectNormalBorder.InitDefault(GetDesktop()->database, WithSuffix(key, kSelectSuffix));
    if (!selectFocusBorder && key.Text())
        selectFocusBorder.InitDefault(GetDesktop()->database, WithSuffix(key, kSelectFocusSuffix));
    if (!selectNormalBorder) selectNormalBorder.InitDefault(normalBorder);
    if (!selectFocusBorder) selectFocusBorder.InitDefault(focusBorder);
}

void __cdecl Row::SetBorder(const PString& key)
{
    Base::SetBorder(key);
    const ResourceDatabase* db = GetResourceDatabase();
    selectNormalBorder.Init(db, WithSuffix(key, kSelectSuffix));
    selectFocusBorder.Init(db, WithSuffix(key, kSelectFocusSuffix));
    if (!selectNormalBorder) selectNormalBorder.InitDefault(normalBorder);
    if (!selectFocusBorder) selectFocusBorder.InitDefault(focusBorder);
}

void __cdecl Row::SetBorder(int state, const PString& key)
{
    const ResourceDatabase* db = GetResourceDatabase();
    if (state != 3 && state != 4) return Base::SetBorder(state, key);
    Border& border = state == 3 ? selectNormalBorder : selectFocusBorder;
    border.Init(db, WithSuffix(key, ".bmborder"));
    if (!border) border.InitDefault(state == 3 ? normalBorder : focusBorder);
    SetDirty();
}

Cluster::Cluster() : hasTitle(true), title(nullptr)
{
    flags |= Droppable;
    SetArrangement(Group::None);
}

Cluster::~Cluster() = default;

void __cdecl Cluster::SetDefaults()
{
    InitBorders();
    SetSize(Size{100, 100});
    SetArrangement(Group::None);
    if (!hasTitle) return;

    title = static_cast<Static*>(GetDesktop()->CreateSubControl(PString("Static")));
    Add(title);
    title->SetSubControl(true);
    title->SetName(PString("Title"));
    title->SetValue("Cluster");
    title->SetSubRemovable(true);
}

void __cdecl Cluster::SetDefaultGraphics(const PString& key)
{
    Region::SetDefaultGraphics(key);
    if (title) title->SetDefaultGraphics(WithSuffix(key, "Caption"));
}

void __cdecl Cluster::SetNewDefaults()
{
    SetDefaultGraphics(PString("Cluster"));
    if (title) title->SetAutoSize();
}

bool __cdecl Cluster::Init()
{
    if (!title && hasTitle) title = static_cast<Static*>(FindChild(PString("Title"), false));
    if (title) title->SetAutoSize();
    return Group::Init();
}

void __cdecl Cluster::ClampResize(Rect& area, Rect::Handle handle)
{
    Group::ClampResize(area, handle);
    if (title) {
        if (area.h < title->h + 8) area.h = title->h + 8;
        if (area.w < title->w) area.w = title->w;
    }
}

const Rect __cdecl Cluster::GetViewRect() const
{
    if (!title) return Group::GetViewRect();
    const int inset = title->h + 4;
    const Size size = GetViewSize();
    return {2, title->h + 2, size.w - 4, size.h - inset};
}

int __cdecl Cluster::GetTopOffset() const { return title ? title->h / 2 : 0; }

void __cdecl Cluster::UnlinkControl(Region* control)
{
    if (control == title) title = nullptr;
    Group::UnlinkControl(control);
}

void __cdecl Cluster::SetTitle(bool enabled)
{
    hasTitle = enabled;
    if (!enabled && title) {
        // Unlike retail, retain the pointer across UnlinkControl, which clears title.
        Static* caption = title;
        UnlinkControl(caption);
        caption->Terminate();
        title = nullptr;
    }
}

}  // namespace Jet::UI
