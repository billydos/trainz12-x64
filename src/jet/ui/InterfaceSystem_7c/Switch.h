#pragma once

#include "Button.h"

namespace Jet::UI {

class Switch : public Button {
public:
    Switch();
    ~Switch() override;

    bool __cdecl LClick(Region**, const Point&) override;
    bool __cdecl DoubleLClick(Region**, const Point&) override;
    bool __cdecl LUp(Region**, const Point&, bool) override;
    bool __cdecl LostKeyFocus() override;
    bool __cdecl Init() override;
    void __cdecl InitGraphics() override;
    void __cdecl InitMissingGraphics() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl SetBorder(const PString&) override;
    void __cdecl SetBorder(int, const PString&) override;
    const Border* __cdecl GetCurrentBorderState() const override;
    bool __cdecl GetValueBool() const override;
    void __cdecl SetValueBool(bool) override;
    void __cdecl SetValueString(const PString&) override;
    void __cdecl InitReference() override;
    void __cdecl SelectSame() override;
    void __cdecl Unselect() override;
    bool __cdecl IsOn() const override;
    Size __cdecl GetAutoSize() const override;
    bool __cdecl SetIcon(const PString&) override;
    bool __cdecl SetIcon(int, const PString&) override;
    void __cdecl UpdateState() override;
    const Icon* __cdecl GetCurrentIconState() const override;

    virtual void __cdecl SetOnText(const PString&);
    virtual void __cdecl SetOffText(const PString&);
    virtual PString __cdecl GetOnText() const;
    virtual PString __cdecl GetOffText() const;
    virtual void __cdecl SetGrey(bool);
    virtual bool __cdecl IsGrey() const;

    void __cdecl SetSwOn(bool);
    bool __cdecl IsOff() const;
    void __cdecl SetDefaultGraphics(const PString&);
    void __cdecl InitControlGraphics();

protected:
    CallBack onSwitch, onSwitchOn, onSwitchOff;
    Icon offIcon, offFocusIcon, offPressedIcon, offDisabledIcon;
    Border offBorder, offFocusBorder, offPressedBorder, offDisabledBorder;
    PString offText;
    bool on : 1;
    bool grey : 1;

private:
    void DefaultOffIcons();
    void DefaultOffBorders();
};

class Radio : public Switch {
public:
    Radio();
    __declspec(dllexport) ~Radio() override;
    void __cdecl Select() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetDefaultGraphics(const PString&);
};
JET_LAYOUT32(sizeof(Radio) == 0x1f8);

class Check : public Switch {
public:
    Check();
    __declspec(dllexport) ~Check() override;
    void __cdecl SelectSame() override;
    void __cdecl Unselect() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetDefaultGraphics(const PString&);
};
JET_LAYOUT32(sizeof(Check) == 0x1f8);

}  // namespace Jet::UI
