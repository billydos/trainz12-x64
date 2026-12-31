#pragma once

#include "GControl.h"

namespace Jet::UI {

class Progress : public GControl {
public:
    enum Mode : int { LeftToRight, RightToLeft, TopToBottom, BottomToTop };

    Progress();
    __declspec(dllexport) ~Progress() override;

    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl LUp(Region**, const Point&, bool) override;
    bool __cdecl Delta(Region**, const Point&) override;
    void __cdecl InitGraphics() override;
    void __cdecl InitMissingGraphics() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    CallBack __cdecl GetCallback(const PString&) override;
    void __cdecl PaintThis(Bitmap&, const Rect&, const Rect&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl ClampResize(Rect&, Rect::Handle) override;
    void __cdecl SetBorder(const PString&) override;
    void __cdecl SetBorder(int, const PString&) override;
    int __cdecl GetValueInt() const override;
    const PString __cdecl GetValueString() const override;
    void __cdecl SetValueInt(int) override;

    virtual void __cdecl SetOrientation(Mode);
    virtual void __cdecl Recalc();
    virtual void __cdecl Inc();
    virtual void __cdecl Dec();
    virtual void __cdecl SetTotalItems(int);
    virtual void __cdecl SetDisplayedItems(int);
    virtual void __cdecl IncPage();
    virtual void __cdecl DecPage();

    Mode __cdecl GetOrientation();
    void __cdecl SetInc(unsigned long);
    void __cdecl DoInc();
    void __cdecl DoDec();
    bool __cdecl IsReadOnly() const;
    void __cdecl SetReadOnly(bool);
    int __cdecl GetTotalItems() const;
    int __cdecl GetDisplayedItems();
    int __cdecl GetCurrentItem() const;
    void __cdecl SetCurrentItem(int);
    const Rect __cdecl GetRect();
    void __cdecl InitControlGraphics();
    void __cdecl SetDefaultGraphics(const PString&);
    void __cdecl SetProgressBitmap(const Image&);

protected:
    void __cdecl DrawBarAt(Bitmap&, const Rect&, const Rect&);

    Mode orientation;
    int displayedItems, totalItems, currentItem, increment;
    unsigned readOnly : 1;
    int dragStart;
    CallBack onChange;
    Border bar;
};
JET_LAYOUT32(sizeof(Progress) == 0x108);

}  // namespace Jet::UI
