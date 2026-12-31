#include "DropDown.h"

#include "Desktop.h"
#include "DialogUtils.h"
#include "Scroller.h"
#include "Switch.h"

namespace Jet::UI {
namespace {

const PString kEdit("Edit"), kButton("Button"), kList("List"), kDropDown("DropDown");
const PString kToggle("DoToggleDropDown"), kSelect("DoSelectItem"), kMaxHeight("MaxHeight");
const PString kOnDown("OnDown"), kOnSelect("OnSelect"), kOnUpdate("OnUpdate"), kBefore("OnBeforePopDown");

}  // namespace

DropDown::DropDown() : maxHeight(100), edit(nullptr), button(nullptr), list(nullptr), dropped(false) {}
DropDown::~DropDown() = default;

void __cdecl DropDown::SetDefaults()
{
    SetSize(Size{100, 12});
    CreateDropDownEdit();
    CreateDropDownButton();
    CreateDropDownList();
}

void __cdecl DropDown::CreateDropDownEdit()
{
    edit = static_cast<EditBox*>(GetDesktop()->CreateSubControl(PString("EditBox")));
    Add(edit);
    // Only the edit repeats its defaults after being attached to the parent.
    edit->SetDefaults();
    edit->SetSubControl(true);
    edit->SetValueString(kDropDown);
    edit->SetName(kEdit);
}

void __cdecl DropDown::CreateDropDownButton()
{
    button = static_cast<Switch*>(GetDesktop()->CreateSubControl(PString("Switch")));
    Add(button);
    button->SetSubControl(true);
    button->SetName(kButton);
    button->SetValueString(PString{});
    button->SetReadOnly(true);
    button->SetFixedX();
    button->SetFixedH();
}

void __cdecl DropDown::CreateDropDownList()
{
    list = static_cast<Scroller*>(GetDesktop()->CreateSubControl(PString("Scroller")));
    Add(list);
    list->SetSubControl(true);
    list->SetVisible(false);
    list->SetName(kList);
}

bool __cdecl DropDown::Init()
{
    edit = static_cast<EditBox*>(FindChild(kEdit, true));
    if (!edit) return false;
    button = static_cast<Switch*>(FindChild(kButton, true));
    if (!button) return false;
    list = static_cast<Scroller*>(FindChild(kList, true));
    if (!list) return false;

    button->SetCallback(kOnDown, GetCallback(kToggle));
    edit->SetCallback(kOnDown, GetCallback(kToggle));
    list->SetCallback(kOnSelect, GetCallback(kSelect));
    button->SetFixedX();
    button->SetFixedH();
    edit->SetFixedW();
    edit->SetFixedH();
    list->SetFixedW();
    list->SetModeFixed(true);
    return Value::Init();
}

void __cdecl DropDown::Shutdown() { PopUp(); }

CallBack __cdecl DropDown::GetCallback(const PString& key)
{
    if (key == kToggle) return CallBack(this, &DropDown::DoToggleDropDown);
    if (key == kSelect) return CallBack(this, &DropDown::DoSelectItem);
    return Region::GetCallback(key);
}

void __cdecl DropDown::SetCallback(const PString& key, const CallBack& callback)
{
    if (key == kBefore) {
        onBeforePopDown = callback;
        return;
    }
    if (key == kOnUpdate) onUpdate = callback;
    if (edit) edit->SetCallback(key, callback);
}

bool __cdecl DropDown::GotFocus(Region** path) { return button->GotFocus(path); }
bool __cdecl DropDown::LostFocus(Region** path) { return button->LostFocus(path); }
bool __cdecl DropDown::GotKeyFocus() { return edit->GotKeyFocus(); }
bool __cdecl DropDown::LostKeyFocus() { return edit->LostKeyFocus(); }

bool __cdecl DropDown::KeyPress(KeyboardEvent event)
{
    if ((event.data & 0x81) == 0x81) {
        switch ((event.data >> 16) & 0xff) {
        case 0x64: PopDown(); return true;
        case 0x5f: PopUp(); return true;
        }
    }
    return edit->KeyPress(event);
}

void __cdecl DropDown::DoToggleDropDown()
{
    if (dropped) PopUp();
    else PopDown();
}

void __cdecl DropDown::PopDown()
{
    if (dropped) return;
    onBeforePopDown();
    list->GetAbsPos();  // Walks the parent chain through virtual GetPosOffs even for an empty list.
    if (!list->GetCount()) return;
    Size size = list->GetIdealSize();
    const int limit = static_cast<int>(maxHeight);
    if (size.h > limit) size.h = limit;
    if (size.h <= 0) return;

    list->ResizeTo(size);
    GetDesktop()->context->root->AddControl(list);
    GetDesktop()->context->root->AddControl(this);
    list->SetVisible(true);
    GetDesktop()->SetKeyFocus(list);
    dropped = true;
}

void __cdecl DropDown::PopUp()
{
    if (!dropped) return;
    GetDesktop()->context->root->UnlinkControl(list);
    GetDesktop()->context->root->UnlinkControl(this);
    SetDirty();
    list->SetVisible(false);
    GetDesktop()->SetKeyFocus(this);
    dropped = false;
}

void __cdecl DropDown::DoSelectItem()
{
    const PString value = list->GetSelected()->GetValue();
    edit->SetCurrentValue(value);
    edit->CursorEnd();
    PopUp();
    onUpdate();
}

Scroller* __cdecl DropDown::GetScroller() { return list; }
void __cdecl DropDown::AddItem(const PString& value) { list->AddItem(value); }
void __cdecl DropDown::AddItem(GControl* item) { list->AddControl(item); }
void __cdecl DropDown::RemoveItem(GControl* item) { list->RemoveItem(item); }
void __cdecl DropDown::DeleteItem(GControl* item) { list->DeleteItem(item); }
void __cdecl DropDown::DeleteAll() { list->DeleteAll(); }
const PString __cdecl DropDown::GetValueString() const { return edit->GetValueString(); }
void __cdecl DropDown::SetValueString(const PString& value) { edit->SetValueString(value); }

void __cdecl DropDown::Newsize()
{
    int buttonWidth = h;
    GControl::Newsize();
    if (buttonWidth > w / 2) buttonWidth = w / 2;
    button->SetSize(Size{buttonWidth, h});
    button->SetPos(Point{w - buttonWidth, 0});
    edit->SetSize(Size{w - buttonWidth, h});
    list->SetPos(Point{0, edit->h});
    list->SetSize(Size{w, list->h});
}

bool __cdecl DropDown::GetProperties(ConfigData& data, bool all) const
{
    data(kMaxHeight) << maxHeight;
    return Base::GetProperties(data, all);
}

bool __cdecl DropDown::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    data(kMaxHeight) >> maxHeight;
    return Base::SetProperties(data, tree);
}

void __cdecl DropDown::SetNewDefaults() { SetDefaultGraphics(kDropDown); }

void __cdecl DropDown::SetDefaultGraphics(const PString& prefix)
{
    Region::SetDefaultGraphics(prefix);
    list->SetDefaultGraphics(WithSuffix(prefix, "List"));
    button->SetDefaultGraphics(WithSuffix(prefix, "Toggle"));
    edit->SetDefaultGraphics(WithSuffix(prefix, "Input"));
}

}  // namespace Jet::UI
