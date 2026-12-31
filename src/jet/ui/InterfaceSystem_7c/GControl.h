#pragma once

#include "CallBack.h"
#include "Handles.h"
#include "Value.h"
#include <jet/Config.h>

namespace Jet::UI {

class GControl : public Value {
public:
    GControl();
    __declspec(dllexport) ~GControl() override;

    bool __cdecl GotFocus(Region**) override;
    DNDPack* __cdecl Drag(const Mouse&) override;
    bool __cdecl DragGotFocus(DNDPack*, bool) override;
    void __cdecl DragLostFocus(DNDPack*) override;
    void __cdecl DoDrop(DNDPack*) override;
    void __cdecl Newsize() override;
    void __cdecl NewPos() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;

    virtual void __cdecl Select();
    virtual void __cdecl DoubleClickSelect();
    virtual void __cdecl SelectSame();
    virtual void __cdecl Unselect();
    virtual void __cdecl SetColumn(int, int);
    virtual bool __cdecl IsOn() const;
    virtual Size __cdecl GetAutoSize() const;
    bool __cdecl IsGroupDoubleClick() const;

    CallBack onDrag;           // +0xc8
    CallBack onDragGotFocus;   // +0xcc
    CallBack onDragLostFocus;  // +0xd0
};
JET_LAYOUT32(sizeof(GControl) == 0xe0);

class Custom : public GControl {
public:
    Custom();
    __declspec(dllexport) ~Custom() override;

    void __cdecl InitGraphics() override;
    void __cdecl InitMissingGraphics() override;
    void __cdecl SetDefaults() override;
    void __cdecl PaintBackground(Bitmap&, const Rect&, const Rect&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl InitBorders();

private:
    int __cdecl GetTopOffset() const;

    ConfigData properties;  // +0xd4
    Border border;          // +0xe4
    Icon icon;              // +0xec
};
JET_LAYOUT32(sizeof(Custom) == 0x108);

class Sep : public GControl {
public:
    Sep();
    __declspec(dllexport) ~Sep() override;

    void __cdecl SetDefaults() override;
    void __cdecl PaintThis(Bitmap&, const Rect&, const Rect&) override;
    void __cdecl ClampResize(Rect&, Rect::Handle) override;
};
JET_LAYOUT32(sizeof(Sep) == 0xe0);

}  // namespace Jet::UI
