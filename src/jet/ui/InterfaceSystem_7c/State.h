#pragma once

#include "CallBack.h"
#include "jet/Config.h"
#include "jet/Math.h"
#include "jet/SmallTypes.h"

namespace Jet {

class SelectionBox;
class InputUIExtensionState {
public:
    unsigned long data;
};

// The endpoints are complete objects; links point at the embedded DLListNode.
template<class T>
class DLList {
public:
    T* first = nullptr;
    T* last = nullptr;
    unsigned count = 0;

    ~DLList() { Clear(); }
    T* First() const { return first; }
    T* Next(T* item) const { return static_cast<T*>(item->next); }

    void Add(T* item) {
        item->prev = last;
        item->next = nullptr;
        if (last) last->next = item;
        else first = item;
        last = item;
        ++count;
    }

    void Remove(T* item) {
        if (item->prev) item->prev->next = item->next;
        else first = Next(item);
        if (item->next) item->next->prev = item->prev;
        else last = static_cast<T*>(item->prev);
        item->next = item->prev = nullptr;
        --count;
    }

    void Clear() {
        while (first) {
            T* item = first;
            Remove(item);
            delete item;
        }
    }
};

namespace UI {

class Desktop;
class Dialog;
class GControl;
class Region;
class SelectBase;

class Mouse {
public:
    Point pos;
    unsigned char modifiers;
    unsigned char buttons;
};

struct FocusStack {
    Region* object;
    Region* stack[50];
    Region** top;
    unsigned char flags;

    void Set(Region*);
    void Reset();
    void Change(Region*);
};

struct ClipboardItem : DLListNode {
    JET_HEAP_OBJECT
    ConfigData data;
    Point offset;
    ClipboardItem(const ConfigData& d, Point p) : data(d), offset(p) {}
};

struct EventBind : DLListNode {
    JET_HEAP_OBJECT
    unsigned state;
    PString name;
    CallBack callback;
};

struct EventList {
    DLListNode root;
    unsigned count;
};

struct EventEntry {
    JET_HEAP_OBJECT
    EventEntry* next;
    EventEntry* prev;
    PString name;
    EventList* list;
};

struct CallbackEntry {
    JET_HEAP_OBJECT
    // Drop the target while its registry name is still alive.
    ~CallbackEntry() { callback = CallBack(); }
    CallbackEntry* next;
    CallbackEntry* prev;
    CallBack callback;
    PString name;
};

class CallBackSystem {
public:
    JET_HEAP_OBJECT
    CallBackSystem();
    ~CallBackSystem();
    static Desktop* desktop;
    static CallBackSystem* current;
    EventEntry* events = nullptr;
    EventEntry* eventsTail = nullptr;
    unsigned eventCount = 0;
    CallbackEntry* callbacks = nullptr;
    CallbackEntry* callbacksTail = nullptr;
    unsigned callbackCount = 0;
    EventEntry* savedEvents = nullptr;
    EventEntry* savedEventsTail = nullptr;
    unsigned savedEventCount = 0;
    unsigned reserved;
};

class State : public ReferenceCount {
    friend class Desktop;
    friend class InterfaceSystem;
    friend class Region;
public:
    JET_HEAP_OBJECT
    explicit State(const PString&);

    virtual CallBack __cdecl GetCallback(const PString&);
    virtual void __cdecl SetCallback(const PString&, const CallBack&);
    virtual void __cdecl UpdateToolTips();
    virtual void __cdecl Animate();
    virtual void __cdecl UpdateInterfaceArea(OptimalRects&);
    virtual void __cdecl ResetMouseDelta();
    virtual GControl* __cdecl GetMenuFunction(char const*);
    virtual void __cdecl Init();
    virtual void __cdecl Done();
    virtual void __cdecl Open(const Mouse&, State*);
    virtual void __cdecl Close(const Mouse&, State*);
    virtual void __cdecl Cancel();
    virtual void __cdecl Update(const Mouse&);
    virtual void __cdecl Update(float);
    virtual void __cdecl UpdateAutomatic(const Mouse&);
    virtual void __cdecl LClick(const Mouse&);
    virtual void __cdecl RClick(const Mouse&);
    virtual void __cdecl DoubleRClick(const Mouse&);
    virtual void __cdecl DoubleLClick(const Mouse&);
    virtual void __cdecl LDown(const Mouse&);
    virtual void __cdecl LUp(const Mouse&);
    virtual void __cdecl RDown(const Mouse&);
    virtual void __cdecl RUp(const Mouse&);
    virtual bool __cdecl KeyDown(KeyboardEvent);
    virtual bool __cdecl CharInput(CharEvent);
    virtual void __cdecl Moved(const Mouse&, const Point&);
    virtual void __cdecl Delta(const Mouse&, const Point&);
    virtual void __cdecl LDragBegin(const Point&);
    virtual void __cdecl LDragEnd(const Point&);
    virtual void __cdecl SetKeyFocus(Region*);
    virtual void __cdecl SetFocus(Region*);
    virtual void __cdecl CheckFocus(Region*);
    virtual void __cdecl CheckKeyFocus(Region*);
    virtual void __cdecl MonoStats(Console&);
    virtual bool __cdecl IsSelectActive();
    virtual void __cdecl Paint();
    virtual void __cdecl PrePaint();
    virtual void __cdecl BindEvent(const PString&, InputUIExtensionState, const CallBack&);
    virtual void __cdecl BindKey(int, InputUIExtensionState, const CallBack&);
    virtual void __cdecl BeginSelection();
    virtual void __cdecl EndSelection();

    const PString& __cdecl GetName() const;
    Region* __cdecl GetFocus();
    Region* __cdecl GetKeyFocus();
    void __cdecl ResetDelta();
    void __cdecl SetRefresh(bool);
    bool __cdecl IsRefresh();
    void __cdecl Refresh();
    void __cdecl SetSticky(bool);
    bool __cdecl IsSticky() const;
    void __cdecl CheckVisible();
    void __cdecl Invalidate(Region*);
    bool __cdecl MouseActive();
    bool __cdecl GetForceEventContinue();
    void __cdecl SetForceEventContinue(bool);
    static void __cdecl SetDesktop(Desktop*);
    void __cdecl RegisterCallbackSystem(CallBackSystem*);
    void __cdecl BindEvent(const PString&, InputUIExtensionState, const PString&);
    void __cdecl UnbindEvent(const PString&, InputUIExtensionState);
    void __cdecl SaveEvent(const PString&, InputUIExtensionState);
    void __cdecl RestoreEvent(const PString&, InputUIExtensionState);
    void __cdecl BindKey(int, InputUIExtensionState, const PString&);
    void __cdecl UnbindKey(int, InputUIExtensionState);
    void __cdecl SaveKey(int, InputUIExtensionState);
    void __cdecl RestoreKey(int, InputUIExtensionState);
    const DLList<SelectBase>& __cdecl GetSelected() const;
    static bool __cdecl IsHandlesActive();
    static void __cdecl SetHandlesActive(bool);
    bool __cdecl IsAnimate() const;
    void __cdecl PaintSelection();
    void __cdecl ResetSelection();
    void __cdecl OnAutoResize(Region*);

protected:
    ~State() override;
    virtual void __cdecl Select_UpdateRegions();
    virtual void __cdecl Select_UpdateUBITs();

    Region* __cdecl GetObject();
    Region* __cdecl GetKeyObject();
    void __cdecl SetObjectStack(Region*);
    Region* __cdecl GetParent();
    Region** __cdecl GetStack();
    void __cdecl ResetAll();
    bool __cdecl CheckHotKeys(const HotKeyList&, KeyboardEvent);
    bool __cdecl CheckDesktopHotKeys(KeyboardEvent);
    Region* __cdecl FindRegionAt(const Point&, unsigned long);
    Region* __cdecl First() const;
    Region* __cdecl Last() const;
    Dialog* __cdecl LoadDialog(char const*, bool);
    bool __cdecl SaveDialog(Dialog*);
    void __cdecl Add(Region*, Region*);
    void __cdecl InsertAfter(Region*, Region*);
    void __cdecl InsertBefore(Region*, Region*);
    void __cdecl Free(Region*);
    const Rect __cdecl GetDesktopRect() const;
    const Mouse& __cdecl GetMouse() const;
    Region* __cdecl CreateControl(const ConfigData&, bool);
    void __cdecl SetMouseLock(bool);
    Desktop* __cdecl GetDesktop() const;
    void __cdecl AddDialog(Dialog*);
    void __cdecl LoadToolTips(const PString&);
    void __cdecl SetSelection(bool);
    bool __cdecl IsSelection() const;
    void __cdecl SetAutoSelection(bool);
    bool __cdecl IsAutoSelection() const;
    void __cdecl Select_DirtyAll();
    void __cdecl Select_Unselect();
    void __cdecl Select_Select();
    void __cdecl Select_Reset();
    void __cdecl Select_SetVisible(bool);
    void __cdecl Select_Update();
    void __cdecl Select_Update(Region*);
    void __cdecl Select_UpdateRegions(Region*, const Rect&);
    void __cdecl Select_Del();
    void __cdecl Select_Parent();
    void __cdecl Select_Clone();
    void __cdecl Select_OnDrag(bool);
    void __cdecl Select_Cut();
    void __cdecl Select_Copy();
    void __cdecl Select_Paste();
    void __cdecl Select_SelectAll();
    void __cdecl Select_BringToFront();
    void __cdecl Select_SetAlignment(int, int);
    bool __cdecl Select_IsVisible(Region*);
    void __cdecl Select_OnAutoResize(Region*);

    static bool handlesActive;
    static Rect::Handle hPos;
    static Desktop* desktop;
    static unsigned long timeLDown;
    static unsigned long selectAnimTime;
    static SelectBase* hSelection;
    static Region* editHidden;
    static Point deltaPos;
    static DLList<SelectBase> selectedList;
    static DLList<SelectBase> selectingList;
    static DLList<SelectBase> unselectingList;

    FocusStack focus;              // +008
    Region* keyFocus;              // +0dc
    unsigned char flags;
    PString name;
    FocusStack left;               // +0e8
    FocusStack right;              // +1bc
    HotKeyList keys;               // +290
    CallBackSystem* bindings;
    CallBackSystem* callbackSystem;
    State* previous;
    unsigned long repeatTime;
    Dialog* toolTips;
    bool forceEventContinue;
    SelectionBox* selectionLayer;  // +2b4
    Rect selectionRect;
    DLList<ClipboardItem> clipboard;
    unsigned char selectionFlags;  // +2d4

private:
    void I_BringToFront(Region*);
    void __cdecl I_SelectChildren(Region*);
};

JET_LAYOUT32(sizeof(Mouse) == 0xc);
JET_LAYOUT32(sizeof(FocusStack) == 0xd4);
JET_LAYOUT32(sizeof(CallBackSystem) == 0x28);
JET_LAYOUT32(sizeof(State) == 0x2d8);

} // namespace UI
} // namespace Jet
