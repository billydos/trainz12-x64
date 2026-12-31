#include "DialogUtils.h"

#include "Desktop.h"
#include "Menu.h"
#include "Window.h"

namespace Jet::UI {

DialogMessage::DialogMessage() = default;
DialogMessage::~DialogMessage() = default;

bool __cdecl DialogMessage::Init()
{
    const CallBack accept(this, &DialogMessage::OnYes);
    const CallBack reject(this, &DialogMessage::OnNo);
    const CallBack dismiss(this, &DialogMessage::OnCancel);
    const PString click("OnClick");
    GetControl(PString("Yes"))->SetCallback(click, accept);
    GetControl(PString("No"))->SetCallback(click, reject);
    GetControl(PString("Cancel"))->SetCallback(click, dismiss);
    BindKey({0x010080}, dismiss);
    BindKey({0x2f0080}, dismiss);
    BindKey({0x320080}, reject);
    BindKey({0x160080}, accept);
    BindKey({0x3a0080}, accept);
    BindKey({0x1d0080}, accept);
    SetEvents(true);
    return true;
}

void __cdecl DialogMessage::SetCallback(const PString& key, const CallBack& callback)
{
    if (key == PString("OnYes") || key == PString("OnOk")) yes = callback;
    else if (key == PString("OnNo")) no = callback;
    else if (key == PString("OnCancel")) cancel = callback;
}

void __cdecl DialogMessage::OnYes()
{
    Terminate();
    yes();
}

void __cdecl DialogMessage::OnNo()
{
    Terminate();
    no();
}

void __cdecl DialogMessage::OnCancel()
{
    Terminate();
    cancel();
}

void __cdecl DialogMessage::SetCaption(const PString& caption)
{
    static_cast<Window*>(GetControl(PString("Window")))->SetCaption(caption);
}

void __cdecl DialogMessage::SetMessage(const PString& text, unsigned)
{
    auto* label = static_cast<GControl*>(GetControl(PString("Message")));
    label->SetValueString(text);
    Size size = label->GetAutoSize();
    if (size.w < 200) size.w = 200;
    Resize(size);
}

static void PlaceLeft(Region* button, Region* right)
{
    button->MoveTo({right->x - button->w - 4, right->y});
}

void __cdecl DialogMessage::SetOk()
{
    Region* reject = GetControl(PString("No"));
    if (!reject->IsVisible()) return;
    auto* accept = static_cast<GControl*>(GetControl(PString("Yes")));
    Region* dismiss = GetControl(PString("Cancel"));
    reject->SetVisible(false);
    PlaceLeft(accept, dismiss);
    accept->SetValueString(PString("Ok"));
}

void __cdecl DialogMessage::Resize(const Size& size)
{
    Region* accept = GetControl(PString("Yes"));
    Region* reject = GetControl(PString("No"));
    Region* dismiss = GetControl(PString("Cancel"));
    Region* label = GetControl(PString("Message"));
    auto* window = static_cast<Window*>(GetControl(PString("Window")));
    Rect view = window->GetViewRect();
    window->ResizeTo({size.w + 16 + window->w - view.w + view.x,
                      size.h + dismiss->h + 24 + window->h - view.h + view.y});
    window->Center();
    view = window->GetViewRect();
    dismiss->MoveTo({view.w - dismiss->w - 8, view.h - dismiss->h - 8});
    if (reject->IsVisible()) {
        PlaceLeft(reject, dismiss);
        PlaceLeft(accept, reject);
    } else {
        PlaceLeft(accept, dismiss);
    }
    label->MoveTo({8, 8});
    label->ResizeTo({view.w - 16, label->h});
}

DialogPopup::DialogPopup() : Dialog(3000)
{
    flags &= ~(Draggable | Droppable);
}

DialogPopup::Popup::Popup(Region* item)
    : control(item), parent(item->Parent()), position{item->x, item->y}, hadCanvas(item->IsCanvas())
{
    if (!hadCanvas) control->InitDisplay();
}

DialogPopup::Popup::~Popup()
{
    if (!hadCanvas) control->DoneDisplay();
    control->x = position.x;
    control->y = position.y;
    parent->Add(control);
}

bool __cdecl DialogPopup::HasPopups() const { return popups.count != 0; }

void __cdecl DialogPopup::AddControl(Region* item)
{
    popups.Add(new Popup(item));
    const Point position = item->GetAbsPos();
    item->SetDirty();
    GetDesktop()->context->regions.Unlink(item);
    Add(item);
    item->x = position.x;
    item->y = position.y;
    item->NewPos();
    item->BringToFront();
    flags |= Events | LeftClick;
}

void DialogPopup::Restore(Popup* popup)
{
    GetDesktop()->context->regions.Unlink(popup->control);
    popups.Remove(popup);
    delete popup;
}

void __cdecl DialogPopup::UnlinkControl(Region* item)
{
    Popup* popup = popups.First();
    while (popup->control != item) popup = popups.Next(popup);
    Restore(popup);
    if (!popups.count) SetEvents(false);
}

void DialogPopup::ClosePopups()
{
    Region* child = FirstChild();
    if (!child) return;
    for (; child; child = child->Next()) {
        if (typeid(*child) != typeid(Menu) || static_cast<Menu*>(child)->IsRoot()) child->Shutdown();
    }
    while (popups.First()) Restore(popups.First());
    SetEvents(false);
}

bool __cdecl DialogPopup::LDown(Region** path, const Point& point)
{
    if (*path) return (*path)->LDown(path - 1, point);
    ClosePopups();
    return false;
}

bool __cdecl DialogPopup::LUp(Region** path, const Point& point, bool click)
{
    if (*path) return (*path)->LUp(path - 1, point, click);
    ClosePopups();
    return true;
}

bool __cdecl DialogPopup::KeyPress(KeyboardEvent event)
{
    if ((event.data & 0xff0080) != 0x010000) return false;
    ClosePopups();
    return true;
}

bool __cdecl DialogQuery::Init()
{
    window = FindChild(PString("Window"), true);
    if (!window) return false;
    message = FindChild(PString("Message"), true);
    if (!message) return false;
    buttons[0] = FindChild(PString("Ok"), true);
    if (!buttons[0]) return false;
    const PString close("DoClose");
    window->SetCallback(PString("OnClose"), GetCallback(close));
    buttons[0]->SetCallback(PString("OnClick"), GetCallback(close));
    BindKey({0x010080}, GetCallback(close));
    SetEvents(true);
    GetDesktop()->SetKeyFocus(buttons[0]);
    return true;
}

bool __cdecl DialogQuery::Timer()
{
    DoClose();
    return true;
}

DialogToolTip::DialogToolTip() : Dialog(4000) {}

bool __cdecl DialogToolTip::Init()
{
    if (!Dialog::Init()) return false;
    if (auxiliary) {
        tip = dynamic_cast<GControl*>(auxiliary->FirstChild());
        if (tip) {
            tip->SetVisible(false);
            tip->ForceDirty();
            tip->SetEvents(false);
            GetDesktop()->context->regions.Unlink(tip);
            tip->SetId(0);
            Add(tip);
        }
    }
    SetDepth(4000);
    SetEvents(false);
    return true;
}

bool __cdecl DialogToolTip::Timer()
{
    if (tip->IsVisible()) {
        tip->SetVisible(false);
        active = 0;
    } else {
        tip->SetVisible(true);
        tip->ForceDirty();
        GetDesktop()->timer.Add(this, duration, Time::Ms() + duration);
    }
    return true;
}

}  // namespace Jet::UI
