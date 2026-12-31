#include "Group.h"

#include "DND.h"
#include "Desktop.h"
#include "Menu.h"
#include "Switch.h"
#include "Tab.h"
#include "../RectMath.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <vector>

namespace Jet::UI {
namespace {

enum GroupFlag : unsigned {
    ModeFixed = 1, AutoSize = 2, AutoArrange = 4, DoubleClick = 8, Selecting = 16, NotifyOnSelect = 32
};

void SetFlag(unsigned& flags, unsigned bit, bool enabled)
{
    if (enabled) flags |= bit;
    else flags &= ~bit;
}

bool Tile(const Region* child) { return child->IsListNode() && !child->IsDeleted(); }
bool ListItem(const Region* child) { return child->IsListNode() && !child->IsSubControl(); }

int TiledSize(const Group& group, bool vertical, int limit, int spacing)
{
    int total = 0;
    for (Region* r = group.Child(); r; r = r->Next())
        if (Tile(r)) total += (vertical ? r->h : r->w) + spacing;
    if (!total) return 0;
    if (!limit) {
        const auto* context = Region::GetDesktop()->context;
        limit = vertical ? context->height : context->width;
    }
    const int lines = (limit + total - 1) / limit;
    const int target = total / lines;
    if (lines <= 1) return target;
    int extent = 0;
    for (Region* r = group.Child(); r; r = r->Next()) {
        if (Tile(r)) extent += vertical ? r->h : r->w;
        if (extent >= target) break;
    }
    return extent;
}

struct SortItem {
    PString first, second;
    Region* item;
};

using Compare = int (__cdecl *)(const void*, const void*);

// Keep the PStrings stationary; qsort swaps its records byte-for-byte.
template<Compare compare>
int __cdecl ComparePointers(const void* a, const void* b)
{
    return compare(*static_cast<SortItem* const*>(a), *static_cast<SortItem* const*>(b));
}

void SortGroup(Group& group, const PString* first, const PString* second, Compare compare, bool unique)
{
    std::vector<SortItem> items;
    items.reserve(group.count);
    for (Region* r = group.Child(); r; r = r->Next()) {
        if (!ListItem(r) || (!first && r->IsDeleted())) continue;
        SortItem& row = items.emplace_back();
        row.item = r;
        row.first = static_cast<Value*>(first ? r->GetControl(*first) : r)->GetValue();
        if (second) row.second = static_cast<Value*>(r->GetControl(*second))->GetValue();
    }
    std::vector<SortItem*> order;
    order.reserve(items.size());
    for (auto& row : items) order.push_back(&row);
    if (order.size() > 1) std::qsort(order.data(), order.size(), sizeof(SortItem*), compare);
    for (auto* row : order) group.Del(row->item);
    if (unique) {
        for (size_t i = order.size(); i > 1; --i) {
            if (order[i - 2]->first.Compare(order[i - 1]->first) == 0) {
                delete order[i - 1]->item;
                order[i - 1]->item = nullptr;
            }
        }
    }
    for (auto* row : order)
        if (row->item) group.Add(row->item);
    group.ArrangeAll(nullptr);
}

}  // namespace

Group::Group()
    : currentNode(nullptr), cachedNode(nullptr), cachedControl(nullptr), gutterWidth(4), spacingWidth(0),
      arrangement(None), selection(NoSelection), mode(NormalMode), groupFlags(AutoArrange | DoubleClick),
      maxSize{}, minSize{}, maxItems(INT_MAX), itemCount(0), current(nullptr), groupValue(0)
{
}

Group::~Group() = default;

bool __cdecl Group::Init()
{
    UpdateCount();
    UpdateCurrent();
    return Value::Init();
}

GControl* __cdecl Group::GetSelected() const { return current; }
int __cdecl Group::GetCount() const { return itemCount; }
void __cdecl Group::SetArrangement(Arrange value) { arrangement = value; }
void __cdecl Group::SetSelection(Selection value) { selection = value; }
void __cdecl Group::SetModeFixed(bool enabled) { SetFlag(groupFlags, ModeFixed, enabled); }
void __cdecl Group::SetDoubleClick(bool enabled) { SetFlag(groupFlags, DoubleClick, enabled); }
void __cdecl Group::SetMaxItems(int value) { maxItems = value; }
void __cdecl Group::SetMaxSize(const Size& value) { maxSize = value; }
void __cdecl Group::SetMinSize(const Size& value) { minSize = value; }
void __cdecl Group::SetAutoSize() { groupFlags |= AutoSize; }
void __cdecl Group::SetAutoSize(bool enabled) { SetFlag(groupFlags, AutoSize, enabled); }
void __cdecl Group::SetAutoArrange(bool enabled) { SetFlag(groupFlags, AutoArrange, enabled); }
void __cdecl Group::SetSelectObject(bool enabled) { SetFlag(groupFlags, Selecting, enabled); }
Group::Arrange __cdecl Group::GetArrangement() const { return arrangement; }
bool __cdecl Group::IsVertical() const { return arrangement == Vertical; }
bool __cdecl Group::IsHorizontal() const { return arrangement == Horizontal; }
bool __cdecl Group::IsAutoSize() const { return (groupFlags & AutoSize) != 0; }
bool __cdecl Group::IsAutoArrange() const { return (groupFlags & AutoArrange) != 0; }
bool __cdecl Group::IsDoubleClick() const { return (groupFlags & DoubleClick) != 0; }
bool __cdecl Group::IsSelectObject() const { return (groupFlags & Selecting) != 0; }
void __cdecl Group::InvalidateCurrent() { current = nullptr; }
void __cdecl Group::SetGutterWidth(unsigned value) { gutterWidth = value; }
void __cdecl Group::SetSpacingWidth(unsigned value) { spacingWidth = value; }

void __cdecl Group::SetMode(Mode value)
{
    mode = value;
    switch (value) {
    case NormalMode:
        arrangement = None;
        selection = NoSelection;
        SetDoubleClick(true);
        return;
    case IndexMode:
    case MaskMode:
        arrangement = Vertical;
        selection = value == IndexMode ? Single : Multiple;
        break;
    case TabMode:
        arrangement = Tabs;
        [[fallthrough]];
    case ButtonMode:
        selection = Single;
        break;
    default: return;
    }
    SetDoubleClick(false);
}

// These hooks, including List_ArrangeT, fold to the same ret at 0x8c00.
void __cdecl Group::FocusObject(GControl*) {}
void __cdecl Group::List_ArrangeT(const Rect&) {}
void __cdecl Group::SetViewPos(const Point&) {}
void __cdecl Group::SetViewSize(const Size&) {}
void __cdecl Group::U_BoundUpdate(const Size&) {}
const Point __cdecl Group::GetViewPos() const { return {x, y}; }
const Size __cdecl Group::GetViewSize() const { return {w, h}; }
const Rect __cdecl Group::GetViewRect() const
{
    const Size size = GetViewSize();
    return {0, 0, size.w, size.h};
}

void __cdecl Group::NewPos() { GControl::NewPos(); }
void __cdecl Group::NewPosSub(Region*) { ArrangeAll(nullptr); }
void __cdecl Group::NewsizeSub(Region*) { ArrangeAll(nullptr); }
void __cdecl Group::NewDialog() { if (mode != TabMode) ArrangeAll(nullptr); }

void __cdecl Group::Newsize()
{
    if (IsNewsizeLock()) return;
    SetAutoArrange(false);
    SetNewsizeLock(true);
    GControl::Newsize();
    SetAutoArrange(true);
    ArrangeAll(nullptr);
    SetNewsizeLock(false);
}

void __cdecl Group::ClampResize(Rect& rect, Rect::Handle handle)
{
    Region::ClampResize(rect, handle);
    rect.w = std::clamp(rect.w, 0, maxSize.w > 0 ? maxSize.w : INT_MAX);
    rect.h = std::clamp(rect.h, 0, maxSize.h > 0 ? maxSize.h : INT_MAX);
}

void __cdecl Group::PaintChildren(Bitmap& bitmap, const Point& offset, const Rect& clip)
{
    Point origin{x + offset.x, y + offset.y};
    const Point delta = GetPosOffs();
    origin.x += delta.x;
    origin.y += delta.y;
    const Rect area = Translated(*this, offset);
    const Rect clipped = Intersect(area, clip);
    if (clipped.w <= 0 || clipped.h <= 0) return;
    for (Region* child = Child(); child; child = child->Next()) {
        if (!child->IsVisible()) continue;
        const Rect bounds = Translated(*child, origin);
        if ((child->IsDirty() && Overlaps(area, bounds)) || Overlaps(clipped, bounds))
            child->Paint(bitmap, origin, clipped);
    }
}

bool __cdecl Group::GetProperties(ConfigData& data, bool all) const
{
    data(PString("ModeFixed")) << ((groupFlags & ModeFixed) != 0);
    data(PString("AutoBounds")) << IsAutoSize();
    data(PString("Arrange")) << static_cast<int>(arrangement);
    data(PString("SelectionMode")) << static_cast<int>(selection);
    data(PString("GroupMode")) << static_cast<int>(mode);
    data(PString("MaxSize")) << maxSize;
    data(PString("DoubleClick")) << IsDoubleClick();
    data(PString("NotifyOnSelect")) << ((groupFlags & NotifyOnSelect) != 0);
    data(PString("Gutter")) << static_cast<unsigned long>(gutterWidth);
    return Base::GetProperties(data, all);
}

bool __cdecl Group::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    bool notify = (groupFlags & NotifyOnSelect) != 0, fixed = (groupFlags & ModeFixed) != 0;
    bool autoSize = IsAutoSize(), doubleClick = IsDoubleClick();
    data(PString("NotifyOnSelect")) >> notify;
    SetFlag(groupFlags, NotifyOnSelect, notify);
    data(PString("ModeFixed")) >> fixed;
    SetModeFixed(fixed);
    int value = arrangement;
    data(PString("Arrange")) >> value;
    arrangement = static_cast<Arrange>(value);
    value = selection;
    data(PString("SelectionMode")) >> value;
    selection = static_cast<Selection>(value);
    value = mode;
    data(PString("GroupMode")) >> value;
    mode = static_cast<Mode>(value);
    data(PString("MaxSize")) >> maxSize;
    data(PString("AutoBounds")) >> autoSize;
    SetAutoSize(autoSize);
    data(PString("DoubleClick")) >> doubleClick;
    SetDoubleClick(doubleClick);
    unsigned long gutter = gutterWidth;
    data(PString("Gutter")) >> gutter;
    gutterWidth = gutter;
    return Base::SetProperties(data, tree);
}

void __cdecl Group::SetCallback(const PString& key, const CallBack& callback)
{
    static const PString select("OnSelect"), doubleClick("OnDoubleClickSelect");
    if (key == select) onSelect = callback;
    else if (key == doubleClick) onDoubleClick = callback;
    else GControl::SetCallback(key, callback);
}

void __cdecl Group::Dump(Console& console) const
{
    static const char* const arrangements[] = {
        "None", "Vertical", "Horizontal", "Horizontal Tiled", "Vertical Tiled", "Tiled", "Tree", "Tab"};
    static const char* const selections[] = {"None", "Single", "Multi"};
    static const char* const modes[] = {"None", "Radio", "Check", "Menu", "Tab"};
    Region::Dump(console);
    console.Printf(" - Mode/Sel/A: %s - %s - %s\n", modes[mode], selections[selection], arrangements[arrangement]);
    console.Printf(" - GroupValue: (%lu) %s\n", static_cast<unsigned long>(groupValue), GetValue().Text());
    if (current) console.Printf(" - Selected: (%s) %s\n", current->GetTypeName().Text(), current->GetValue().Text());
}

bool __cdecl Group::DragGotFocus(DNDPack* pack, bool)
{
    auto* controls = dynamic_cast<DNDControlsPack*>(pack);
    if (!controls) return false;
    for (auto it = controls->First(); it != controls->End(); ++it) {
        Region* control = (*it)->control;
        if (mode == IndexMode && !dynamic_cast<Radio*>(control)) return false;
        if (mode == MaskMode && !dynamic_cast<Check*>(control)) return false;
        if (mode == TabMode && !dynamic_cast<Tab*>(control)) return false;
        if (!dynamic_cast<GControl*>(control) || dynamic_cast<Menu*>(control)) return false;
    }
    return true;
}

void __cdecl Group::DoDrop(DNDPack* pack)
{
    auto* controls = dynamic_cast<DNDControlsPack*>(pack);
    if (!controls) return;
    while (Region* control = controls->Detach()) {
        const Point offset = GetPosOffs();
        const Point origin = GetAbsPos();
        control->x -= origin.x + offset.x;
        control->y -= origin.y + offset.y;
        AddControl(control);
        control->SetDirty();
    }
}

void __cdecl Group::AddControlFast(Region* control)
{
    InsertPre(control);
    Add(control);
    InsertPost(control);
}

void __cdecl Group::AddItemFast(GControl* control) { AddControlFast(control); }
void __cdecl Group::AddItem(GControl* control) { AddControl(control); }

void __cdecl Group::AddControl(Region* control)
{
    AddControlFast(control);
    ArrangeAll(control);
}

void __cdecl Group::AddControl(Region* control, Region* owner)
{
    InsertPre(control);
    owner->Add(control);
    InsertPost(control);
    ArrangeAll(control);
}

void __cdecl Group::InsertControlAfter(Region* control, Region* after)
{
    InsertPre(control);
    if (after) InsertAfter(control, after);
    else Push(control);
    InsertPost(control);
    ArrangeAll(control);
}

void __cdecl Group::InsertPre(Region* control)
{
    control->ClearRelative();
    control->SetListNode(true);
    ++itemCount;
    if (mode != NormalMode) return;
    if (GControl* first = GetIndex(0)) {
        if (itemCount >= maxItems) {
            first->Unselect();
            UnlinkControl(first);
            first->Terminate();
        }
        return;
    }
    if (!(groupFlags & ModeFixed)) {
        if (dynamic_cast<Radio*>(control)) return SetMode(IndexMode);
        if (dynamic_cast<Check*>(control)) return SetMode(MaskMode);
    }
    if (dynamic_cast<Tab*>(control)) SetMode(TabMode);
}

void __cdecl Group::InsertPost(Region* control)
{
    auto* item = static_cast<GControl*>(control);
    if (mode == TabMode || (mode == IndexMode && !current)) item->Select();
    else if (mode == IndexMode && item->IsOn()) item->Unselect();
    else if (mode == MaskMode) UpdateGroupValue();
}

GControl* __cdecl Group::AddItem(const PString& text)
{
    auto* item = static_cast<Switch*>(GetDesktop()->CreateControl(PString("Switch")));
    item->SetDefaultGraphics(PString("Text"));
    Region* root = Parent();
    if (root) {
        while (root->Parent()) root = root->Parent();
        root->AddControl(item);
    }
    item->SetIcon(PString("DefaultText"));
    item->SetBorder(PString("DefaultText"));
    item->InitMissingGraphics();
    item->SetName(text);
    item->SetOnText(text);
    item->SetOffText(text);
    item->SetSwOn(false);
    item->SetAutoSize();
    if (root) item->Unlink();
    AddControl(item);
    return item;
}

void __cdecl Group::UnlinkControl(Region* control)
{
    if (itemCount) --itemCount;
    control->SetListNode(false);
    if (current == control) {
        current = nullptr;
        if (selection == Single) {
            if (GControl* first = GetIndex(0)) {
                ArrangeAll(nullptr);
                first->Select();
                return;
            }
        }
    }
    if (!GetIndex(0) && mode != ButtonMode && !(groupFlags & ModeFixed)) {
        mode = NormalMode;
        arrangement = None;
        selection = NoSelection;
    }
    UpdateGroupValue();
    ArrangeAll(nullptr);
}

void __cdecl Group::RemoveItem(GControl* item)
{
    UnlinkControl(item);
    GetDesktop()->UnlinkRegion(item);
}

void __cdecl Group::DeleteItem(GControl* item)
{
    UnlinkControl(item);
    GetDesktop()->Free(item);
}

void __cdecl Group::DeleteItem(const PString& key)
{
    if (auto* item = dynamic_cast<GControl*>(GetControl(key))) DeleteItem(item);
}

void __cdecl Group::DeleteAll()
{
    Region* child = Child();
    if (!child) return;
    for (; child; child = child->Next())
        if (child->IsListNode()) child->Terminate();
    itemCount = 0;
    currentNode = nullptr;
    current = nullptr;
    SetViewPos({0, 0});
    SetViewSize({0, 0});
    SetDirty();
}

void __cdecl Group::MoveUp(GControl* item)
{
    Region* before = item->Prev();
    if (!before) return;
    const auto oldId = item->GetId(), newId = before->GetId();
    Del(item);
    InsertBefore(item, before);
    item->SetId(newId);
    before->SetId(oldId);
    ArrangeAll(nullptr);
}

void __cdecl Group::MoveDown(GControl* item)
{
    Region* after = item->Next();
    if (!after) return;
    const auto oldId = item->GetId(), newId = after->GetId();
    Del(item);
    InsertAfter(item, after);
    item->SetId(newId);
    after->SetId(oldId);
    ArrangeAll(nullptr);
}

void __cdecl Group::MoveTop(GControl* item)
{
    if (!item->Prev()) return;
    Del(item);
    Push(item);
    ArrangeAll(nullptr);
}

void __cdecl Group::MoveBottom(GControl* item)
{
    if (!item->Next()) return;
    Del(item);
    Add(item);
    ArrangeAll(nullptr);
}

int __cdecl Group::SortItemsAscending(const void* a, const void* b)
{
    return static_cast<const SortItem*>(a)->first.Compare(static_cast<const SortItem*>(b)->first);
}

int __cdecl Group::SortItemsDecending(const void* a, const void* b) { return SortItemsAscending(b, a); }

int __cdecl Group::SortItemsAscending2(const void* a, const void* b)
{
    const auto& left = *static_cast<const SortItem*>(a);
    const auto& right = *static_cast<const SortItem*>(b);
    return left.first == right.first ? left.second.Compare(right.second) : left.first.Compare(right.first);
}

int __cdecl Group::SortItemsDecending2(const void* a, const void* b) { return SortItemsAscending2(b, a); }

void __cdecl Group::Sort(const PString& first, const PString& second, bool ascending)
{
    if (second.Length())
        SortGroup(*this, &first, &second, ascending ? ComparePointers<SortItemsAscending2> : ComparePointers<SortItemsDecending2>, false);
    else
        SortGroup(*this, &first, nullptr, ascending ? ComparePointers<SortItemsAscending> : ComparePointers<SortItemsDecending>, false);
}

void __cdecl Group::Sort(bool ascending, bool unique)
{
    SortGroup(*this, nullptr, nullptr, ascending ? ComparePointers<SortItemsAscending> : ComparePointers<SortItemsDecending>, unique);
}

void __cdecl Group::UpdateCount()
{
    itemCount = 0;
    for (Region* r = Child(); r; r = r->Next())
        if (r->IsListNode()) ++itemCount;
}

void __cdecl Group::UpdateCurrent()
{
    if (selection != Single) return;
    for (Region* r = Child(); r; r = r->Next()) {
        if (!r->IsListNode()) continue;
        auto* item = static_cast<GControl*>(r);
        if (item->IsOn()) return SelectObject(item, false);
    }
}

int __cdecl Group::GetSelectedCount() const
{
    int result = 0;
    for (Region* r = Child(); r; r = r->Next())
        if (ListItem(r) && static_cast<GControl*>(r)->IsOn()) ++result;
    return result;
}

void __cdecl Group::GetList(FastDynamicArray<Region*>& list)
{
    for (Region* r = Child(); r; r = r->Next())
        if (ListItem(r)) list.Add(r);
}

void __cdecl Group::GetSelectedList(FastDynamicArray<Region*>& list)
{
    for (Region* r = Child(); r; r = r->Next())
        if (ListItem(r) && static_cast<GControl*>(r)->IsOn()) list.Add(r);
}

unsigned __cdecl Group::GetListPos(GControl* item)
{
    if (!item) return 0;
    unsigned pos = 0;
    for (Region* r = Child(); r && r != item; r = r->Next())
        if (r->IsListNode()) ++pos;
    return pos;
}

GControl* __cdecl Group::GetIndex(int index)
{
    for (Region* r = Child(); r; r = r->Next())
        if (r->IsListNode() && !index--) return static_cast<GControl*>(r);
    return nullptr;
}

void __cdecl Group::ClearSelection()
{
    if (current) current->Unselect();
    current = nullptr;
}

void __cdecl Group::UnselectAll(GControl* except)
{
    for (Region* r = Child(); r; r = r->Next()) {
        if ((!r->IsListNode() && r->IsSubControl()) || r == except) continue;
        auto* item = static_cast<GControl*>(r);
        if (item->IsOn()) item->Unselect();
    }
}

void __cdecl Group::SelectBetween(GControl* first, GControl* last)
{
    int endpoints = 0;
    for (Region* r = Child(); r; r = r->Next()) {
        if (!r->IsListNode() && r->IsSubControl()) continue;
        auto* item = static_cast<GControl*>(r);
        const bool endpoint = item == first || item == last;
        const bool select = endpoints == 1 || (!endpoints && endpoint);
        if (select != item->IsOn()) {
            if (select) item->Select();
            else item->Unselect();
        }
        if (endpoint) ++endpoints;
    }
}

void __cdecl Group::SelectObject(GControl* item, bool doubleClick)
{
    if (IsSelectObject()) return;
    SetSelectObject(true);
    const bool same = selection == Single && item && item == current && mode != ButtonMode;
    if (same) {
        item->SelectSame();
    } else {
        if (selection == Single) {
            if (current) current->Unselect();
            current = item;
        } else {
            const Mouse& mouse = GetDesktop()->GetMouse();
            if (!(mouse.modifiers & 2)) UnselectAll(item);
            if (mouse.modifiers & 4) SelectBetween(current, item);
            else current = item;
        }
        if (mode == IndexMode) groupValue = GetListPos(item);
        else if (mode == MaskMode) {
            const unsigned pos = GetListPos(item);
            if (pos < 32) {
                const unsigned mask = 1u << pos;
                groupValue &= ~mask;
                if (item->IsOn()) groupValue |= mask;
            }
        }
    }
    if (doubleClick) onDoubleClick();
    else if (!same || (groupFlags & NotifyOnSelect)) onSelect();
    SetSelectObject(false);
}

void __cdecl Group::UpdateGroupValue()
{
    if (mode == IndexMode) groupValue = GetListPos(current);
    else if (mode == MaskMode) {
        groupValue = 0;
        unsigned index = 0;
        for (Region* r = Child(); r && index < 32; r = r->Next()) {
            if (!r->IsListNode()) continue;
            if (static_cast<GControl*>(r)->IsOn()) groupValue |= 1u << index;
            ++index;
        }
    }
}

int __cdecl Group::GetValueInt() const
{
    if (mode == IndexMode || mode == MaskMode) return groupValue;
    return current ? current->GetValueInt() : 0;
}

const PString __cdecl Group::GetValueString() const
{
    if (mode != IndexMode && mode != MaskMode) return current ? current->GetValueString() : PString("");
    PString text;
    text.Setf("%u", static_cast<unsigned>(groupValue));
    return text;
}

void __cdecl Group::SetValueInt(int value)
{
    if (mode != MaskMode) {
        if (GControl* item = GetIndex(value)) item->Select();
        return;
    }
    const int limit = std::min(itemCount, 32);
    for (int i = 0; i < limit; ++i, value >>= 1) {
        auto* item = static_cast<Switch*>(GetIndex(i));
        const bool on = (value & 1) != 0;
        if (item->IsOn() == on) continue;
        item->SetSwOn(on);
        if (on) item->Select();
        else item->Unselect();
    }
}

void __cdecl Group::SetValueString(const PString& value)
{
    for (Region* r = Child(); r; r = r->Next()) {
        if (!r->IsListNode()) continue;
        auto* item = static_cast<GControl*>(r);
        if (item->GetValueString() == value) return item->Select();
    }
}

bool __cdecl Group::Node_IsNodeOpen(Region* region)
{
    Region* child = region->Child();
    return child && child->IsVisible();
}

void __cdecl Group::Node_MoveDown(Region* node, int delta)
{
    for (; node; node = node->Next()) {
        node->h += delta;
        if (node->Child()) Node_MoveDown(node->Child(), delta);
    }
}

void __cdecl Group::AddTreeNode(GControl* item) { AddTreeNode(nullptr, item); }

void __cdecl Group::AddTreeNode(GControl* owner, GControl* item)
{
    IChildNode* parentNode = nullptr;
    if (owner) {
        if (owner == cachedControl) parentNode = cachedNode;
        else {
            auto* up = cachedNode ? static_cast<IChildNode*>(cachedNode->parent) : nullptr;
            if (up && cachedControl == up->control) parentNode = up;
            else {
                parentNode = nodes.first;
                while (parentNode && parentNode->control != owner)
                    parentNode = static_cast<IChildNode*>(parentNode->Walk());
                if (!parentNode) return;
                if (!parentNode->expanded) item->SetVisible(false);
            }
            cachedNode = parentNode;
        }
    }
    nodes.Add(new IChildNode(item), parentNode);
    Add(item);
}

int __cdecl Group::List_ArrangeTreeRecurse(Point& origin, IChildNode* node, int depth, int offset,
                                           int& right, int& bottom)
{
    const int start = offset;
    for (; node; node = static_cast<IChildNode*>(node->next)) {
        GControl* item = node->control;
        item->SetPos(Point{0, origin.y + offset});
        item->SetColumn(0, depth * 16);
        item->SetColumn(1, 150);
        item->SetColumn(2, 400);
        node->depth = depth;
        right = std::max(right, item->x + item->w);
        bottom = std::max(bottom, item->y + item->h);
        offset += item->h;
        if (node->expanded && node->firstChild)
            offset += List_ArrangeTreeRecurse(origin, static_cast<IChildNode*>(node->firstChild),
                                              depth + 1, offset, right, bottom);
    }
    return offset - start;
}

void __cdecl Group::List_ArrangeTree(const Rect&)
{
    Point origin{0, 10};
    Size extent{};
    List_ArrangeTreeRecurse(origin, nodes.first, 1, 0, extent.w, extent.h);
    SetViewSize(extent);
}

void __cdecl Group::List_ArrangeVRecurse(const Rect&, Region* item, int& left, int& top, int& width, int& height)
{
    for (; item; item = item->Next()) {
        if (!item->IsListNode()) continue;
        if (item->IsVisible() && !item->IsDeleted()) {
            item->SetPos(Point{left, top});
            top += item->h;
            height += item->h;
        }
        width = std::max(width, left + item->w);
    }
}

void __cdecl Group::List_ArrangeHRecurse(const Rect&, Region* item, int& left, int& top, int& width, int& height)
{
    for (; item; item = item->Next()) {
        if (!item->IsListNode()) continue;
        if (item->IsVisible() && !item->IsDeleted()) {
            item->SetPos(Point{left, top});
            left += item->w;
        }
        width += item->w;
        height = std::max(height, top + item->h);
    }
}

void __cdecl Group::List_ArrangeV(const Rect& view)
{
    int left = view.x + (arrangement == Tree ? 10 : 0), top = view.y, width = 0, height = 0;
    List_ArrangeVRecurse(view, Child(), left, top, width, height);
    SetViewSize({width - view.x, height - view.y});
}

void __cdecl Group::List_ArrangeH(const Rect& view)
{
    int left = view.x, top = view.y + (arrangement == Tree ? 10 : 0), width = 0, height = 0;
    List_ArrangeHRecurse(view, Child(), left, top, width, height);
    SetViewSize({width - view.x, height - view.y});
}

void __cdecl Group::List_ArrangeHT(const Rect& view)
{
    const int limit = std::max(maxSize.w, view.x + view.w);
    int left = view.x, top = view.y, rowHeight = 0, right = 0;
    for (Region* r = Child(); r; r = r->Next()) {
        if (!Tile(r)) continue;
        if (left + r->w > limit) {
            left = view.x;
            top += rowHeight;
            rowHeight = 0;
            right = std::max(right, left + r->w);
        }
        rowHeight = std::max(rowHeight, r->h);
        r->SetPos(Point{left, top});
        left += r->w;
    }
    SetViewSize({right, top - view.y});
}

void __cdecl Group::List_ArrangeVT(const Rect& view)
{
    const int limit = std::min(maxSize.h, view.y + view.h);
    int left = view.x, top = view.y, columnWidth = 0, bottom = 0;
    for (Region* r = Child(); r; r = r->Next()) {
        if (!Tile(r)) continue;
        if (top + r->h > limit) {
            top = view.y;
            left += columnWidth;
            columnWidth = 0;
            bottom = std::max(bottom, top + r->h);
        }
        columnWidth = std::max(columnWidth, r->w);
        r->SetPos(Point{left, top});
        top += r->h;
    }
    SetViewSize({left - view.x, bottom});
}

void __cdecl Group::List_ArrangeNone()
{
    Size extent{};
    for (Region* r = Child(); r; r = r->Next()) {
        if (!r->IsListNode()) continue;
        extent.w = std::max(extent.w, r->x + r->w - 1);
        extent.h = std::max(extent.h, r->y + r->h - 1);
    }
    SetViewSize(extent);
}

void __cdecl Group::AddVertical(Region* item)
{
    const Rect view = GetViewRect();
    item->SetPos(Point{view.x, view.y + view.h});
    SetViewSize({std::max(view.w, item->x + item->w), std::max(view.h, item->y + item->h)});
}

void __cdecl Group::AddHorizontal(Region* item)
{
    const Rect view = GetViewRect();
    item->SetPos(Point{view.x + view.w, view.y});
    SetViewSize({std::max(view.w, item->x + item->w), std::max(view.h, item->y + item->h)});
}

int __cdecl Group::GetVerticalTiledSize() const { return TiledSize(*this, true, maxSize.h, spacingWidth); }
int __cdecl Group::GetHorizontalTiledSize() const { return TiledSize(*this, false, maxSize.w, spacingWidth); }

void __cdecl Group::ArrangeVerticalTiled(const Rect& view, Region*)
{
    int limit;
    if (mode == ButtonMode) limit = view.y + GetVerticalTiledSize();
    else if (mode == NormalMode) limit = maxSize.h > 0 ? std::min(maxSize.h, h) : h;
    else limit = std::max(maxSize.h, view.y + view.h - 1);
    Point pos{view.x, view.y}, end = pos;
    for (Region* r = Child(); r; r = r->Next()) {
        if (!Tile(r)) continue;
        if (pos.y + r->h > limit) pos = {end.x + static_cast<int>(gutterWidth), view.y};
        end.x = std::max(end.x, pos.x + r->w);
        end.y = std::max(end.y, pos.y + r->h);
        r->SetPos(pos);
        pos.y += r->h + spacingWidth;
    }
    SetViewSize({end.x - view.x, end.y - view.y});
}

void __cdecl Group::ArrangeHorizontalTiled(const Rect& view, Region*)
{
    const int limit = mode == ButtonMode ? view.x + GetHorizontalTiledSize() : std::max(maxSize.w, view.x + view.w - 1);
    Point pos{view.x, view.y}, end = pos;
    for (Region* r = Child(); r; r = r->Next()) {
        if (!Tile(r)) continue;
        if (pos.x + r->w > limit) pos = {view.x, end.y + static_cast<int>(gutterWidth)};
        end.x = std::max(end.x, pos.x + r->w);
        end.y = std::max(end.y, pos.y + r->h);
        r->SetPos(pos);
        pos.x += r->w + spacingWidth;
    }
    SetViewSize({end.x - view.x, end.y - view.y});
}

unsigned __cdecl Group::GetTabsSize() const
{
    int left = 0, top = 0, bottom = 0;
    for (Region* r = Child(); r; r = r->Next()) {
        if (!Tile(r)) continue;
        const Size button = static_cast<Tab*>(r)->GetTabButtonSize();
        if (left + button.w > w) {
            top += bottom;
            left = 0;
        } else left += button.w;
        bottom = std::max(bottom, button.h + top);
    }
    return bottom;
}

void __cdecl Group::ArrangeTabs(const Rect& view, Region*)
{
    int left = view.x, top = view.y, rowHeight = 0;
    const int height = GetTabsSize();
    for (Region* r = Child(); r; r = r->Next()) {
        if (!Tile(r)) continue;
        auto* tab = static_cast<Tab*>(r);
        if (left + tab->GetTabButtonSize().w > w) {
            left = 0;
            top += rowHeight;
            rowHeight = 0;
        }
        tab->SetPos(0, top);
        tab->SetSize(Size{w, h - height});
        tab->SetTabButtonPos({left, 0});
        tab->SetTabHeight(height);
        const Size button = tab->GetTabButtonSize();
        left += button.w;
        rowHeight = std::max(rowHeight, button.h);
    }
}

void __cdecl Group::ArrangeAll(Region* added)
{
    if (!IsAutoArrange()) return;
    const Rect view = GetViewRect();
    switch (arrangement) {
    case None: List_ArrangeNone(); break;
    case ListVertical:
        if (added) AddVertical(added);
        else List_ArrangeV(view);
        break;
    case ListHorizontal: List_ArrangeH(view); break;
    case Horizontal: ArrangeHorizontalTiled(view, added); break;
    case Vertical: ArrangeVerticalTiled(view, added); break;
    case Tree: List_ArrangeTree(view); break;
    case Tiled: break;
    case Tabs: ArrangeTabs(view, added); break;
    }
}

}  // namespace Jet::UI
