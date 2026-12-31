#pragma once

#include "GControl.h"

namespace Jet::UI {

class EditBox;
class Scroller;
class Switch;

class DropDown : public GControl {
public:
    DropDown();
    __declspec(dllexport) ~DropDown() override;

    bool __cdecl GotFocus(Region**) override;
    bool __cdecl LostFocus(Region**) override;
    bool __cdecl GotKeyFocus() override;
    bool __cdecl LostKeyFocus() override;
    bool __cdecl KeyPress(KeyboardEvent) override;
    bool __cdecl Init() override;
    void __cdecl Shutdown() override;
    void __cdecl Newsize() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    CallBack __cdecl GetCallback(const PString&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    const PString __cdecl GetValueString() const override;
    void __cdecl SetValueString(const PString&) override;

    void __cdecl SetDefaultGraphics(const PString&);
    Scroller* __cdecl GetScroller();
    void __cdecl PopDown();
    void __cdecl PopUp();
    void __cdecl AddItem(const PString&);
    void __cdecl AddItem(GControl*);
    void __cdecl RemoveItem(GControl*);
    void __cdecl DeleteItem(GControl*);
    void __cdecl DeleteAll();

private:
    void __cdecl CreateDropDownEdit();
    void __cdecl CreateDropDownButton();
    void __cdecl CreateDropDownList();
    void __cdecl DoToggleDropDown();
    void __cdecl DoSelectItem();

    unsigned long maxHeight;  // +0xd4
    EditBox* edit;
    Switch* button;
    Scroller* list;
    CallBack onUpdate, onBeforePopDown;
    unsigned dropped : 1;    // +0xec
    unsigned reserved[2];
};
JET_LAYOUT32(sizeof(DropDown) == 0x104);

}  // namespace Jet::UI
