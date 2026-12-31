#pragma once

#include "Group.h"

namespace Jet::UI {

class Static;

class Row : public Group {
public:
    Row();
    __declspec(dllexport) ~Row() override;

    bool __cdecl LClick(Region**, const Point&) override;
    bool __cdecl DoubleLClick(Region**, const Point&) override;
    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl LUp(Region**, const Point&, bool) override;
    bool __cdecl GotFocus(Region**) override;
    bool __cdecl LostFocus(Region**) override;
    void __cdecl InitGraphics() override;
    void __cdecl InitMissingGraphics() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl SetBorder(const PString&) override;
    void __cdecl SetBorder(int, const PString&) override;
    const Border* __cdecl GetCurrentBorderState() const override;
    void __cdecl Select() override;
    void __cdecl DoubleClickSelect() override;
    void __cdecl SelectSame() override;
    void __cdecl Unselect() override;
    bool __cdecl IsOn() const override;

    void __cdecl InitControlGraphics();
    void __cdecl SetDefaultGraphics(const PString&);

private:
    Border selectNormalBorder;  // +0x12c
    Border selectFocusBorder;   // +0x134
    bool on;                    // +0x13c
};
JET_LAYOUT32(sizeof(Row) == 0x14c);

class Cluster : public Group {
public:
    Cluster();
    __declspec(dllexport) ~Cluster() override;

    bool __cdecl Init() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl UnlinkControl(Region*) override;
    void __cdecl ClampResize(Rect&, Rect::Handle) override;
    const Rect __cdecl GetViewRect() const override;
    virtual void __cdecl SetTitle(bool);

    void __cdecl SetDefaultGraphics(const PString&);

private:
    int __cdecl GetTopOffset() const;

    bool hasTitle;  // +0x12c
    Static* title;  // +0x130
};
JET_LAYOUT32(sizeof(Cluster) == 0x140);

}  // namespace Jet::UI
