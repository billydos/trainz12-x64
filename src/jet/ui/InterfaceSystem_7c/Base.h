#pragma once

#include "Border.h"
#include "Region.h"

namespace Jet::UI {

PString WithSuffix(const PString& name, const char* suffix);

class Base : public Region {
public:
    Base();
    __declspec(dllexport) ~Base() override;

    bool __cdecl GotFocus(Region**) override;
    bool __cdecl LostFocus(Region**) override;
    bool __cdecl Init() override;
    void __cdecl InitGraphics() override;
    void __cdecl InitMissingGraphics() override;
    void __cdecl SetDefaults() override;
    void __cdecl PaintBackground(Bitmap&, const Rect&, const Rect&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;

    virtual void __cdecl SetBorder(const PString&);
    virtual void __cdecl SetBorder(int, const PString&);
    virtual void __cdecl SetBorder(const ResourceDatabase&, const PString&);
    void __cdecl InitBorders();

protected:
    virtual const Border* __cdecl GetCurrentBorderState() const;
    const Border& __cdecl GetNormalBorder() const;
    const Border& __cdecl GetFocusBorder() const;
    const Border& __cdecl GetDisabledBorder() const;
    void __cdecl UpdateBorderState();

    Border normalBorder;          // +0x9c
    Border focusBorder;           // +0xa4
    Border disabledBorder;        // +0xac
    const Border* currentBorder;  // +0xb4

private:
    void LoadBorders(const ResourceDatabase*, const PString&);
    void DefaultBorders();
};
JET_LAYOUT32(sizeof(Base) == 0xc4);

class Auxiliary : public Region {
public:
    Auxiliary();
    void __cdecl SetDefaults() override;
    bool __cdecl IsOpaque() const override;
    void __cdecl UnlinkControl(Region*) override;
    void __cdecl AddControl(Region*) override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl SetVisible(bool) override;
    void SetClipping(const Rect&);
    void SetCanvasOffset(int, int);
};
JET_LAYOUT32(sizeof(Auxiliary) == 0xa8);

}  // namespace Jet::UI
