#pragma once

#include "GControl.h"

namespace Jet::UI {

class Scroller;
class Static;
class Switch;

class Tab : public GControl {
public:
    Tab();
    __declspec(dllexport) ~Tab() override;

    bool __cdecl DragGotFocus(DNDPack*, bool) override;
    void __cdecl DoDrop(DNDPack*) override;
    bool __cdecl Init() override;
    void __cdecl Newsize() override;
    void __cdecl NewsizeSub(Region*) override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl RefreshConfig() override;
    void __cdecl ClampResize(Rect&, Rect::Handle) override;
    void __cdecl Unlink() override;
    void __cdecl Select() override;
    void __cdecl Unselect() override;
    bool __cdecl IsOn() const override;

    Scroller* __cdecl GetTabSheet() const;
    void __cdecl TabSelect();
    void __cdecl SetTabVisible(bool);
    bool __cdecl IsTabVisible() const;
    void __cdecl SetTabHeight(unsigned);
    void __cdecl SetCaption(const PString&);
    PString __cdecl GetCaption() const;
    void __cdecl SetDefaultGraphics(const PString&);
    void __cdecl SetTabButtonPos(const Point&);
    const Size __cdecl GetTabButtonSize() const;

private:
    void ApplySelection(bool selected);

    Switch* button;
    Scroller* sheet;
    long overlap;
};
JET_LAYOUT32(sizeof(Tab) == 0xec);

class SplitWin : public GControl {
public:
    enum Orientation : int { Horizontal, Vertical };

    SplitWin();
    __declspec(dllexport) ~SplitWin() override;

    bool __cdecl Init() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl SetDefaultGraphics(const PString&);
    Orientation __cdecl GetOrientation() const;
    bool __cdecl SetOrientation(Orientation);
    float __cdecl GetSplitRatio() const;
    bool __cdecl SetSplitRatio(float);
    int __cdecl GetMinViewHeight() const;
    void __cdecl SetMinViewHeight(int);
    int __cdecl GetSplitBarWidth() const;
    bool __cdecl SetSplitBarWidth(int);

protected:
    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl LUp(Region**, const Point&, bool) override;
    bool __cdecl Delta(Region**, const Point&) override;
    void __cdecl Newsize() override;
    void __cdecl RefreshConfig() override;
    void __cdecl ValidateMinViewHeight();
    void __cdecl ValidateBarWidth();
    void __cdecl ValidateSplitRatio();
    void __cdecl MinViewHeightChanged();
    void __cdecl OrientationChanged();
    void __cdecl SplitBarWidthChanged();
    void __cdecl SplitRatioChanged();
    void __cdecl Recalc();
    void __cdecl MoveSplitBarDelta(const Point&);

private:
    float splitRatio;
    int barWidth;
    int minViewHeight;
    Orientation orientation;
    int dragOrigin;
    Static* bar;
    Scroller* first;
    Scroller* second;
};
JET_LAYOUT32(sizeof(SplitWin) == 0x100);

}  // namespace Jet::UI
