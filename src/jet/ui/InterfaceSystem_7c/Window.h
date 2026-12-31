#pragma once

#include "Base.h"
#include "State.h"
#include <jet/FastDynamicArray.h>

namespace Jet::UI {

class Button;
class GControl;
class Menu;
class Scroller;
class Static;

class Window : public Base {
public:
    class DockedMenu : public DLListNode {
    public:
        JET_HEAP_OBJECT
        explicit DockedMenu(Menu*);
        ~DockedMenu();
        Menu* menu;
        int arrangement;
    };

    Window();
    __declspec(dllexport) ~Window() override;

    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl LUp(Region**, const Point&, bool) override;
    bool __cdecl Delta(Region**, const Point&) override;
    bool __cdecl GotFocus(Region**) override;
    bool __cdecl LostFocus(Region**) override;
    bool __cdecl GotKeyFocus() override;
    bool __cdecl KeyPress(KeyboardEvent) override;
    DNDPack* __cdecl Drag(const Mouse&) override;
    bool __cdecl DragGotFocus(DNDPack*, bool) override;
    void __cdecl DragLostFocus(DNDPack*) override;
    void __cdecl DoDrop(DNDPack*) override;
    bool __cdecl Init() override;
    void __cdecl Newsize() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    CallBack __cdecl GetCallback(const PString&) override;
    void __cdecl UnlinkControl(Region*) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl ClampResize(Rect&, Rect::Handle) override;
    void __cdecl ClampPos(Rect&) override;
    virtual Window* __cdecl IsWindow();

    bool __cdecl IsCaption();
    bool __cdecl IsFixed();
    bool __cdecl IsFramed();
    bool __cdecl IsCloseable();
    bool __cdecl IsResizing();
    bool __cdecl IsMoving();
    bool __cdecl IsResizable();
    bool __cdecl IsSnapOn();
    bool __cdecl IsCenter() const;
    void __cdecl SetCaption(bool);
    void __cdecl SetCaption(const PString&);
    void __cdecl SetFixed(bool);
    void __cdecl SetFramed(bool);
    void __cdecl SetCloseable(bool);
    void __cdecl SetResizing(bool);
    void __cdecl SetMoving(bool);
    void __cdecl SetResizable(bool);
    void __cdecl SetSnapMode(bool);
    void __cdecl SetCenter(bool);
    void __cdecl SetDefaultGraphics(const PString&);
    void __cdecl Calculate();
    Rect __cdecl GetViewRect() const;
    void __cdecl Center();
    void __cdecl StartResize();
    void __cdecl StartMove();
    bool __cdecl GotoNextTabStop();
    bool __cdecl GotoPrevTabStop();
    void __cdecl DoClose();
    void __cdecl UpdateMenuSizes();
    void __cdecl RemoveMenuFromBar(Menu*);
    void __cdecl DropMenuBarToFrame(Menu*);
    int __cdecl CheckFrameDropForBound(const Rect&);
    void __cdecl AddItem(GControl*);

protected:
    void __cdecl RefreshConfig() override;
    void __cdecl HideCaption();
    void __cdecl ShowCaption();
    Point __cdecl GetViewPos() const;
    Size __cdecl GetViewSize() const;
    void __cdecl UpdateViewLocation();
    void __cdecl CalculateSnapLines();
    Point __cdecl SnapToLines(const Point&);
    void __cdecl ShowSnapLines();
    static int snapSize;

private:
    void StartDrag(bool resize);
    void SetCaptionVisible(bool);

    Rect::Handle resizeHandle;     // +0xb8
    unsigned caption : 1;
    unsigned fixed : 1;
    unsigned framed : 1;
    unsigned closeable : 1;
    unsigned moving : 1;
    unsigned resizing : 1;
    unsigned resizable : 1;
    unsigned reservedBit : 1 = 0;
    unsigned snap : 1;
    unsigned centered : 1;
    unsigned reservedBits : 22 = 0;
    Rect savedFrame;               // +0xc0
    Size minSize;                  // +0xd0
    Point prevIcon;

protected:
    Static* title;                 // +0xe0
    Button* closeButton;
    Scroller* view;

private:
    CallBack onClose, onMove;      // +0xec
    Size menuSize;
    FastDynamicArray<int> horizontal, vertical; // +0xfc
    DLList<DockedMenu> menus;      // +0x104
};
JET_LAYOUT32(sizeof(Window::DockedMenu) == 0x10);
JET_LAYOUT32(sizeof(Window) == 0x11c);

class RollUp : public Window {
public:
    RollUp();
    bool __cdecl Init() override;
    bool __cdecl Timer() override;
    void __cdecl Newsize() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    CallBack __cdecl GetCallback(const PString&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl ClampResize(Rect&, Rect::Handle) override;

private:
    void __cdecl DoRollUp();
    Button* rollButton;            // +0x110
    unsigned rolled : 1;
    int oldHeight;
    Rect oldFrame;
    CallBack onRollUp;             // +0x12c
};
JET_LAYOUT32(sizeof(RollUp) == 0x13c);

}  // namespace Jet::UI
