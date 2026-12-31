#include "TreeView.h"

#include "Button.h"
#include "Desktop.h"
#include "ListView.h"
#include "RegionSelect.h"
#include "Row.h"
#include "State.h"

#include <jet/Config.h>
#include <jet/DynamicArray.h>
#include <cstring>

namespace Jet::UI {

const PString TreeView::NodeIconIcon("FolderIcon");
const PString TreeView::NodeIconButton("DefaultTreePlus");
const PString TreeView::TreeIconNone("DefaultTreeNone");
const PString TreeView::TreeIconLine("DefaultTreeLine");
const PString TreeView::TreeIconLineExpand("DefaultTreeLineExpand");
const PString TreeView::TreeIconLineLast("DefaultTreeLineLast");
const PString TreeView::TreeIconPlus("DefaultTreePlus");
const PString TreeView::TreeIconPlusLast("DefaultTreePlusLast");
const PString TreeView::TreeIconMinus("DefaultTreeMinus");
const PString TreeView::TreeIconMinusLast("DefaultTreeMinusLast");

namespace {

const PString kRoot("IsRootNode"), kDepth("NodeDepth");
const PString kCollapse("OnCollapse"), kExpand("OnExpand"), kSelect("OnSelect");
const PString kCluster("MainCluster"), kRow("NodeRow"), kButton("NodeButton"), kIcon("NodeIcon"), kText("NodeText");
const PString kDefaultIcon("DefaultTreeIcon");

void DetachAndTerminate(Region* region)
{
    if (Region* owner = region->Parent()) owner->UnlinkControl(region);
    region->Terminate();
}

template <class T>
T* CreatePart(const char* type)
{
    Region* part = Region::CreateInstance(PString(type));
    if (!part) return nullptr;
    // Tree parts use the opposite defaults order from Desktop::CreateControl.
    part->SetNewDefaults();
    part->SetDefaults();
    part->Newsize();
    part->SetAutoSize();
    T* result = dynamic_cast<T*>(part);
    if (!result) DetachAndTerminate(part);
    return result;
}

void RemoveTitle(Cluster* cluster)
{
    if (Region* title = cluster->FindChild(PString("Title"), false)) {
        cluster->UnlinkControl(title);
        title->Terminate();
    }
}

void ConfigureGroup(Group* group, Group::Arrange arrangement)
{
    group->SetAutoArrange(true);
    group->SetAutoSize();
    group->SetSpacingWidth(4);
    group->SetGutterWidth(4);
    group->SetArrangement(arrangement);
    group->SetModeFixed(true);
}

void SizePart(Static* part)
{
    part->SetAutoSize();
    part->Newsize();
}

bool Contains(const Rect& rect, const Point& point)
{
    return point.x >= rect.x && point.x <= rect.x + rect.w - 1 &&
           point.y >= rect.y && point.y <= rect.y + rect.h - 1;
}

void ClearNodeSelection(Static* text, Row* row)
{
    RegionSelect selected(text);
    selected.Unhilite();
    selected.Unselect();
    row->Unselect();
    row->ClearSelection();
}

}  // namespace

TreeView::TreeView(bool root) : isRoot_(root)
{
    SetListNode(true);
}

TreeView::~TreeView()
{
    ReleaseImpl();
}

TreeView* __cdecl TreeView::CreateNode()
{
    auto* node = new TreeView(false);
    node->CreateImpl();
    return node;
}

void __cdecl TreeView::SetDefaults()
{
    awaitingDefaults_ = false;
    CreateImpl();
    Scroller::SetDefaults();
    listView_->SetArrangement(Group::ListVertical);
    if (isRoot_) listView_->Add(cluster_);
}

void __cdecl TreeView::SetNewDefaults()
{
    awaitingDefaults_ = false;
    Scroller::SetDefaultGraphics(PString("Scroller"));
    Base::InitGraphics();
    Base::InitMissingGraphics();
}

bool __cdecl TreeView::Init()
{
    cluster_ = dynamic_cast<Cluster*>(FindChild(kCluster, true));
    row_ = dynamic_cast<Row*>(FindChild(kRow, true));
    button_ = dynamic_cast<Static*>(FindChild(kButton, true));
    icon_ = dynamic_cast<Static*>(FindChild(kIcon, true));
    text_ = dynamic_cast<Static*>(FindChild(kText, true));
    SetVerSliderMode(SliderAuto);
    SetHozSliderMode(SliderAuto);
    Scroller::Init();
    Refresh();
    return true;
}

bool __cdecl TreeView::InitAll()
{
    RecursiveRemoveClusterTitle();
    return Region::InitAll();
}

void __cdecl TreeView::InitGraphics()
{
    Base::InitGraphics();
    if (cluster_) {
        cluster_->InitGraphics();
        cluster_->Region::InitGraphics();
    }
}

void __cdecl TreeView::InitMissingGraphics()
{
    Base::InitMissingGraphics();
    if (cluster_) {
        cluster_->InitMissingGraphics();
        cluster_->Region::InitMissingGraphics();
    }
}

void __cdecl TreeView::Newsize()
{
    if (isRoot_) {
        UpdateChildren();
        if (listView_) {
            listView_->Newsize();
            Scroller::Newsize();
        }
    } else {
        cluster_->SetSize(0, 0);
    }
}

void __cdecl TreeView::CreateImpl()
{
    ReleaseImpl();
    cluster_ = CreatePart<Cluster>("Cluster");
    row_ = CreatePart<Row>("Row");
    button_ = CreatePart<Static>("Static");
    icon_ = CreatePart<Static>("Static");
    text_ = CreatePart<Static>("Static");
    row_->AddItemFast(button_);
    row_->AddItemFast(icon_);
    row_->AddItemFast(text_);
    cluster_->Add(row_);
    Refresh();
}

void __cdecl TreeView::ReleaseImpl()
{
    // The Region tree owns the controls; these are only cached links.
    cluster_ = nullptr;
    row_ = nullptr;
    button_ = icon_ = text_ = nullptr;
}

void __cdecl TreeView::Refresh()
{
    InitGraphics();
    InitMissingGraphics();
    if (!cluster_ || !row_ || !button_ || !icon_ || !text_) return;

    cluster_->SetName(kCluster);
    row_->SetName(kRow);
    button_->SetName(kButton);
    icon_->SetName(kIcon);
    text_->SetName(kText);
    SetListNode(!isRoot_);
    cluster_->SetListNode(isRoot_);
    row_->SetListNode(true);
    button_->SetListNode(true);
    icon_->SetListNode(true);
    text_->SetListNode(true);

    cluster_->SetDefaultGraphics(PString(""));
    row_->SetDefaultGraphics(PString("Row"));
    button_->SetDefaultGraphics(PString(""));
    icon_->SetDefaultGraphics(PString(""));
    text_->SetDefaultGraphics(PString("Static"));
    Region* parts[] = {cluster_, row_, button_, icon_, text_};
    for (Region* part : parts) part->InitGraphics();
    for (Region* part : parts) part->InitMissingGraphics();
    button_->SetValue("");
    icon_->SetValue("");
    if (!hasIcon_) icon_->SetIcon(kDefaultIcon);
    if (!hasText_) text_->SetValue("Default node text.");

    row_->SetAutoSize();
    button_->SetAutoSize();
    icon_->SetAutoSize();
    text_->SetAutoSize();
    button_->Newsize();
    icon_->Newsize();
    text_->Newsize();
    row_->SetSize(0, 0);
    cluster_->SetSize(0, 0);
    cluster_->SetPos(0, 0);
    if (!isRoot_) SetSubControl(true);
    for (Region* part : parts) part->SetSubControl(true);
    RemoveTitle(cluster_);

    ConfigureGroup(row_, Group::ListHorizontal);
    row_->ArrangeAll(nullptr);
    row_->NewsizeSub(button_);
    row_->NewsizeSub(icon_);
    row_->NewsizeSub(text_);
    ConfigureGroup(cluster_, Group::ListVertical);
    if (isRoot_) UpdateChildren();
}

void __cdecl TreeView::AddChild(TreeView* child)
{
    if (Region* owner = child->Parent()) owner->UnlinkControl(child);
    Cluster* cluster = child->cluster_;
    if (!cluster) return;
    // Only the root keeps a ListView. Nested nodes hold their cluster directly.
    if (child->listView_) {
        child->listView_->UnlinkControl(cluster);
        child->listView_->Terminate();
        child->listView_ = nullptr;
    }
    child->SetSize(0, 0);
    child->SetListNode(true);
    child->depth_ = depth_ + 1;
    child->Add(cluster);
    cluster_->Add(child);
    cluster_->NewsizeSub(child);
    RemoveTitle(cluster_);
    child->root_ = FindRootNode(this);
    Newsize();
}

void __cdecl TreeView::RemoveChild(TreeView* child, bool recursive)
{
    if (!child) return;
    if (TreeView* root = GetRootNode()) {
        auto it = root->selection_.Find(child);
        if (it != root->selection_.End()) root->selection_.Remove(it);
    }
    for (Region* part = cluster_->FirstChild(); part; part = part->Next()) {
        if (part == child) DetachAndTerminate(child);
        // 0x4cff4 passes the target as both this and the child, not the current sibling.
        else if (recursive) child->RemoveChild(child, false);
    }
    GetDesktop()->RemoveDeleted(nullptr);
    if (TreeView* root = GetRootNode()) root->UpdateChildren();
}

bool __cdecl TreeView::IsLastTreeNode()
{
    Region* owner = Parent();
    if (!owner) return true;
    for (Region* r = owner->FindChild(GetId())->Next(); r; r = r->Next())
        if (r->IsVisible() && dynamic_cast<TreeView*>(r)) return false;
    return true;
}

void __cdecl TreeView::SetText(const char* text)
{
    if (!text_) return;
    text_->SetValue(text);
    SizePart(text_);
    hasText_ = true;
}

void __cdecl TreeView::SetIcon(const char* icon)
{
    if (!icon_) return;
    icon_->SetIcon(PString(icon));
    SizePart(icon_);
    hasIcon_ = true;
}

void __cdecl TreeView::Collapse()
{
    for (Region* r = cluster_->FirstChild(); r; r = r->Next())
        if (auto* child = dynamic_cast<TreeView*>(r)) child->SetVisible(false);
    if (TreeView* root = GetRootNode()) root->onCollapse_();
}

void __cdecl TreeView::Expand(bool ancestors)
{
    for (Region* r = cluster_->FirstChild(); r; r = r->Next())
        if (auto* child = dynamic_cast<TreeView*>(r)) child->SetVisible(true);
    if (ancestors) {
        for (TreeView* node = GetParentN(this, 1); node; node = GetParentN(node, 1))
            node->Expand(false);
    }
    // The original gates both notifications on OnCollapse (0x4d39d).
    if (TreeView* root = GetRootNode(); root && root->onCollapse_) root->onExpand_();
}

bool __cdecl TreeView::IsCollapsed()
{
    for (Region* r = cluster_->FirstChild(); r; r = r->Next())
        if (dynamic_cast<TreeView*>(r) && r->IsVisible()) return false;
    return true;
}

bool __cdecl TreeView::IsExpanded()
{
    for (Region* r = cluster_->FirstChild(); r; r = r->Next())
        if (dynamic_cast<TreeView*>(r) && !r->IsVisible()) return false;
    return true;
}

void __cdecl TreeView::SetCallback(const PString& event, const CallBack& callback)
{
    TreeView* root = GetRootNode();
    if (root && event == kCollapse) root->onCollapse_ = callback;
    else if (root && event == kExpand) root->onExpand_ = callback;
    else if (root && event == kSelect) root->onSelect_ = callback;
    else listView_->SetCallback(event, callback);
}

void __cdecl TreeView::GetSelectedTreeList(FastDynamicArray<TreeView*>& nodes)
{
    if (TreeView* root = GetRootNode()) {
        nodes.RemoveAll();
        nodes.AppendChunks(root->selection_);
    }
}

bool __cdecl TreeView::LClick(Region**, const Point& point)
{
    if (isRoot_ && GetClickedComponent(point)) Newsize();
    return true;
}

bool __cdecl TreeView::DoubleLClick(Region**, const Point&) { return true; }

void __cdecl TreeView::SetData(const void* data, unsigned long size, bool copy)
{
    if (data_ && dataCopied_) Alloc::Delete(data_);
    dataCopied_ = copy;
    dataSize_ = size;
    if (copy) {
        data_ = Alloc::New(size);
        std::memcpy(data_, data, size);
    } else {
        data_ = const_cast<void*>(data);
    }
}

void __cdecl TreeView::GetData(void** data, unsigned long* size)
{
    *data = data_;
    *size = dataSize_;
}

void __cdecl TreeView::GetDataCopy(void** data, unsigned long* size)
{
    *data = Alloc::New(dataSize_);
    *size = dataSize_;
    std::memcpy(*data, data_, dataSize_);
}

Static* __cdecl TreeView::CreateLine()
{
    auto* line = CreatePart<Static>("Static");
    line->SetName(PString("Line"));
    line->SetListNode(true);
    line->SetDefaultGraphics(PString("Static"));
    line->InitGraphics();
    line->InitMissingGraphics();
    line->SetSubControl(true);
    line->SetValueString(PString("Nul"));
    SizePart(line);
    return line;
}

void __cdecl TreeView::UpdateIcons()
{
    if (!IsVisible()) return;
    if (!hasIcon_) {
        icon_->SetIcon(kDefaultIcon);
        SizePart(icon_);
    }
    bool branch = false;
    for (Region* r = cluster_->FirstChild(); r; r = r->Next()) {
        if (auto* child = dynamic_cast<TreeView*>(r)) {
            branch = true;
            child->UpdateIcons();
        }
    }

    Array<TreeView*, 128> parents;
    parents.Reserve(depth_);
    for (unsigned long i = 0; i < depth_; ++i) parents.Add(GetParentN(this, i + 1));
    const bool last = IsLastTreeNode();
    if (!branch) button_->SetIcon(last ? TreeIconLineLast : TreeIconLineExpand);
    else if (IsExpanded()) button_->SetIcon(last || isRoot_ ? TreeIconMinusLast : TreeIconMinus);
    else button_->SetIcon(last || isRoot_ ? TreeIconPlusLast : TreeIconPlus);
    SizePart(button_);

    if (!depth_) return;
    Region* part = row_->FirstChild();
    for (unsigned long i = depth_; i && part; part = part->Next()) {
        TreeView* ancestor = parents[--i];
        if (auto* line = dynamic_cast<Static*>(part)) {
            if (ancestor) line->SetIcon(ancestor->IsLastTreeNode() ? TreeIconNone : TreeIconLine);
            else line->SetIcon(isRoot_ ? TreeIconLineLast : TreeIconNone);
            SizePart(line);
        }
    }
    row_->ArrangeAll(nullptr);
}

void __cdecl TreeView::UpdateDepth()
{
    for (Region* r = cluster_->FirstChild(); r; r = r->Next())
        if (auto* child = dynamic_cast<TreeView*>(r)) child->UpdateDepth();

    for (Region* r = text_ ? text_->Next() : nullptr; r; r = r->Next()) {
        row_->UnlinkControl(r);
        r->Terminate();
    }
    unsigned long lines = 0;
    for (Region* r = row_->FirstChild(); r && r != button_; r = r->Next()) {
        if (lines == depth_) {
            row_->UnlinkControl(r);
            r->Terminate();
        } else {
            ++lines;
        }
    }
    GetDesktop()->RemoveDeleted(nullptr);
    for (; lines < depth_; ++lines) row_->InsertBefore(CreateLine(), button_);
    row_->ArrangeAll(nullptr);
}

void __cdecl TreeView::UpdateChildren()
{
    UpdateDepth();
    UpdateIcons();
    cluster_->SetSize(GetTreeSize());
    cluster_->SetPos(0, 0);
    cluster_->ArrangeAll(nullptr);
}

void __cdecl TreeView::UpdateSliders()
{
    // Retail 0x8c00 is a bare return; root resizing goes through Scroller::Newsize.
}

Point __cdecl TreeView::GetNodePosition() { return {x, y}; }

Size __cdecl TreeView::GetTreeSize()
{
    if (!IsVisible()) return {};
    Size size = GetTreeRowSize(row_);
    row_->SetSize(size);
    for (Region* r = cluster_->FirstChild(); r; r = r->Next()) {
        auto* child = dynamic_cast<TreeView*>(r);
        if (!child || !child->IsVisible()) continue;
        const Size sub = child->GetTreeSize();
        if (sub.w > size.w) size.w = sub.w;
        size.h += sub.h;
    }
    if (!isRoot_) {
        SetSize(size);
        cluster_->SetSize(size);
    } else if (listView_) {
        listView_->SetViewSize(size);
    }
    cluster_->SetPos(0, 0);
    cluster_->ArrangeAll(nullptr);
    return size;
}

Size __cdecl TreeView::GetTreeRowSize(Row* row)
{
    Size size{};
    if (!row || !row->IsVisible()) return size;
    for (Region* r = row->FirstChild(); r; r = r->Next()) {
        if (!r->IsVisible()) continue;
        size.w += r->w;
        if (r->h > size.h) size.h = r->h;
    }
    return size;
}

TreeView* __cdecl TreeView::FindRootNode(Region* region)
{
    for (; region; region = region->Parent()) {
        if (auto* node = dynamic_cast<TreeView*>(region)) {
            if (node->root_) return node->root_;
            if (node->isRoot_) return node;
        }
    }
    return nullptr;
}

TreeView* __cdecl TreeView::GetParentN(TreeView* node, unsigned long levels)
{
    if (!node || node->isRoot_) return nullptr;
    while (levels--) {
        Region* owner = node->Parent();
        if (owner && owner->GetName() == kCluster) owner = owner->Parent();
        if (!owner) break;
        if (owner->GetName() == PString("ListView")) owner = owner->Parent();
        node = dynamic_cast<TreeView*>(owner);
        if (!node) return nullptr;
    }
    return node;
}

void __cdecl TreeView::RecursiveArrangeAll(Region* region)
{
    if (!region) return;
    for (Region* r = region->FirstChild(); r; r = r->Next()) {
        RecursiveArrangeAll(r);
        if (auto* cluster = dynamic_cast<Cluster*>(r)) cluster->ArrangeAll(nullptr);
    }
}

void __cdecl TreeView::RecursiveRemoveClusterTitle()
{
    if (!cluster_) return;
    for (Region* r = cluster_->FirstChild(); r; r = r->Next())
        if (auto* child = dynamic_cast<TreeView*>(r)) child->RecursiveRemoveClusterTitle();
    cluster_->SetTitle(false);
}

void __cdecl TreeView::OnButtonPress(Static*)
{
    for (Region* r = cluster_->FirstChild(); r; r = r->Next()) {
        if (auto* child = dynamic_cast<TreeView*>(r)) {
            if (child->IsVisible()) Collapse();
            else Expand(false);
            break;
        }
    }
    cluster_->ArrangeAll(nullptr);
    if (Region* owner = Parent()) owner->SetDirty();
}

Region* __cdecl TreeView::GetClickedComponent(const Point& point)
{
    if (Contains(button_->GetAbsRect(), point)) {
        OnButtonPress(button_);
        return button_;
    }
    if (Contains(text_->GetAbsRect(), point)) {
        AddSelection(this);
        return text_;
    }
    for (Region* r = cluster_->FirstChild(); r; r = r->Next()) {
        if (auto* child = dynamic_cast<TreeView*>(r))
            if (Region* hit = child->GetClickedComponent(point)) return hit;
    }
    return nullptr;
}

void __cdecl TreeView::AddSelection(TreeView* node)
{
    if (!node) return;
    const bool multi = (GetDesktop()->GetMouse().modifiers & 2) != 0;
    TreeView* root = GetRootNode();
    if (!root) return;
    auto& selected = root->selection_;
    auto it = selected.Find(node);
    if (it != selected.End()) {
        if (!multi && selected.Count() != 1) {
            UnselectAll();
            AddSelection(node);
        } else {
            ClearNodeSelection(node->text_, node->row_);
            selected.Remove(it);
        }
        return;
    }
    if (!multi) UnselectAll();
    selected.Add(node);
    if (node->row_) {
        node->row_->Select();
        if (TreeView* current = GetRootNode()) current->onSelect_();
    }
}

void __cdecl TreeView::UnselectAll()
{
    TreeView* root = GetRootNode();
    if (!root) return;
    auto& selected = root->selection_;
    for (auto it = selected.First(); it != selected.End(); ++it)
        ClearNodeSelection((*it)->text_, (*it)->row_);
    selected.RemoveAll();
}

bool __cdecl TreeView::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    data(kRoot) >> isRoot_;
    data(kDepth) >> depth_;
    return Scroller::SetProperties(data, tree);
}

bool __cdecl TreeView::GetProperties(ConfigData& data, bool all) const
{
    data(kRoot) << isRoot_;
    data(kDepth) << depth_;
    return Scroller::GetProperties(data, all);
}

Cluster* __cdecl TreeView::GetMainCluster() { return cluster_; }
Row* __cdecl TreeView::GetNodeRow() { return row_; }

TreeView* __cdecl TreeView::GetRootNode()
{
    if (!root_) root_ = FindRootNode(this);
    return root_;
}

}  // namespace Jet::UI
