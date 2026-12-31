#pragma once

#include "EditBox.h"

namespace Jet::UI {

class Static : public EditBox {
public:
    Static();
    ~Static() override;

    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl GotKeyFocus() override;
    void __cdecl GotEditFocus(const Point&) override;
    void __cdecl Newsize() override;
    void __cdecl SetNewDefaults() override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    virtual int __cdecl GetAutoHeight() const;

    void __cdecl SetDefaultGraphics(const PString&);
    bool __cdecl GetIsAutoHeight() const;
    void __cdecl SetIsAutoHeight(bool);

private:
    unsigned autoHeight : 1;  // +0x14c
};

class Button : public Static {
public:
    Button();
    ~Button() override;

    bool __cdecl LClick(Region**, const Point&) override;
    bool __cdecl DoubleLClick(Region**, const Point&) override;
    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl LUp(Region**, const Point&, bool) override;
    bool __cdecl GotFocus(Region**) override;
    bool __cdecl LostFocus(Region**) override;
    bool __cdecl Init() override;
    void __cdecl InitGraphics() override;
    void __cdecl InitMissingGraphics() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl Dump(Console&) const override;
    void __cdecl SetBorder(const PString&) override;
    void __cdecl SetBorder(int, const PString&) override;
    bool __cdecl SetIcon(const PString&) override;
    bool __cdecl SetIcon(int, const PString&) override;
    const Icon* __cdecl GetCurrentIconState() const override;

    void __cdecl SetDefaultGraphics(const PString&);
    void __cdecl InitControlGraphics();
    bool __cdecl IsPressed() const;
    void __cdecl SetPressed(bool);
    const Icon& __cdecl GetPressedIcon() const;

protected:
    bool __cdecl NormalKeyPress(KeyboardEvent) override;
    const Border* __cdecl GetCurrentBorderState() const override;
    const Border& __cdecl GetPressedBorder() const;
    void __cdecl OnClick();

    CallBack onClick, onDown, onUp;
    Icon pressedIcon;         // +0x15c
    Border pressedBorder;
    unsigned pressed : 1;
};

}  // namespace Jet::UI
