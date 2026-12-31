#pragma once

#include "GControl.h"
#include "Tree.h"

#include <jet/FastDynamicArray.h>

namespace Jet::UI {

class Group : public GControl {
public:
    enum Arrange { None, ListVertical, ListHorizontal, Horizontal, Vertical, Tree, Tiled, Tabs };
    enum Selection { NoSelection, Single, Multiple };
    enum Mode { NormalMode, IndexMode, MaskMode, ButtonMode, TabMode };

    struct IChildNode : DLTreeNode {
        JET_HEAP_OBJECT
        explicit IChildNode(GControl* control) : control(control), expanded(false) {}
        GControl* control;
        bool expanded;
        Point offset;
        int depth;
    };

    Group();
    __declspec(dllexport) ~Group() override;

    bool __cdecl DragGotFocus(DNDPack*, bool) override;
    void __cdecl DoDrop(DNDPack*) override;
    bool __cdecl Init() override;
    void __cdecl NewsizeSub(Region*) override;
    void __cdecl NewPos() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    void __cdecl UnlinkControl(Region*) override;
    void __cdecl AddControl(Region*) override;
    void __cdecl PaintChildren(Bitmap&, const Point&, const Rect&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl ClampResize(Rect&, Rect::Handle) override;
    void __cdecl NewDialog() override;
    void __cdecl SetAutoSize() override;
    void __cdecl Dump(Console&) const override;
    int __cdecl GetValueInt() const override;
    const PString __cdecl GetValueString() const override;
    void __cdecl SetValueInt(int) override;
    void __cdecl SetValueString(const PString&) override;

    virtual GControl* __cdecl GetSelected() const;  // slot 95
    virtual void __cdecl SetViewSize(const Size&);
    virtual void __cdecl SetViewPos(const Point&);
    virtual const Size __cdecl GetViewSize() const;
    virtual const Point __cdecl GetViewPos() const;
    virtual const Rect __cdecl GetViewRect() const;
    virtual void __cdecl SelectObject(GControl*, bool);
    virtual void __cdecl U_BoundUpdate(const Size&);
    virtual void __cdecl DeleteAll();
    virtual void __cdecl NewPosSub(Region*);
    virtual void __cdecl FocusObject(GControl*);
    virtual void __cdecl ArrangeAll(Region*);

    int __cdecl GetCount() const;
    void __cdecl SetArrangement(Arrange);
    void __cdecl SetModeFixed(bool);
    void __cdecl SetDoubleClick(bool);
    void __cdecl SetMaxItems(int);
    void __cdecl SetMaxSize(const Size&);
    void __cdecl SetMinSize(const Size&);
    void __cdecl SetAutoSize(bool);
    void __cdecl SetAutoArrange(bool);
    Arrange __cdecl GetArrangement() const;
    bool __cdecl IsVertical() const;
    bool __cdecl IsHorizontal() const;
    bool __cdecl IsAutoSize() const;
    bool __cdecl IsAutoArrange() const;
    bool __cdecl IsDoubleClick() const;
    void __cdecl InvalidateCurrent();
    void __cdecl SetGutterWidth(unsigned);
    void __cdecl SetSpacingWidth(unsigned);
    void __cdecl AddControl(Region*, Region*);
    void __cdecl DeleteItem(const PString&);
    void __cdecl RemoveItem(GControl*);
    void __cdecl DeleteItem(GControl*);
    void __cdecl AddTreeNode(GControl*);
    void __cdecl AddTreeNode(GControl*, GControl*);
    int __cdecl List_ArrangeTreeRecurse(Point&, IChildNode*, int, int, int&, int&);
    void __cdecl List_ArrangeTree(const Rect&);
    void __cdecl List_ArrangeVRecurse(const Rect&, Region*, int&, int&, int&, int&);
    void __cdecl List_ArrangeV(const Rect&);
    void __cdecl List_ArrangeHRecurse(const Rect&, Region*, int&, int&, int&, int&);
    void __cdecl List_ArrangeH(const Rect&);
    void __cdecl List_ArrangeHT(const Rect&);
    void __cdecl List_ArrangeVT(const Rect&);
    void __cdecl List_ArrangeT(const Rect&);
    void __cdecl List_ArrangeNone();
    void __cdecl AddVertical(Region*);
    void __cdecl AddHorizontal(Region*);
    void __cdecl AddItem(GControl*);
    GControl* __cdecl AddItem(const PString&);
    void __cdecl MoveUp(GControl*);
    void __cdecl MoveDown(GControl*);
    void __cdecl MoveTop(GControl*);
    void __cdecl MoveBottom(GControl*);
    void __cdecl Sort(const PString&, const PString&, bool);
    void __cdecl Sort(bool, bool);
    int __cdecl GetSelectedCount() const;
    void __cdecl GetList(FastDynamicArray<Region*>&);
    void __cdecl GetSelectedList(FastDynamicArray<Region*>&);
    void __cdecl ClearSelection();
    void __cdecl AddControlFast(Region*);
    void __cdecl AddItemFast(GControl*);

protected:
    void __cdecl Newsize() override;
    virtual void __cdecl InsertPre(Region*);  // slot 107
    virtual void __cdecl InsertPost(Region*);
    void __cdecl SetSelection(Selection);
    void __cdecl SetMode(Mode);
    bool __cdecl Node_IsNodeOpen(Region*);
    void __cdecl Node_MoveDown(Region*, int);
    unsigned __cdecl GetListPos(GControl*);
    void __cdecl InsertControlAfter(Region*, Region*);
    int __cdecl GetVerticalTiledSize() const;
    int __cdecl GetHorizontalTiledSize() const;
    void __cdecl ArrangeVerticalTiled(const Rect&, Region*);
    void __cdecl ArrangeHorizontalTiled(const Rect&, Region*);
    unsigned __cdecl GetTabsSize() const;
    void __cdecl ArrangeTabs(const Rect&, Region*);
    void __cdecl UpdateCurrent();
    void __cdecl UpdateGroupValue();

    DLTree<IChildNode> nodes;    // +0xd4
    IChildNode* currentNode;     // +0xe0
    IChildNode* cachedNode;      // +0xe4
    GControl* cachedControl;     // +0xe8
    unsigned gutterWidth;        // +0xec
    unsigned spacingWidth;       // +0xf0
    Arrange arrangement;         // +0xf4
    Selection selection;         // +0xf8
    Mode mode;                   // +0xfc
    unsigned groupFlags;         // +0x100
    Size maxSize, minSize;       // +0x104
    int maxItems, itemCount;     // +0x114
    GControl* current;           // +0x11c
    int groupValue;              // +0x120
    CallBack onSelect;            // +0x124
    CallBack onDoubleClick;       // +0x128

private:
    void __cdecl SetSelectObject(bool);
    bool __cdecl IsSelectObject() const;
    static int __cdecl SortItemsAscending(const void*, const void*);
    static int __cdecl SortItemsDecending(const void*, const void*);
    static int __cdecl SortItemsAscending2(const void*, const void*);
    static int __cdecl SortItemsDecending2(const void*, const void*);
    void __cdecl SelectBetween(GControl*, GControl*);
    void __cdecl UnselectAll(GControl*);
    GControl* __cdecl GetIndex(int);
    void __cdecl UpdateCount();
};
JET_LAYOUT32(sizeof(Group::IChildNode) == 0x2c);
JET_LAYOUT32(sizeof(Group) == 0x138);

}  // namespace Jet::UI
