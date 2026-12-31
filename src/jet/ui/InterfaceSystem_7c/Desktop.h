#pragma once

#include "Cursor.h"
#include "State.h"
#include "Tree.h"

#include <jet/Plugin.h>
#include <jet/Task.h>

namespace Jet {
class OSDConsole;
class RenderKernel;

namespace UI {
class DialogMessage;
class DialogPopup;
class InterfaceTask;
struct RegionDisplayManager;

struct DesktopContext {
    JET_HEAP_OBJECT
    LayerGroup* group;
    int width, height;
    OSDConsole* console;
    State* state;
    DialogPopup* root;
    RegionDisplayManager* manager;
    Cursor* cursor;
    bool cursorVisible;
    AutoReference<InputUIExtension> input;
    DLTree<Region> regions;
};
JET_LAYOUT32(sizeof(DesktopContext) == 0x34);

class Timer {
public:
    class Event : public DLListNode {
    public:
        JET_HEAP_OBJECT
        virtual bool Fire() = 0;
        virtual Region* GetRegion() = 0;
        virtual void Dump(Console&) = 0;
        unsigned long period, deadline;
    };
    class RegionEvent : public Event {
    public:
        bool Fire() override;
        Region* GetRegion() override;
        void Dump(Console&) override;
        Region* region;
    };

    ~Timer();
    void Add(Region*, unsigned long period, unsigned long deadline);
    void Remove(Region*);
    void Update();
    RegionEvent* Find(Region*) const;
    DLList<RegionEvent> events;

private:
    void Insert(RegionEvent*);
};
JET_LAYOUT32(sizeof(Timer) == 0xc && sizeof(Timer::RegionEvent) == 0x18);

class CursorStack {
public:
    using Value = ResourceReference<const CursorResource>;
    ~CursorStack();
    void Push(const Value&);
    Value Pop();

private:
    struct Chunk {
        JET_HEAP_OBJECT
        Chunk* next;
        Chunk* prev;
        unsigned count = 0;
        Value data[9];
    };
    Chunk* head = nullptr;
};

class InterfaceSystem : public PluginInstance, public InputUIExtensionObserver {
public:
    static const UId& uid;
    enum LoadOptions { LoadNormal = 0, LoadForEdit = 1 };

    // InputUIExtensionObserver occupies slots 0-4. MSVC reverses the three Init overloads.
    virtual bool __cdecl Init(OS*, RenderKernel*, Input&) = 0;                       // 7
    virtual bool __cdecl Init(OS*, RenderKernel*, InputUIExtension*) = 0;           // 6
    virtual bool __cdecl Init(OS*, RenderKernel*, AutoReference<InputUIExtension>) = 0;  // 5
    virtual DesktopContext* __cdecl CreateContext(OS*, AutoReference<InputUIExtension>, LayerGroup*) = 0;
    virtual void __cdecl DestroyContext(DesktopContext*) = 0;
    virtual void __cdecl SetContext(DesktopContext*) = 0;
    virtual DesktopContext* __cdecl GetContext() const = 0;
    virtual void __cdecl Done() = 0;                                                // 12
    virtual const AutoReference<InputUIExtension>& __cdecl GetInput() const = 0;
    virtual void __cdecl SetStringTable(void*) = 0;
    virtual void* __cdecl GetStringTable() const = 0;
    virtual void __cdecl SetEditMode(bool) = 0;
    virtual bool __cdecl IsEditMode() const = 0;
    virtual void __cdecl Resize() = 0;                                              // 18
    virtual Dialog* __cdecl LoadDialogResource(const PString&, const ResourceDatabase*, LoadOptions) = 0;
    virtual Region* __cdecl CreateRegion(const PString&) = 0;
    virtual void __cdecl SetKeyFocus(Region*) = 0;
    virtual Region* __cdecl GetKeyFocus() const = 0;
    virtual const Mouse& __cdecl GetMouse() const = 0;
    virtual void __cdecl SetCursorVisible(bool) = 0;                                // 24
    virtual bool __cdecl IsCursorVisible() const = 0;
    virtual void __cdecl SetCursorResource(const CursorStack::Value&) = 0;
    virtual void __cdecl PushCursor() = 0;
    virtual void __cdecl PopCursor() = 0;
    virtual void __cdecl AddDialog(Dialog*) = 0;
    virtual void __cdecl ClosePopups() = 0;
    virtual bool __cdecl HasPopups() const = 0;                                     // 31
};
JET_LAYOUT32(sizeof(InterfaceSystem) == 0x18);

class Desktop : public InterfaceSystem {
public:
    Desktop();
    ~Desktop() override;
    InputEvent::Propagation __cdecl OnKeyboardEvent(const KeyboardEvent&) override;
    InputEvent::Propagation __cdecl OnCharEvent(const CharEvent&) override;
    InputEvent::Propagation __cdecl OnMouseEvent(const MouseEvent&) override;
    bool __cdecl Init(OS*, RenderKernel*, Input&) override;
    bool __cdecl Init(OS*, RenderKernel*, InputUIExtension*) override;
    bool __cdecl Init(OS*, RenderKernel*, AutoReference<InputUIExtension>) override;
    DesktopContext* __cdecl CreateContext(OS*, AutoReference<InputUIExtension>, LayerGroup*) override;
    void __cdecl DestroyContext(DesktopContext*) override;
    void __cdecl SetContext(DesktopContext*) override;
    DesktopContext* __cdecl GetContext() const override;
    void __cdecl Done() override;
    const AutoReference<InputUIExtension>& __cdecl GetInput() const override;
    void __cdecl SetStringTable(void*) override;
    void* __cdecl GetStringTable() const override;
    void __cdecl SetEditMode(bool) override;
    bool __cdecl IsEditMode() const override;
    void __cdecl Resize() override;
    Dialog* __cdecl LoadDialogResource(const PString&, const ResourceDatabase*, LoadOptions) override;
    Region* __cdecl CreateRegion(const PString&) override;
    void __cdecl SetKeyFocus(Region*) override;
    Region* __cdecl GetKeyFocus() const override;
    const Mouse& __cdecl GetMouse() const override;
    void __cdecl SetCursorVisible(bool) override;
    bool __cdecl IsCursorVisible() const override;
    void __cdecl SetCursorResource(const CursorStack::Value&) override;
    void __cdecl PushCursor() override;
    void __cdecl PopCursor() override;
    void __cdecl AddDialog(Dialog*) override;
    void __cdecl ClosePopups() override;
    bool __cdecl HasPopups() const override;

    State* __cdecl GetState() const;
    Region* __cdecl AllocRegionType(const PString&, bool);
    void __cdecl RegisterState(State*);
    void __cdecl SetState(State*);
    void __cdecl SetMousePos(int, int);
    State* __cdecl FindState(const PString&);
    void __cdecl SetState(const PString&);
    GControl* __cdecl GetFileType(const char*, const char*, int);
    GControl* __cdecl GetMenuFunction(const char*);
    CallBack __cdecl GetCallback(const PString&);
    Region* __cdecl CreateControl(const PString&);
    Region* __cdecl CreateSubControl(const PString&);
    void __cdecl DoCreateControl(const PString&);
    Dialog* __cdecl LoadDialog(const char*, bool, bool);
    bool __cdecl SaveDialog(Dialog*);
    DialogMessage* __cdecl DisplayMessage(const PString&);
    void __cdecl LoadDialogJob(const PString&, const CallBack&, bool, bool);
    void __cdecl GetCursorPosition(int&, int&);
    void __cdecl GetCursorPosition(float&, float&);
    Dialog* __cdecl LoadDialog(const PString&, const ResourceDatabase*, LoadOptions);
    void __cdecl LoadDialog(const PString&, const ResourceDatabase*, const CallBack&, LoadOptions);
    void __cdecl ResetEvent(Region*, unsigned);

    void SetMouseLock(bool);
    void RefreshMouse();
    void HideDialog(Dialog*);
    Region* FindRegionAt(const Point&, unsigned long);
    static Region* CreateControl(const ConfigData&, bool);
    void UnlinkRegion(Region*);
    static void ReleaseTree(Region*);
    void Free(Region*);
    void RemoveDeleted(Region*);
    bool Update(float);
    void Paint(float);

    struct CallbackEntry {
        const char* name;
        const char* description;
        void (__cdecl Desktop::*method)();
    };
    static const CallbackEntry callbacks[34];
    void __cdecl CallbackExit();
    void __cdecl CallbackCreateAny();
    void __cdecl CallbackCreateAccept();
    void __cdecl CallbackCreateCancel();
    void __cdecl CallbackNull();
    template<unsigned I> void __cdecl CallbackCreate();

    static DesktopContext defaultContext;
    unsigned reserved0c;
    DesktopContext* context;           // +10
    State* dragState = nullptr;
    State* normalState = nullptr;
    Point delta;
    Mouse mouse;                       // +24
    Mouse previousMouse;
    unsigned reserved3c;
    FastDynamicArray<State*> states;   // +40
    Dialog* dialog = nullptr;
    Dialog* createDialog = nullptr;
    HotKeyList hotKeys;
    Timer timer;                       // +58
    RenderKernel* kernel = nullptr;
    CursorStack cursorStack;
    DLTree<Region> regions;            // +6c
    CallBack callback;
    Jobs* jobs = nullptr;
    ResourceDatabase* database = nullptr;
    InterfaceTask* task = nullptr;
    bool editMode = false;
    void* stringTable = nullptr;
    unsigned char flags;               // +90
};
JET_LAYOUT32(sizeof(Desktop) == 0xa0 && offsetof(Desktop, context) == 0x10 && offsetof(Desktop, flags) == 0x90);

class InterfaceTask : public Task {
public:
    explicit InterfaceTask(Desktop*);
    Desktop* GetDesktop();
    UpdateCode __cdecl Update(float) override;
    virtual unsigned __cdecl GetInterval() const;

    unsigned reserved28;
    Desktop* desktop;
};
JET_LAYOUT32(sizeof(InterfaceTask) == 0x30 && offsetof(InterfaceTask, desktop) == 0x2c);

}  // namespace UI
}  // namespace Jet
