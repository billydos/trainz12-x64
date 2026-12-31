#include "ListView.h"

#include "Desktop.h"
#include "Scroller.h"
#include "State.h"
#include "../RectMath.h"

#include <jet/Config.h>
#include <algorithm>
#include <cstring>

namespace Jet::UI {
namespace {
const PString kViewPosition("ViewPosition");
const PString kViewSize("ViewSize");
const PString kOnVUpdate("OnVUpdate");
const PString kOnHUpdate("OnHUpdate");
}  // namespace

ListView::ListView() = default;
ListView::~ListView() = default;

bool __cdecl ListView::Init()
{
    SetChildrenDirty();
    return Group::Init();
}

void __cdecl ListView::AddControl(Region* control) { AddControl(control, this); }
void __cdecl ListView::AddControl(Region* control, Region* owner) { Group::AddControl(control, owner); }
void __cdecl ListView::Newsize() { Group::Newsize(); }
void __cdecl ListView::NewsizeSub(Region*) { ArrangeAll(nullptr); }
void __cdecl ListView::SetNewDefaults() { SetDefaultGraphics(PString("ListView")); }
void __cdecl ListView::SetDefaultGraphics(const PString& key) { Region::SetDefaultGraphics(key); }

void __cdecl ListView::Unlink()
{
    Region::Unlink();
    ArrangeAll(nullptr);
}

bool __cdecl ListView::GetProperties(ConfigData& data, bool all) const
{
    data(kViewPosition) << viewPos_;
    data(kViewSize) << viewSize_;
    return Group::GetProperties(data, all);
}

bool __cdecl ListView::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    data(kViewPosition) >> viewPos_;
    data(kViewSize) >> viewSize_;
    return Group::SetProperties(data, tree);
}

void __cdecl ListView::SetCallback(const PString& key, const CallBack& callback)
{
    if (key == kOnVUpdate) onVertical_ = callback;
    else if (key == kOnHUpdate) onHorizontal_ = callback;
    else Group::SetCallback(key, callback);
}

CallBack __cdecl ListView::GetCallback(const PString& key)
{
    if (const char* text = key.Text()) {
        if (!std::strcmp(text, "DoVUpdate")) return CallBack(this, &ListView::DoVUpdate);
        if (!std::strcmp(text, "DoHUpdate")) return CallBack(this, &ListView::DoHUpdate);
    }
    return Region::GetCallback(key);
}

void __cdecl ListView::DoVUpdate(void* value)
{
    viewPos_.y = *static_cast<int*>(value);
    verticalOffset_ = 0;
    SetDirty();
}

void __cdecl ListView::DoHUpdate(void* value)
{
    viewPos_.x = *static_cast<int*>(value);
    SetDirty();
}

void __cdecl ListView::ClampPos(Rect& bounds)
{
    if (Region* owner = Parent()) {
        bounds.x = std::max(bounds.x, 0);
        bounds.y = std::max(bounds.y, 0);
        bounds.w = std::min(bounds.w, owner->w);
        bounds.h = std::min(bounds.h, owner->h);
    }
}

void __cdecl ListView::ClampResize(Rect& bounds, Rect::Handle handle)
{
    Group::ClampResize(bounds, handle);
    if (Region* owner = Parent()) {
        bounds.x = std::max(bounds.x, 0);
        bounds.y = std::max(bounds.y, 0);
        bounds.w = std::min(bounds.x + bounds.w, owner->w) - bounds.x;
        bounds.h = std::min(bounds.y + bounds.h, owner->h) - bounds.y;
    }
}

const Point __cdecl ListView::GetViewPos() const { return viewPos_; }
const Size __cdecl ListView::GetViewSize() const { return viewSize_; }
Point __cdecl ListView::GetPosOffs() const { return {-viewPos_.x, -viewPos_.y}; }
void __cdecl ListView::SetLockedView(bool lock) { locked_ = lock; }

void __cdecl ListView::SetViewPos(const Point& pos)
{
    viewPos_ = {std::max(pos.x, 0), std::max(pos.y, 0)};
    static_cast<Scroller*>(Parent())->RefreshSliders();
    SetDirty();
}

void __cdecl ListView::SetViewSize(const Size& size)
{
    viewSize_ = size;
    if (Region* owner = Parent(); owner && !owner->IsNewsizeLock()) owner->NewsizeSub(this);
    Region::Newsize();
    SetDirty();
}

void ListView::ScrollItem(bool horizontal, bool forward)
{
    if (horizontal && locked_) return;
    Region* item = FirstChild();
    while (item && (horizontal ? item->x < viewPos_.x : item->y < viewPos_.y)) item = item->Next();
    if (!item) return;

    Point pos = viewPos_;
    if (horizontal) {
        const int column = item->x;
        if (forward) {
            do item = item->Next(); while (item && item->x == column);
        } else {
            item = item->Prev();
        }
        const int limit = viewSize_.w - w;
        pos.x = std::min(std::max(item ? item->x : (forward ? limit : 0), 0), limit);
    } else {
        do item = forward ? item->Next() : item->Prev(); while (item && !item->IsVisible());
        const int limit = viewSize_.h - h;
        pos.y = std::min(std::max(item ? item->y : (forward ? limit : 0), 0), limit);
    }
    SetViewPos(pos);
    SetDirty();
}

void __cdecl ListView::LineUp() { ScrollItem(false, false); }
void __cdecl ListView::LineDown() { ScrollItem(false, true); }
void __cdecl ListView::ColumnLeft() { ScrollItem(true, false); }
void __cdecl ListView::ColumnRight() { ScrollItem(true, true); }

void __cdecl ListView::PageUp()
{
    if (!locked_) SetViewPos({viewPos_.x, std::max(viewPos_.y - h, 0)});
}

void __cdecl ListView::PageDown()
{
    if (!locked_) SetViewPos({viewPos_.x, std::max(std::min(viewPos_.y + h, viewSize_.h - h), 0)});
}

bool __cdecl ListView::Delta(Region** path, const Point& delta)
{
    if (*path) return (*path)->Delta(path - 1, delta);
    Point pos{viewPos_.x + delta.x + delta.x / 3, viewPos_.y + delta.y + delta.y / 3};
    pos.x = std::max(std::min(pos.x, viewSize_.w - w), 0);
    pos.y = std::max(std::min(pos.y, viewSize_.h - h), 0);
    if (pos.x != viewPos_.x || pos.y != viewPos_.y) SetViewPos(pos);
    return true;
}

bool __cdecl ListView::RDown(Region** path, const Point& point)
{
    if (*path) return (*path)->RDown(path - 1, point);
    if (locked_ || panning_) return false;
    SetSticky(true);
    panning_ = true;
    if (State* state = GetDesktop()->GetState()) state->SetFocus(this);
    GetDesktop()->SetMouseLock(true);
    return true;
}

void ListView::EndPan()
{
    if (!panning_) return;
    panning_ = false;
    GetDesktop()->SetMouseLock(false);
}

bool __cdecl ListView::RUp(Region** path, const Point& point)
{
    EndPan();
    return !*path || (*path)->RUp(path - 1, point);
}

bool __cdecl ListView::LostFocus(Region** path)
{
    EndPan();
    return Base::LostFocus(path);
}

bool __cdecl ListView::GotKeyFocus() { return GetCount() != 0; }

void __cdecl ListView::SetupTree()
{
    if (GetArrangement() == Arrange::Tree) ArrangeAll(nullptr);
}

void ListView::SetControlsVisible(IChildNode* node, bool visible)
{
    for (; node; node = static_cast<IChildNode*>(node->next)) {
        node->control->SetVisible(visible);
        if (node->firstChild && node->expanded)
            SetControlsVisible(static_cast<IChildNode*>(node->firstChild), visible);
    }
}

void __cdecl ListView::HideControls(IChildNode* node) { SetControlsVisible(node, false); }
void __cdecl ListView::ShowControls(IChildNode* node) { SetControlsVisible(node, true); }

void __cdecl ListView::Contract(IChildNode* node)
{
    node->expanded = false;
    HideControls(static_cast<IChildNode*>(node->firstChild));
    SetDirty();
    ArrangeAll(nullptr);
}

void __cdecl ListView::Expand(IChildNode* node)
{
    node->expanded = true;
    ShowControls(static_cast<IChildNode*>(node->firstChild));
    SetDirty();
    ArrangeAll(nullptr);
}

void __cdecl ListView::SetVisibleBranch(Region* item, bool visible)
{
    for (; item; item = item->Next()) item->SetVisible(visible);
}

void __cdecl ListView::SetVisibleRecursive(Region* item, bool visible)
{
    if (visible) return SetVisibleBranch(item, true);
    for (; item; item = item->Next()) {
        item->SetVisible(false);
        if (Region* child = item->FirstChild()) SetVisibleRecursive(child, false);
    }
}

int __cdecl ListView::GetChildListHeight(Region* item)
{
    int height = 0;
    for (; item; item = item->Next()) {
        if (!item->IsVisible()) continue;
        height += item->h;
        if (Region* child = item->FirstChild()) height += GetChildListHeight(child);
    }
    return height;
}

ListView::IChildNode* ListView::NextExpanded(IChildNode* node)
{
    return static_cast<IChildNode*>(node->firstChild && node->expanded ? node->firstChild : node->NextNode());
}

ListView::IChildNode* __cdecl ListView::FindFirstVisible(IChildNode* node, int top, int bottom)
{
    for (; node; node = NextExpanded(node)) {
        const int start = node->control->y;
        const int end = start + node->control->h - 1;
        if ((start >= top && start <= bottom) || (end >= top && end <= bottom)) break;
    }
    return node;
}

bool __cdecl ListView::LDown(Region** path, const Point& point)
{
    const Point origin = GetAbsPos();
    const Point offset = GetPosOffs();
    const Point local{point.x - origin.x - offset.x, point.y - origin.y - offset.y};
    if (*path) return (*path)->LDown(path - 1, point);

    for (auto* node = FindFirstVisible(nodes.first, y, h - 1); node; node = NextExpanded(node)) {
        Region* item = node->control;
        if (local.y < item->y || local.y > item->y + item->h - 1) continue;
        const int top = item->y + item->h / 2 - 3;
        if (item->FirstChild() && local.x >= 0 && local.x < 300 && local.y >= top && local.y < top + item->h) {
            if (node->expanded) Contract(node);
            else Expand(node);
        }
        return true;
    }
    return *path && (*path)->LDown(path - 1, local);
}

// Both link painters are the same bare return in build 61388 (RVA 0x8c00).
void __cdecl ListView::PaintChildLink(IChildNode*, IChildNode*, int, const Point&, const Rect&) {}
void __cdecl ListView::PaintNextLink(IChildNode*, IChildNode*, int, const Point&, const Rect&) {}

ListView::IChildNode* __cdecl ListView::PaintNodes_R(Bitmap& bitmap, IChildNode* node, const Point& pos,
                                                    const Rect& clip, int bottom)
{
    while (node) {
        Region* item = node->control;
        item->Paint(bitmap, pos, clip);
        node = NextExpanded(node);
        if (!node || item->y >= bottom) break;
    }
    return node;
}

void __cdecl ListView::PaintTree(Bitmap& bitmap, const Point& pos, const Rect& clip)
{
    const int bottom = viewPos_.y + h - 1;
    auto* node = FindFirstVisible(nodes.first, viewPos_.y, bottom);
    PaintNodes_R(bitmap, node, pos, clip, bottom);
}

void __cdecl ListView::PaintChildren(Bitmap& bitmap, const Point& pos, const Rect& clip)
{
    if (GetArrangement() != Arrange::Tree) return Group::PaintChildren(bitmap, pos, clip);
    const Rect bounds{pos.x + x, pos.y + y, w, h};
    const Rect clipped = Intersect(bounds, clip);
    const Point offset = GetPosOffs();
    PaintTree(bitmap, {bounds.x + offset.x, bounds.y + offset.y}, clipped);
}

}  // namespace Jet::UI
