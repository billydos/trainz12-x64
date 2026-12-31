#pragma once

#include "Group.h"
#include "Switch.h"

namespace Jet::UI {

class Cursor;
class Menu;

struct MenuInfo {
    const char* caption;
    const char* name;
    const char* function;
    Group::Arrange arrangement;
    MenuInfo* items;
};
JET_LAYOUT32(sizeof(MenuInfo) == 0x14);

class MenuItem : public Switch {
public:
    MenuItem();
    __declspec(dllexport) ~MenuItem() override;

    bool __cdecl LClick(Region**, const Point&) override;
    bool __cdecl DoubleLClick(Region**, const Point&) override;
    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl LUp(Region**, const Point&, bool) override;
    bool __cdecl GotFocus(Region**) override;
    bool __cdecl LostFocus(Region**) override;
    bool __cdecl DragGotFocus(DNDPack*, bool) override;
    void __cdecl DragLostFocus(DNDPack*) override;
    void __cdecl DoDrop(DNDPack*) override;
    bool __cdecl Init() override;
    void __cdecl NewPos() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl SetValueInt(int) override;
    void __cdecl SetValueFloat(float) override;
    void __cdecl SetValueString(const PString&) override;
    void __cdecl Select() override;
    void __cdecl Unselect() override;

    void __cdecl AttachMenu(Menu*);
    Menu* __cdecl DetachMenu();
    void __cdecl ShowSubMenu();
    void __cdecl HideSubMenu();
    void __cdecl SetDefaultGraphics(const PString&);

private:
    void __cdecl HideRoot();
    void __cdecl SelectItem();

    CallBack onSelect;  // +0x1ec
    Menu* subMenu;      // +0x1f0
};
JET_LAYOUT32(sizeof(MenuItem) == 0x200);

class Menu : public Group {
public:
    Menu();
    __declspec(dllexport) ~Menu() override;

    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl LUp(Region**, const Point&, bool) override;
    bool __cdecl Delta(Region**, const Point&) override;
    bool __cdecl KeyPress(KeyboardEvent) override;
    bool __cdecl DragGotFocus(DNDPack*, bool) override;
    void __cdecl DragMoved(DNDPack*, const Point&) override;
    void __cdecl DragLostFocus(DNDPack*) override;
    void __cdecl DoDrop(DNDPack*) override;
    bool __cdecl Init() override;
    void __cdecl Shutdown() override;
    void __cdecl NewsizeSub(Region*) override;
    void __cdecl NewPos() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    void __cdecl AddControl(Region*) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl RefreshConfig() override;
    void __cdecl Unlink() override;
    void __cdecl Dump(Console&) const override;
    void __cdecl SetViewSize(const Size&) override;
    const Size __cdecl GetViewSize() const override;
    const Point __cdecl GetViewPos() const override;
    const Rect __cdecl GetViewRect() const override;
    void __cdecl FocusObject(GControl*) override;
    void __cdecl InsertPre(Region*) override;

    void __cdecl SetCaption(const PString&);
    PString __cdecl GetCaption() const;
    void __cdecl SetDocked(bool);
    bool __cdecl IsDocked() const;
    void __cdecl SetSubMenu(MenuItem*);
    MenuItem* __cdecl GetMenuItem() const;
    void __cdecl SetRoot(bool);
    bool __cdecl IsRoot() const;
    bool __cdecl IsPopup() const;
    void __cdecl SetupMenuStructure(Region*, MenuInfo*);
    MenuItem* __cdecl AddItem(const PString&);
    void __cdecl Show(const Point&);
    void __cdecl Hide();
    void __cdecl SetDefaultGraphics(const PString&);

private:
    void __cdecl ArrangeAll(Region*) override;
    const Point __cdecl GetBorderOffset() const;
    const Size __cdecl GetBorderSize() const;
    void __cdecl UpdateHorizontal(int);
    void __cdecl UpdateVertical(int);
    bool __cdecl IsMenuEditable() const;
    GControl* __cdecl GetInsertPos(const Point&, Point&);
    void __cdecl CursorNext();
    void __cdecl CursorPrev();
    int __cdecl GetMaximumHeight(int);
    int __cdecl GetMaximumWidth(int);

    CallBack onClose;       // +0x12c
    Static* caption;        // +0x130
    MenuItem* menuItem;     // +0x134
    enum { Idle, Resizing, Moving } dragMode;
    Rect::Handle handle;
    Rect indent;            // +0x140: left, top, right, bottom
    unsigned docked : 1;    // +0x150
    unsigned root : 1;
    unsigned popup : 1;
    unsigned active : 1;
    unsigned inserting : 1;
    Point insertPos;
    Cursor* insertCursor;   // +0x15c
};
JET_LAYOUT32(sizeof(Menu) == 0x16c);

}  // namespace Jet::UI
