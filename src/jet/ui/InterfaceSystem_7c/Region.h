#pragma once

#include "CallBack.h"
#include "Handles.h"

#include <jet/Math.h>
#include <jet/Plugin.h>
#include <jet/SmallTypes.h>
#include <typeinfo>

namespace Jet {

class ConfigData;
class Console;
template <class T> class DLTree;

namespace UI {

class Desktop;
class Dialog;
class DNDPack;
class InterfaceSystem;
class Mouse;
struct RegionDisplay;

class Region : public Rect, public DLTreeNode, public PluginInstance {
public:
    struct Relative {
        Relative();
        Relative(const Relative&);
        Relative& operator=(const Relative&);
        bool __cdecl GetProperties(ConfigData&, bool) const;
        bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*);

        Rect offsets;
        unsigned char fixed;
        unsigned active;
    };

    enum Flags : unsigned {
        Dirty = 1u << 0,
        Sticky = 1u << 1,
        RepeatLeft = 1u << 2,
        FastLeft = 1u << 3,
        RepeatRight = 1u << 4,
        FastRight = 1u << 5,
        KeyFocus = 1u << 6,
        Focus = 1u << 7,
        MoveEvents = 1u << 8,
        DeltaEvents = 1u << 9,
        Visible = 1u << 10,
        LeftClick = 1u << 11,
        RightClick = 1u << 12,
        TabStop = 1u << 13,
        Events = 1u << 14,
        Selected = 1u << 15,
        Deleted = 1u << 16,
        Masked = 1u << 17,
        Disabled = 1u << 18,
        SubControl = 1u << 19,
        Draggable = 1u << 20,
        Droppable = 1u << 21,
        Dragging = 1u << 22,
        Editable = 1u << 23,
        Hilited = 1u << 24,
        ListNode = 1u << 25,
        ListNodeOpen = 1u << 26,
        ListSelected = 1u << 27,
        Transparent = 1u << 28,
        SubMovable = 1u << 29,
        SubRemovable = 1u << 30,
        Stippled = 1u << 31,
    };
    enum Flags2 : unsigned {
        Drawn = 1u << 0,
        Busy = 1u << 1,
        EditHidden = 1u << 2,
        NewsizeLock = 1u << 3,
        Shadow = 1u << 4,
        RejectKeyFocus = 1u << 5,
    };

    Region();
    ~Region() override;

    virtual bool __cdecl LClick(Region**, const Point&);  // slot 0
    virtual bool __cdecl RClick(Region**, const Point&);
    virtual bool __cdecl DoubleLClick(Region**, const Point&);
    virtual bool __cdecl DoubleRClick(Region**, const Point&);
    virtual bool __cdecl LDown(Region**, const Point&);
    virtual bool __cdecl LUp(Region**, const Point&, bool);
    virtual bool __cdecl RDown(Region**, const Point&);
    virtual bool __cdecl RUp(Region**, const Point&);
    virtual bool __cdecl Move(Region**, const Point&);
    virtual bool __cdecl Delta(Region**, const Point&);
    virtual bool __cdecl GotFocus(Region**);
    virtual bool __cdecl LostFocus(Region**);
    virtual bool __cdecl GotKeyFocus();
    virtual bool __cdecl LostKeyFocus();
    virtual bool __cdecl KeyPress(KeyboardEvent);
    virtual bool __cdecl CharInput(CharEvent);

    virtual DNDPack* __cdecl Drag(const Mouse&);  // slot 16
    virtual bool __cdecl DragGotFocus(DNDPack*, bool);
    virtual void __cdecl DragMoved(DNDPack*, const Point&);
    virtual void __cdecl DragLostFocus(DNDPack*);
    virtual void __cdecl DoDrop(DNDPack*);
    virtual void __cdecl GotEditFocus(const Point&);
    virtual void __cdecl LostEditFocus();

    virtual void __cdecl SetViewPortSize(const Rect&);  // slot 23
    virtual bool __cdecl Init();
    virtual bool __cdecl InitAll();
    virtual void __cdecl InitGraphics();
    virtual void __cdecl InitMissingGraphics();
    virtual void __cdecl InitDisplay();
    virtual void __cdecl DoneDisplay();
    virtual void __cdecl Shutdown();
    virtual bool __cdecl Timer();
    virtual void __cdecl Newsize();
    virtual void __cdecl NewsizeSub(Region*);
    virtual void __cdecl NewPos();

    // MSVC emits overloaded virtuals in reverse declaration order.
    virtual void __cdecl SetPos(const Point&);  // slot 36
    virtual void __cdecl SetPos(int, int);  // slot 35
    virtual void __cdecl SetSize(const Size&);  // slot 38
    virtual void __cdecl SetSize(int, int);  // slot 37
    virtual void __cdecl ResizeTo(const Size&);
    virtual void __cdecl MoveTo(const Point&);
    virtual void __cdecl MoveDelta(const Point&);

    virtual void __cdecl SetDefaults();  // slot 42
    virtual void __cdecl SetNewDefaults();
    virtual void __cdecl SetEditHidden(bool);
    virtual void __cdecl SetCallback(const PString&, const CallBack&);
    virtual CallBack __cdecl GetCallback(const PString&);
    virtual Point __cdecl GetPosOffs() const;
    virtual bool __cdecl IsOpaque() const;
    virtual void __cdecl UnlinkControl(Region*);
    virtual void __cdecl AddControl(Region*);

    virtual void __cdecl PaintBackground(Bitmap&, const Rect&, const Rect&);  // slot 51
    virtual void __cdecl PaintThis(Bitmap&, const Rect&, const Rect&);
    virtual void __cdecl PaintFinal(Bitmap&, const Rect&, const Rect&);
    virtual void __cdecl Paint(Bitmap&, const Point&, const Rect&);
    virtual void __cdecl PaintChildren(Bitmap&, const Point&, const Rect&);
    virtual void __cdecl PaintDirtyChildren(Bitmap&, const Point&, const Rect&);

    virtual bool __cdecl GetProperties(ConfigData&, bool) const;  // slot 57
    virtual bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*);
    virtual void __cdecl RefreshConfig();
    virtual void __cdecl Terminate();
    virtual void __cdecl ClampResize(Rect&, Rect::Handle);
    virtual void __cdecl ClampPos(Rect&);
    virtual void __cdecl Unlink();
    virtual PString __cdecl GetTypeName() const;

    virtual void __cdecl NewDialog();  // slot 65
    virtual void __cdecl SetAutoSize();
    virtual void __cdecl Dump(Console&) const;
    virtual void __cdecl SetVisible(bool);
    virtual void __cdecl SetDisabled(bool);
    virtual void __cdecl BringToFront();
    virtual void __cdecl BringCanvasToFront();
    virtual void __cdecl OnPosChanged();
    virtual void __cdecl SetCanvasVisible(bool);  // slot 73

    bool __cdecl IsCanvas() const;
    void __cdecl ClearRelative();
    void __cdecl ClearRelativeX();
    void __cdecl ClearRelativeY();
    void __cdecl ClearRelativeW();
    void __cdecl ClearRelativeH();
    void __cdecl SetRelativeX(bool, int);
    void __cdecl SetRelativeY(bool, int);
    void __cdecl SetRelativeW(bool, int);
    void __cdecl SetRelativeH(bool, int);
    Rect& __cdecl GetOffsRect();
    bool __cdecl IsFixedX() const;
    bool __cdecl IsFixedY() const;
    bool __cdecl IsFixedW() const;
    bool __cdecl IsFixedH() const;
    void __cdecl SetFixed();
    void __cdecl SetFixedX();
    void __cdecl SetFixedY();
    void __cdecl SetFixedW();
    void __cdecl SetFixedH();
    bool __cdecl IsRelative() const;
    bool __cdecl IsRelativeX() const;
    bool __cdecl IsRelativeY() const;
    bool __cdecl IsRelativeW() const;
    bool __cdecl IsRelativeH() const;
    void __cdecl SetRelative();
    void __cdecl SetRelativeX();
    void __cdecl SetRelativeY();
    void __cdecl SetRelativeW();
    void __cdecl SetRelativeH();
    void __cdecl ResetAnchor();

    void __cdecl SetName(const PString&);
    void __cdecl SetMask(Image&);
    void __cdecl SetRedraw(bool);
    void __cdecl SetSelected(bool);
    void __cdecl SetSticky(bool);
    void __cdecl SetRepeatLeft(bool);
    void __cdecl SetFastLeft(bool);
    void __cdecl SetRepeatRight(bool);
    void __cdecl SetFastRight(bool);
    void __cdecl SetKeyFocus(bool);
    void __cdecl SetFocus(bool);
    void __cdecl SetMoveEvents(bool);
    void __cdecl SetDeltaEvents(bool);
    void __cdecl SetLeftClick(bool);
    void __cdecl SetRightClick(bool);
    void __cdecl SetTabStop(bool);
    void __cdecl SetEvents(bool);
    void __cdecl SetDeleted(bool);
    void __cdecl SetMasked(bool);
    static void __cdecl SetDesktop(Desktop*);
    void __cdecl SetSubControl(bool);
    void __cdecl SetDraggable(bool);
    void __cdecl SetDroppable(bool);
    void __cdecl SetDragging(bool);
    void __cdecl SetEditable(bool);
    void __cdecl SetHilited(bool);
    void __cdecl SetListNode(bool);
    void __cdecl SetListNodeOpen(bool);
    void __cdecl SetListSelected(bool);
    void __cdecl SetTransparent(bool);
    bool __cdecl IsShadow() const;
    const Rect __cdecl GetAbsRect() const;
    void __cdecl SetBusy(bool);
    void __cdecl SetDrawn(bool);
    void __cdecl SetSubMovable(bool);
    void __cdecl SetSubRemovable(bool);
    void __cdecl SetNewsizeLock(bool);
    void __cdecl SetToolTip(const PString&);

    const PString& __cdecl GetName() const;
    const HotKeyList& __cdecl GetHotKeys() const;
    bool __cdecl IsSticky() const;
    bool __cdecl IsRepeatLeft() const;
    bool __cdecl IsFastLeft() const;
    bool __cdecl IsRepeatRight() const;
    bool __cdecl IsFastRight() const;
    bool __cdecl IsKeyFocus() const;
    bool __cdecl IsFocus() const;
    bool __cdecl IsMoveEvents() const;
    bool __cdecl IsDeltaEvents() const;
    bool __cdecl IsVisible() const;
    bool __cdecl IsLeftClick() const;
    bool __cdecl IsRightClick() const;
    bool __cdecl IsTabStop() const;
    bool __cdecl IsEvents() const;
    bool __cdecl IsSelected() const;
    bool __cdecl IsMasked() const;
    bool __cdecl IsDisabled() const;
    bool __cdecl IsStippled() const;
    bool __cdecl IsSubControl() const;
    bool __cdecl IsDraggable() const;
    bool __cdecl IsDroppable() const;
    bool __cdecl IsDragging() const;
    bool __cdecl IsEditable() const;
    bool __cdecl IsHilited() const;
    bool __cdecl IsListNode() const;
    bool __cdecl IsListNodeOpen() const;
    bool __cdecl IsListSelected() const;
    bool __cdecl IsDrawn() const;
    bool __cdecl IsBusy() const;
    bool __cdecl IsSubMovable() const;
    bool __cdecl IsSubRemovable() const;
    bool __cdecl IsEditHidden() const;
    bool __cdecl IsNewsizeLock() const;

    Region* __cdecl Next() const;
    Region* __cdecl Prev() const;
    Region* __cdecl Child() const;
    Region* __cdecl FirstChild() const;
    Region* __cdecl LastChild() const;
    Region* __cdecl FirstNonDeletedChild() const;
    Region* __cdecl NextNonDeleted() const;
    Region* __cdecl Walk() const;
    Region* __cdecl GetParent() const;
    Region* __cdecl Parent() const;
    bool __cdecl IsClassType(const type_info&) const;
    unsigned long __cdecl GetId() const;
    void __cdecl SetId(unsigned long) const;

    void __cdecl ForceDirty();
    void __cdecl SetDirty();
    void __cdecl SetDirty(bool);
    void __cdecl SetVisibleFlag(bool);
    bool __cdecl IsDeleted() const;
    bool __cdecl IsDirty() const;
    void __cdecl SetShadow(bool);
    static Desktop* __cdecl GetDesktop();
    bool __cdecl IsAcceptKeyFocus() const;
    void __cdecl Printf(const char*, ...);
    void __cdecl ValidateChildId(Region*);
    const PString& __cdecl GetToolTip();

    const Point __cdecl GetAbsPos() const;
    void __cdecl Add(Region*, DLTree<Region>*);
    void __cdecl Add(Region*);
    void __cdecl InsertAfter(Region*, Region*);
    void __cdecl InsertBefore(Region*, Region*);
    void __cdecl AddExisting(Region*, DLTree<Region>*);
    void __cdecl Del(Region*, DLTree<Region>*);
    void __cdecl Del(Region*);
    void __cdecl Push(Region*, DLTree<Region>*);
    void __cdecl Push(Region*);
    void __cdecl AddRoot();
    void __cdecl SetDirty(const Rect&);
    Region* __cdecl FindChild(const PString&, bool);
    Region* __cdecl FindChild(unsigned long);
    const Rect GetAbsParentRect() const;
    bool __cdecl IsChildOf(Region*) const;
    void __cdecl SetChildrenDirty();
    void __cdecl InitCallback(CallBack&);
    Region* __cdecl FindRegionAt(const Point&, const Rect&, const Rect&, unsigned long);
    Region* __cdecl WalkNext() const;
    Region* __cdecl WalkPrev() const;
    Region* __cdecl GetMainControl();
    Region* __cdecl GetDraggable();

    void __cdecl Resize(const Point&, Rect::Handle);
    void __cdecl Move(const Point&);
    void __cdecl Resize(const Size&);
    void __cdecl MoveToAbs(const Point&);
    void __cdecl SetStippled(bool);
    Rect::Handle __cdecl LookupResizeHandle(const Point&);
    void __cdecl ToggleRelativeFlag(Rect::Handle);
    Region* __cdecl GetControl(const PString&) const;
    void __cdecl GetPos(int&, int&) const;
    void __cdecl GetSize(int&, int&) const;
    void __cdecl ResizeTo(int, int);

    Region* __cdecl Clone() const;
    unsigned long __cdecl GetUniqueId();
    void __cdecl DumpCallback(Console&, const PString&, const CallBack&) const;
    Dialog* __cdecl GetDialog() const;
    void __cdecl ReassignChildIds() const;
    bool __cdecl IsEditMode();
    void __cdecl NewDialogAll();
    void __cdecl UpdateRelativeFlags();
    const ResourceDatabase* __cdecl GetResourceDatabase() const;
    void __cdecl BindKey(KeyboardEvent, const CallBack&);
    void __cdecl UnbindKey(KeyboardEvent);
    void __cdecl SetCanvasOpacity(float);
    float __cdecl GetCanvasOpacity() const;
    void __cdecl SetClipping(const Rect&);
    Rect __cdecl GetClipping();
    void __cdecl SetCanvasOffset(int, int);
    void __cdecl SetAcceptKeyFocus(bool);

    static Region* __cdecl CreateInstance(const PString&);
    static Region* __cdecl CreateInstance(const ConfigData&, bool);
    static Region* __cdecl CreateInstance(const PString&, bool);

protected:
    void __cdecl SetDefaultGraphics(const PString&);
    const PString& __cdecl GetDefaultGraphics() const;
    static InterfaceSystem* __cdecl GetInterfaceSystem();

    mutable unsigned long id;  // +0x34
    PString name;
    PString toolTip;
    HotKeyList hotKeys;        // +0x40
    RegionDisplay* canvas;     // +0x4c
    Image mask;                // +0x50
    Rect anchor;               // +0x60
    PString defaultGraphics;
    unsigned flags;            // +0x74
    unsigned flags2;
    Relative relative;         // +0x7c
    CallBack gotFocus;         // +0x94
    CallBack lostFocus;

private:
    friend class Desktop;
    friend class Dialog;
    friend class InterfaceSystem;
    friend class RegionSelect;
    friend class State;

    void __cdecl SetRegionClean();
    void __cdecl SetRegionDirty();
    static Desktop* desktop;
};
JET_LAYOUT32(sizeof(Region::Relative) == 0x18);
JET_LAYOUT32(sizeof(Region) == 0xa8);

}  // namespace UI
}  // namespace Jet
