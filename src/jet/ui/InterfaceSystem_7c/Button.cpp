#include "Button.h"
#include "Desktop.h"
#include <jet/KernelStandard.h>

namespace Jet::UI {

Static::Static() : autoHeight(false)
{
    SetAutoExpand(true);
    SetMultiline(true);
    SetWordDivision(true);
    flags &= ~TabStop;
}

Static::~Static() = default;

bool __cdecl Static::GetIsAutoHeight() const { return autoHeight; }
void __cdecl Static::SetIsAutoHeight(bool value) { autoHeight = value; }
void __cdecl Static::SetDefaultGraphics(const PString& value) { Region::SetDefaultGraphics(value); }

bool __cdecl Static::LDown(Region** path, const Point& point)
{
    EditBox::LDown(path, point);
    return false;
}

bool __cdecl Static::GotKeyFocus()
{
    GetDesktop()->SetKeyFocus(nullptr);
    return false;
}

void __cdecl Static::GotEditFocus(const Point&)
{
    EditBox::GotKeyFocus();
    UpdateState();
}

void __cdecl Static::SetNewDefaults()
{
    SetValueString(PString("Static"));
    SetDefaultGraphics(PString("Static"));
}

bool __cdecl Static::GetProperties(ConfigData& data, bool compact) const
{
    data(PString("Multiline")) << IsMultiline();
    data(PString("WordWrap")) << IsWordWrap();
    data(PString("WordDivision")) << IsWordDivision();
    return EditBox::GetProperties(data, compact);
}

bool __cdecl Static::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    bool multiline = IsMultiline();
    const bool oldWrap = IsWordWrap();
    bool wrap = oldWrap;
    bool divide = IsWordDivision();
    data(PString("Multiline")) >> multiline;
    SetMultiline(multiline);
    data(PString("WordWrap")) >> wrap;
    // Setting multiline off clears wrapping; an unchanged wrap property must not re-enable it.
    if (wrap != oldWrap) SetWordWrap(wrap);
    data(PString("WordDivision")) >> divide;
    SetWordDivision(divide);
    return EditBox::SetProperties(data, tree);
}

int __cdecl Static::GetAutoHeight() const
{
    const int format = (IsMultiline() ? 1 : 0) | (IsWordWrap() ? 2 : 0) | (IsWordDivision() ? 0 : 4);
    const int normal = normalIcon.GetAutoHeight(format, GetDisplayValue().Text(), w);
    const int focus = focusIcon.GetAutoHeight(format, GetDisplayValue().Text(), w);
    return normal >= focus ? normal : focus;
}

void __cdecl Static::Newsize()
{
    GControl::Newsize();
    if (autoHeight) {
        const int height = GetAutoHeight();
        SetSize(Size{w, height});
    }
}

Button::Button() : pressed(false)
{
    JET_LAYOUT32(offsetof(Button, onClick) == 0x150);
    JET_LAYOUT32(offsetof(Button, pressedIcon) == 0x15c);
    JET_LAYOUT32(offsetof(Button, pressedBorder) == 0x16c);
    flags |= Draggable;
}

Button::~Button() = default;

bool __cdecl Button::Init()
{
    EditBox::Init();
    return true;
}

bool __cdecl Button::IsPressed() const { return pressed; }
void __cdecl Button::SetPressed(bool value) { pressed = value; }
const Border& __cdecl Button::GetPressedBorder() const { return pressedBorder; }
const Icon& __cdecl Button::GetPressedIcon() const { return pressedIcon; }
void __cdecl Button::OnClick() { onClick(); }

void __cdecl Button::SetCallback(const PString& event, const CallBack& callback)
{
    if (event == PString("OnClick")) onClick = callback;
    else if (event == PString("OnDown")) onDown = callback;
    else if (event == PString("OnUp")) onUp = callback;
    else EditBox::SetCallback(event, callback);
}

bool __cdecl Button::NormalKeyPress(KeyboardEvent key)
{
    if (((key.data >> 16) & 0xff) != 0x1d) return false;
    OnClick();
    return true;
}

bool __cdecl Button::LClick(Region**, const Point&)
{
    OnClick();
    return true;
}

bool __cdecl Button::DoubleLClick(Region**, const Point&)
{
    OnClick();
    return true;
}

bool __cdecl Button::LDown(Region**, const Point&)
{
    onDown();
    if (!pressed) {
        pressed = true;
        UpdateState();
    }
    return true;
}

bool __cdecl Button::LUp(Region**, const Point&, bool)
{
    onUp();
    if (pressed) {
        pressed = false;
        UpdateState();
    }
    return true;
}

bool __cdecl Button::GotFocus(Region** path)
{
    if (!pressed && !IsSticky() && (GetDesktop()->GetMouse().buttons & 3)) pressed = true;
    return EditBox::GotFocus(path);
}

bool __cdecl Button::LostFocus(Region** path)
{
    pressed = false;
    SetFocus(false);
    Base::LostFocus(path);
    UpdateState();
    return true;
}

void __cdecl Button::SetDefaultGraphics(const PString& value) { Region::SetDefaultGraphics(value); }

void __cdecl Button::SetNewDefaults()
{
    SetValueString(PString("Button"));
    SetDefaultGraphics(PString("Button"));
}

void __cdecl Button::SetDefaults()
{
    InitBorders();
    EditBox::InitControlGraphics();
    InitControlGraphics();
}

void __cdecl Button::InitControlGraphics()
{
    const ResourceDatabase* db = GetResourceDatabase();
    pressedBorder.Init(db);
    pressedIcon.Init(db);
}

void __cdecl Button::InitGraphics()
{
    InitControlGraphics();
    EditBox::InitControlGraphics();
    InitBorders();
    Region::InitGraphics();
}

void __cdecl Button::InitMissingGraphics()
{
    EditBox::InitMissingGraphics();
    const PString graphics = GetDefaultGraphics();
    if (!static_cast<bool>(pressedIcon) && graphics.Text())
        pressedIcon.InitDefault(GetDesktop()->database, WithSuffix(graphics, ",press.icon"));
    if (!pressedBorder && graphics.Text())
        pressedBorder.InitDefault(GetDesktop()->database, WithSuffix(graphics, ",press.bmborder"));
    if (!static_cast<bool>(pressedIcon)) pressedIcon.InitDefault(focusIcon);
    if (!pressedBorder) pressedBorder.InitDefault(focusBorder);
}

bool __cdecl Button::SetIcon(const PString& value)
{
    const bool result = EditBox::SetIcon(value);
    pressedIcon.Init(GetResourceDatabase(), WithSuffix(value, ",press.icon"), false);
    if (!static_cast<bool>(pressedIcon)) pressedIcon.InitDefault(normalIcon);
    return result;
}

bool __cdecl Button::SetIcon(int state, const PString& value)
{
    if (state != 3) return EditBox::SetIcon(state, value);
    pressedIcon.Init(GetResourceDatabase(), WithSuffix(value, ".icon"), false);
    if (!static_cast<bool>(pressedIcon)) pressedIcon.InitDefault(normalIcon);
    SetDirty();
    return static_cast<bool>(pressedIcon);
}

void __cdecl Button::SetBorder(const PString& value)
{
    Base::SetBorder(value);
    pressedBorder.Init(GetResourceDatabase(), WithSuffix(value, ",press.bmborder"), false);
    if (!pressedBorder) pressedBorder.InitDefault(normalBorder);
}

void __cdecl Button::SetBorder(int state, const PString& value)
{
    if (state != 3) return Base::SetBorder(state, value);
    pressedBorder.Init(GetResourceDatabase(), WithSuffix(value, ".bmborder"), false);
    if (!pressedBorder) pressedBorder.InitDefault(normalBorder);
    SetDirty();
}

const Border* __cdecl Button::GetCurrentBorderState() const
{
    if (IsDisabled()) return &disabledBorder;
    if (pressed) return &pressedBorder;
    return IsFocus() ? &focusBorder : &normalBorder;
}

const Icon* __cdecl Button::GetCurrentIconState() const
{
    if (IsDisabled()) return &disabledIcon;
    if (pressed) return &pressedIcon;
    return IsFocus() ? &focusIcon : &normalIcon;
}

bool __cdecl Button::GetProperties(ConfigData& data, bool compact) const
{
    const PString& icon = pressedIcon;
    const PString& border = pressedBorder;
    if (!compact || icon.Text()) data(PString("Pressed")) << icon;
    if (!compact || border.Text()) data(PString("PressedBorder")) << border;
    data(PString("Sticky")) << IsSticky();
    return Static::GetProperties(data, compact);
}

bool __cdecl Button::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    bool sticky = IsSticky();
    if (const auto& icon = data(PString("Pressed"))) icon >> static_cast<PString&>(pressedIcon);
    if (const auto& border = data(PString("PressedBorder"))) border >> static_cast<PString&>(pressedBorder);
    data(PString("Sticky")) >> sticky;
    SetSticky(sticky);
    return Static::SetProperties(data, tree);
}

void __cdecl Button::Dump(Console& console) const
{
    Region::Dump(console);
    console.Printf(" - Index: %d Offset: %d\n", cursorIndex, cursorPosition);
    console.Printf(" - Callback  : %s -> %s\n", "OnClick", "");
}

}  // namespace Jet::UI
