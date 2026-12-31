#pragma once

#include "Dialog.h"
#include "State.h"

namespace Jet::UI {

class GControl;

class DialogMessage : public Dialog {
public:
    __declspec(dllexport) ~DialogMessage() override;
    bool __cdecl Init() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    void __cdecl SetMessage(const PString&, unsigned);
    void __cdecl SetCaption(const PString&);
    void __cdecl SetOk();

protected:
    friend class Jet::PluginFactoryOf<DialogMessage, Region>;
    DialogMessage();

private:
    void __cdecl OnYes();
    void __cdecl OnNo();
    void __cdecl OnCancel();
    void __cdecl Resize(const Size&);
    CallBack yes, no, cancel;
};
JET_LAYOUT32(sizeof(DialogMessage) == 0xf8);

class DialogPopup : public Dialog {
public:
    DialogPopup();
    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl LUp(Region**, const Point&, bool) override;
    bool __cdecl KeyPress(KeyboardEvent) override;
    void __cdecl UnlinkControl(Region*) override;
    void __cdecl AddControl(Region*) override;
    virtual bool __cdecl HasPopups() const;
    void ClosePopups();

private:
    struct Popup : DLListNode {
        JET_HEAP_OBJECT
        explicit Popup(Region*);
        ~Popup();
        Region* control;
        Region* parent;
        Point position;
        bool hadCanvas;
    };
    void Restore(Popup*);
    DLList<Popup> popups;
};
JET_LAYOUT32(sizeof(DialogPopup) == 0xf8);

class DialogQuery : public Dialog {
public:
    bool __cdecl Init() override;
    bool __cdecl Timer() override;

private:
    Region* window = nullptr;
    Region* message = nullptr;
    CallBack callbacks[3];
    Region* buttons[3] = {};
};
JET_LAYOUT32(sizeof(DialogQuery) == 0x10c);

class DialogToolTip : public Dialog {
public:
    DialogToolTip();
    bool __cdecl Init() override;
    bool __cdecl Timer() override;

private:
    GControl* tip = nullptr;
    unsigned state[3] = {};
    unsigned long delay = 2000;
    unsigned long duration = 8000;
    unsigned active : 1 = 0;
    Point position;
};
JET_LAYOUT32(sizeof(DialogToolTip) == 0x110);

}  // namespace Jet::UI
