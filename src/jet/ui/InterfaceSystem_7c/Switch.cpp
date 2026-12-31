#include "Switch.h"

#include "Desktop.h"

namespace Jet::UI {
namespace {

const PString kOn("On"), kGrey("Grey"), kOffText("OffText");
const PString kOffPressed("OffPressed"), kOffNormal("OffNormal"), kOffFocus("OffFocus");
const PString kOffFocusBorder("OffFocusBorder"), kOffNormalBorder("OffNormalBorder"), kOffPressedBorder("OffPressedBorder");
const PString kUpdate("OnUpdate"), kSwitchOn("OnSwOn"), kSwitchOff("OnSwOff");
const PString kTrue("True"), kFalse("False");

// State numbers are normal, pressed, focus, unlike the order of the stored handles.
template <class Handle>
Handle& InitOffState(const ResourceDatabase* db, const PString& name, Handle& target, const Handle& fallback)
{
    target.Init(db, name, false);
    if (!target) target.InitDefault(fallback);
    return target;
}

}  // namespace

Switch::Switch() : on(false), grey(false)
{
    JET_LAYOUT32(offsetof(Switch, onSwitch) == 0x178 && offsetof(Switch, offText) == 0x1e4);
}

Switch::~Switch() = default;
Check::Check() = default;
Check::~Check() = default;
Radio::Radio() = default;
Radio::~Radio() = default;

bool __cdecl Switch::Init()
{
    EditBox::Init();
    return true;
}

void __cdecl Switch::InitReference()
{
    if (IsReference()) on = GetValueBool();
}

void __cdecl Switch::SetCallback(const PString& key, const CallBack& callback)
{
    if (key == kUpdate) onSwitch = callback;
    else if (key == kSwitchOn) onSwitchOn = callback;
    else if (key == kSwitchOff) onSwitchOff = callback;
    else Button::SetCallback(key, callback);
}

bool __cdecl Switch::IsOn() const { return on; }
bool __cdecl Switch::IsOff() const { return !IsOn(); }
bool __cdecl Switch::IsGrey() const { return grey; }

void __cdecl Switch::SetGrey(bool value)
{
    grey = value;
    UpdateState();
}

bool __cdecl Switch::GetValueBool() const
{
    return IsConfigReference() ? reference != &ConfigData::unknownItem : IsOn();
}

void __cdecl Switch::SetSwOn(bool value)
{
    on = value;
    if (IsConfigReference()) *reference << (value ? kTrue : kFalse);
    UpdateState();
}

void __cdecl Switch::SetValueBool(bool value) { SetSwOn(value); }

void __cdecl Switch::SetValueString(const PString& value)
{
    offText = value;
    EditBox::SetValueString(value);
}

void __cdecl Switch::SetOnText(const PString& value) { EditBox::SetValueString(value); }
void __cdecl Switch::SetOffText(const PString& value) { offText = value; }
PString __cdecl Switch::GetOnText() const { return EditBox::GetValueString(); }
PString __cdecl Switch::GetOffText() const { return offText; }

void __cdecl Switch::UpdateState()
{
    SetDisplayText(IsOn() || IsEdit() ? &GetText() : &offText);
    EditBox::UpdateState();
}

bool __cdecl Switch::LostKeyFocus()
{
    if (IsEdit()) offText = GetText();
    return EditBox::LostKeyFocus();
}

bool __cdecl Switch::LClick(Region** path, const Point& point)
{
    return Button::LClick(path, point);
}

bool __cdecl Switch::DoubleLClick(Region**, const Point&)
{
    if (IsGroupDoubleClick()) {
        DoubleClickSelect();
        OnClick();
    }
    return true;
}

bool __cdecl Switch::LUp(Region**, const Point&, bool click)
{
    const bool wasOn = IsOn();
    SetPressed(false);
    const bool next = IsListSelected() || !IsOn();
    SetSwOn(next);
    UpdateState();
    SetDirty();

    // Group selection can change the state again before the transition callback.
    if (click && next == IsOn()) {
        Select();
        if (IsOn() != wasOn) (next ? onSwitchOn : onSwitchOff)();
    }
    onSwitch();
    return true;
}

void __cdecl Switch::SelectSame() { SetSwOn(true); }

void __cdecl Switch::Unselect()
{
    if (!IsOn()) return;
    SetSwOn(false);
    onSwitchOff();
    UpdateState();
}

// Checks keep their state when another member of the group is selected.
void __cdecl Check::SelectSame() { GControl::SelectSame(); }
void __cdecl Check::Unselect() { GControl::Unselect(); }

void __cdecl Radio::Select()
{
    SetSwOn(true);
    GControl::Select();
    SetDirty();
}

void __cdecl Switch::SetDefaults()
{
    Button::SetDefaults();
    InitControlGraphics();
}

void __cdecl Switch::SetDefaultGraphics(const PString& value) { Region::SetDefaultGraphics(value); }
void __cdecl Radio::SetDefaultGraphics(const PString& value) { Region::SetDefaultGraphics(value); }
void __cdecl Check::SetDefaultGraphics(const PString& value) { Region::SetDefaultGraphics(value); }

void __cdecl Switch::SetNewDefaults()
{
    SetText(kOn);
    offText = PString("Off");
    SetDefaultGraphics(PString("Switch"));
}

void __cdecl Radio::SetNewDefaults()
{
    SetOnText(PString("Radio On"));
    SetOffText(PString("Radio Off"));
    SetDefaultGraphics(PString("Radio"));
}

void __cdecl Check::SetNewDefaults()
{
    SetOnText(PString("CheckOn"));
    SetOffText(PString("CheckOff"));
    SetDefaultGraphics(PString("Check"));
}

bool __cdecl Switch::GetProperties(ConfigData& data, bool all) const
{
    data(kOn) << on;
    data(kGrey) << grey;
    auto write = [&](const PString& key, const PString& value) {
        if (!all || value.Text()) data(key) << value;
    };
    write(kOffText, offText);
    write(kOffPressed, offPressedIcon);
    write(kOffNormal, offIcon);
    write(kOffFocus, offFocusIcon);
    write(kOffFocusBorder, offFocusBorder);
    write(kOffNormalBorder, offBorder);
    write(kOffPressedBorder, offPressedBorder);
    return Button::GetProperties(data, all);
}

bool __cdecl Switch::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    bool isOn = on, isGrey = grey;
    data(kOn) >> isOn;
    data(kGrey) >> isGrey;
    data(kOffText) >> offText;
    on = isOn;
    grey = isGrey;
    auto read = [&](const PString& key, PString& value) {
        const ConfigData& item = data(key);
        if (&item != &ConfigData::unknownItem) item >> value;
    };
    read(kOffPressed, offPressedIcon);
    read(kOffNormal, offIcon);
    read(kOffFocus, offFocusIcon);
    read(kOffFocusBorder, offFocusBorder);
    read(kOffNormalBorder, offBorder);
    read(kOffPressedBorder, offPressedBorder);
    return Button::SetProperties(data, tree);
}

void __cdecl Switch::InitGraphics()
{
    InitControlGraphics();
    Button::InitGraphics();
}

void __cdecl Switch::InitControlGraphics()
{
    const auto* db = GetResourceDatabase();
    offBorder.Init(db);
    offFocusBorder.Init(db);
    offPressedBorder.Init(db);
    offIcon.Init(db);
    offFocusIcon.Init(db);
    offPressedIcon.Init(db);
}

void Switch::DefaultOffIcons()
{
    if (!offIcon) offIcon.InitDefault(normalIcon);
    if (!offFocusIcon) offFocusIcon.InitDefault(focusIcon);
    if (!offPressedIcon) offPressedIcon.InitDefault(pressedIcon);
}

void Switch::DefaultOffBorders()
{
    if (!offBorder) offBorder.InitDefault(normalBorder);
    if (!offFocusBorder) offFocusBorder.InitDefault(focusBorder);
    if (!offPressedBorder) offPressedBorder.InitDefault(pressedBorder);
}

void __cdecl Switch::InitMissingGraphics()
{
    Button::InitMissingGraphics();
    const PString graphics = GetDefaultGraphics();
    if (graphics.Text()) {
        auto init = [&](auto& handle, const char* suffix) {
            if (!handle) handle.InitDefault(GetDesktop()->database, WithSuffix(graphics, suffix));
        };
        init(offIcon, ",off.icon");
        init(offFocusIcon, ",off,focus.icon");
        init(offPressedIcon, ",off,press.icon");
        init(offBorder, ",off.bmborder");
        init(offFocusBorder, ",off,focus.bmborder");
        init(offPressedBorder, ",off,press.bmborder");
    }
    DefaultOffIcons();
    DefaultOffBorders();
}

bool __cdecl Switch::SetIcon(const PString& value)
{
    if (!Button::SetIcon(value)) return false;
    const auto* db = GetResourceDatabase();
    offIcon.Init(db, WithSuffix(value, ",off.icon"), false);
    offFocusIcon.Init(db, WithSuffix(value, ",off,focus.icon"), false);
    offPressedIcon.Init(db, WithSuffix(value, ",off,press.icon"), false);
    DefaultOffIcons();
    return true;
}

bool __cdecl Switch::SetIcon(int state, const PString& value)
{
    const auto* db = GetResourceDatabase();
    Icon* icon;
    switch (state) {
    case 4: icon = &InitOffState(db, WithSuffix(value, ".icon"), offIcon, normalIcon); break;
    case 5: icon = &InitOffState(db, WithSuffix(value, ".icon"), offPressedIcon, pressedIcon); break;
    case 6: icon = &InitOffState(db, WithSuffix(value, ".icon"), offFocusIcon, focusIcon); break;
    default: return Button::SetIcon(state, value);
    }
    SetDirty();
    return static_cast<bool>(*icon);
}

void __cdecl Switch::SetBorder(const PString& value)
{
    Button::SetBorder(value);
    const auto* db = GetResourceDatabase();
    offBorder.Init(db, WithSuffix(value, ",off.bmborder"), false);
    offFocusBorder.Init(db, WithSuffix(value, ",off,focus.bmborder"), false);
    offPressedBorder.Init(db, WithSuffix(value, ",off,press.bmborder"), false);
    DefaultOffBorders();
}

void __cdecl Switch::SetBorder(int state, const PString& value)
{
    const auto* db = GetResourceDatabase();
    switch (state) {
    case 4: InitOffState(db, WithSuffix(value, ".bmborder"), offBorder, normalBorder); break;
    case 5: InitOffState(db, WithSuffix(value, ".bmborder"), offPressedBorder, pressedBorder); break;
    case 6: InitOffState(db, WithSuffix(value, ".bmborder"), offFocusBorder, focusBorder); break;
    default: return Button::SetBorder(state, value);
    }
    SetDirty();
}

const Border* __cdecl Switch::GetCurrentBorderState() const
{
    if (IsDisabled() || IsOn()) return Button::GetCurrentBorderState();
    if (IsPressed()) return &offPressedBorder;
    return IsFocus() ? &offFocusBorder : &offBorder;
}

const Icon* __cdecl Switch::GetCurrentIconState() const
{
    if (IsDisabled() || IsOn()) return Button::GetCurrentIconState();
    if (IsPressed()) return &offPressedIcon;
    return IsFocus() ? &offFocusIcon : &offIcon;
}

Size __cdecl Switch::GetAutoSize() const
{
    const PString caption = IsEdit() ? GetText() : offText;
    Size size = EditBox::GetAutoSize();
    auto include = [&](const Icon& icon) {
        const Size measured = icon.GetAutoSize(caption.Text(), IsMultiline());
        if (measured.w > size.w) size.w = measured.w;
        if (measured.h > size.h) size.h = measured.h;
    };
    include(offIcon);
    include(offFocusIcon);
    return size;
}

}  // namespace Jet::UI
