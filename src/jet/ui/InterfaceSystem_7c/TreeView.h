#pragma once

#include "CallBack.h"
#include "Scroller.h"
#include <jet/FastDynamicArray.h>

namespace Jet::UI {

class Cluster;
class Row;
class Static;

class TreeView : public Scroller {
public:
    __declspec(dllexport) explicit TreeView(bool root = true);
    __declspec(dllexport) ~TreeView() override;
    static TreeView* __cdecl CreateNode();

    bool __cdecl LClick(Region**, const Point&) override;
    bool __cdecl DoubleLClick(Region**, const Point&) override;
    bool __cdecl Init() override;
    bool __cdecl InitAll() override;
    void __cdecl InitGraphics() override;
    void __cdecl InitMissingGraphics() override;
    void __cdecl Newsize() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;

    void __cdecl AddChild(TreeView*);
    void __cdecl RemoveChild(TreeView*, bool);
    bool __cdecl IsLastTreeNode();
    void __cdecl SetText(const char*);
    void __cdecl SetIcon(const char*);
    void __cdecl Collapse();
    void __cdecl Expand(bool);
    bool __cdecl IsCollapsed();
    bool __cdecl IsExpanded();
    void __cdecl GetSelectedTreeList(FastDynamicArray<TreeView*>&);
    Cluster* __cdecl GetMainCluster();
    Row* __cdecl GetNodeRow();
    TreeView* __cdecl GetRootNode();

private:
    void __cdecl CreateImpl();
    void __cdecl ReleaseImpl();
    void __cdecl Refresh();
    void __cdecl SetData(const void*, unsigned long, bool);
    void __cdecl GetData(void**, unsigned long*);
    void __cdecl GetDataCopy(void**, unsigned long*);
    Static* __cdecl CreateLine();
    void __cdecl UpdateIcons();
    void __cdecl UpdateDepth();
    void __cdecl UpdateChildren();
    void __cdecl UpdateSliders();
    Point __cdecl GetNodePosition();
    Size __cdecl GetTreeSize();
    Size __cdecl GetTreeRowSize(Row*);
    TreeView* __cdecl FindRootNode(Region*);
    TreeView* __cdecl GetParentN(TreeView*, unsigned long);
    void __cdecl RecursiveArrangeAll(Region*);
    void __cdecl RecursiveRemoveClusterTitle();
    void __cdecl OnButtonPress(Static*);
    Region* __cdecl GetClickedComponent(const Point&);
    void __cdecl AddSelection(TreeView*);
    void __cdecl UnselectAll();

    static const PString NodeIconIcon, NodeIconButton;
    static const PString TreeIconNone, TreeIconLine, TreeIconLineExpand, TreeIconLineLast;
    static const PString TreeIconPlus, TreeIconPlusLast, TreeIconMinus, TreeIconMinusLast;

    bool isRoot_;                         // +0xf8
    bool awaitingDefaults_ = true;
    TreeView* root_ = nullptr;            // +0xfc
    Cluster* cluster_ = nullptr;          // +0x100
    Row* row_ = nullptr;
    Static* button_ = nullptr;
    Static* icon_ = nullptr;
    Static* text_ = nullptr;
    bool hasIcon_ = false, hasText_ = false;
    unsigned long depth_ = 0;             // +0x118
    void* data_ = nullptr;
    unsigned long dataSize_ = 0;
    bool dataCopied_ = false;
    CallBack onCollapse_, onExpand_, onSelect_;
    FastDynamicArray<TreeView*> selection_; // +0x134
};
JET_LAYOUT32(sizeof(TreeView) == 0x144);

}  // namespace Jet::UI
