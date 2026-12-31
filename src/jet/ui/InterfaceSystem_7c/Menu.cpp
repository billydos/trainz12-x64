#include "Menu.h"

#include "DND.h"
#include "Desktop.h"
#include "DialogUtils.h"

#include <algorithm>
#include <cstdint>
#include <new>

namespace Jet::UI {
namespace {

const PString kMenu("Menu"), kMenuItem("MenuItem");
const PString kPopup("IsPopup"), kRoot("IsRoot"), kDocked("IsDocked"), kIndent("Indent"), kLink("Link");
const PString kClose("OnClose"), kSelect("OnSelect");

int MaximumExtent(Region* child, Static* caption, int minimum, int Size::*extent)
{
    int result = std::max(minimum, caption ? caption->GetAutoSize().*extent : 0);
    for (; child; child = child->Next()) {
        if (child->IsListNode() && child->IsVisible())
            result = std::max(result, static_cast<GControl*>(child)->GetAutoSize().*extent);
    }
    return result;
}

void MoveCursor(Menu* menu, bool forward)
{
    Desktop* desktop = Region::GetDesktop();
    Region* focus = desktop->GetKeyFocus();
    if (!focus) return;
    Region* item = forward ? focus->Next() : focus->Prev();
    if (!item) {
        item = forward ? menu->FirstChild() : menu->LastChild();
        while (item && !item->IsListNode()) item = forward ? item->Next() : item->Prev();
    }
    if (item && item != focus && item->IsAcceptKeyFocus()) {
        desktop->SetKeyFocus(item);
        item->GotEditFocus({0, 0});
    }
}

template<class T>
bool CanDrop(DNDControlsPack* controls, Dialog* dialog)
{
    if (!dialog || !dialog->IsEditable()) return false;
    for (auto it = controls->First(), end = controls->End(); it != end; ++it)
        if (!dynamic_cast<T*>((*it)->control)) return false;
    return true;
}

}  // namespace

Menu::Menu()
    : caption(nullptr), menuItem(nullptr), dragMode(Idle), handle(Rect::None), indent{2, 2, 2, 2},
      docked(false), root(false), popup(false), active(false), inserting(false), insertPos{}, insertCursor(nullptr)
{
    flags |= Draggable | Droppable | Editable;
    SetDoubleClick(false);
}

Menu::~Menu() = default;

void __cdecl Menu::SetDefaults()
{
    Base::SetDefaults();
    const auto* context = GetDesktop()->context;
    maxSize = {context->width, context->height};
    SetDoubleClick(false);
    mode = ButtonMode;
    selection = Single;
    arrangement = Vertical;
    gutterWidth = spacingWidth = 2;

    auto* label = static_cast<Static*>(CreateInstance(PString("Static")));
    label->SetDefaults();
    caption = label;
    Add(caption);
    caption->SetName(kMenu);
    caption->SetValueString(kMenu);
    caption->SetSubControl(true);
    ArrangeAll(nullptr);
}

void __cdecl Menu::SetNewDefaults() { SetDefaultGraphics(kMenu); }

void __cdecl Menu::SetDefaultGraphics(const PString& value)
{
    Region::SetDefaultGraphics(value);
    caption->SetDefaultGraphics(WithSuffix(value, "Caption"));
}

void __cdecl Menu::SetCaption(const PString& value)
{
    if (!caption) return;
    const int oldHeight = caption->h;
    caption->SetValueString(value);
    caption->SetAutoSize();
    if (caption->h != oldHeight && caption->IsVisible()) ArrangeAll(nullptr);
}

PString __cdecl Menu::GetCaption() const
{
    return caption ? caption->GetValueString() : PString("");
}

bool __cdecl Menu::IsDocked() const { return docked; }
bool __cdecl Menu::IsRoot() const { return root; }
bool __cdecl Menu::IsPopup() const { return popup; }
MenuItem* __cdecl Menu::GetMenuItem() const { return menuItem; }
void __cdecl Menu::SetRoot(bool value) { root = value; }

void __cdecl Menu::SetDocked(bool value)
{
    if (docked == value) return;
    docked = value;
    if (caption) caption->SetVisible(!value);
    ArrangeAll(nullptr);
}

void __cdecl Menu::SetSubMenu(MenuItem* item)
{
    menuItem = item;
    if (caption && (item || !docked)) caption->SetVisible(!item);
    ArrangeAll(nullptr);
}

void __cdecl Menu::SetupMenuStructure(Region* owner, MenuInfo* info)
{
    SetCaption(PString(info->caption));
    arrangement = info->arrangement;
    SetName(PString(info->name));
    const auto* context = GetDesktop()->context;
    maxSize = arrangement == Horizontal ? Size{context->width, 0} : Size{0, context->height};
    for (MenuInfo* entry = info->items; entry->caption; ++entry) {
        GControl* item;
        if (entry->function) {
            item = GetDesktop()->GetMenuFunction(entry->function);
            if (!item) continue;
            item->SetAutoSize();
            AddControl(item);
        } else {
            item = AddItem(PString(entry->caption));
        }
        item->SetName(PString(entry->name));
        if (entry->items) {
            auto* child = static_cast<Menu*>(GetDesktop()->CreateControl(kMenu));
            owner->AddControl(child);
            child->SetupMenuStructure(owner, entry->items);
            child->SetVisible(false);
            static_cast<MenuItem*>(item)->AttachMenu(child);
        }
    }
    SetName(PString(info->name));
    InitMissingGraphics();
}

MenuItem* __cdecl Menu::AddItem(const PString& value)
{
    auto* item = static_cast<MenuItem*>(GetDesktop()->CreateControl(kMenuItem));
    item->SetValueString(value);
    item->SetAutoSize();
    AddControl(item);
    item->Init();
    return item;
}

void __cdecl Menu::AddControl(Region* child)
{
    InsertPre(child);
    Add(child);
    InsertPost(child);
    ArrangeAll(child);
}

const Size __cdecl Menu::GetBorderSize() const
{
    return {indent.x + indent.w, indent.y + indent.h + (caption && caption->IsVisible() ? caption->h : 0)};
}

const Point __cdecl Menu::GetBorderOffset() const
{
    return {indent.x, indent.y + (caption && caption->IsVisible() ? caption->h : 0)};
}

void __cdecl Menu::SetViewSize(const Size& value)
{
    Size size = value;
    if (caption && size.w < caption->GetAutoSize().w) size.w = caption->w;
    const Size border = GetBorderSize();
    SetSize({size.w + border.w, size.h + border.h});
    Region::Newsize();
}

const Size __cdecl Menu::GetViewSize() const
{
    const Size border = GetBorderSize();
    return {w - border.w, h - border.h};
}

const Point __cdecl Menu::GetViewPos() const { return GetBorderOffset(); }

const Rect __cdecl Menu::GetViewRect() const
{
    const Point pos = GetBorderOffset();
    const Size size = GetViewSize();
    return {pos.x, pos.y, size.w, size.h};
}

void __cdecl Menu::ArrangeAll(Region* child)
{
    const Point pos = GetViewPos();
    Rect view{pos.x, pos.y};
    if (docked) {
        Region* parent = Parent();
        view.w = parent->w;
        view.h = parent->h;
    } else {
        const auto* context = GetDesktop()->context;
        view.w = context->width - pos.x;
        view.h = context->height - pos.y;
    }
    switch (arrangement) {
    case None: List_ArrangeNone(); break;
    case ListVertical: List_ArrangeV(view); break;
    case ListHorizontal: List_ArrangeH(view); break;
    case Horizontal: ArrangeHorizontalTiled(view, child); break;
    case Vertical: ArrangeVerticalTiled(view, child); break;
    case Tree: List_ArrangeTree(view); break;
    case Tabs: ArrangeTabs(view, child); break;
    case Tiled: break;
    }
}

int __cdecl Menu::GetMaximumHeight(int minimum) { return MaximumExtent(FirstChild(), caption, minimum, &Size::h); }
int __cdecl Menu::GetMaximumWidth(int minimum) { return MaximumExtent(FirstChild(), caption, minimum, &Size::w); }

void __cdecl Menu::UpdateVertical(int width)
{
    for (Region* item = FirstChild(); item; item = item->Next())
        if (item->IsListNode() && item->IsVisible()) item->SetSize({width, item->h});
}

void __cdecl Menu::UpdateHorizontal(int height)
{
    for (Region* item = FirstChild(); item; item = item->Next())
        if (item->IsListNode() && item->IsVisible()) item->SetSize({item->w, height});
}

void __cdecl Menu::InsertPre(Region* child)
{
    static_cast<GControl*>(child)->GetAutoSize();
    if (arrangement == Vertical) {
        const int width = GetMaximumWidth(child->w);
        child->SetSize({width, child->h});
        if (width > w) UpdateVertical(width);
    } else {
        const int height = GetMaximumHeight(child->h);
        child->SetSize({child->w, height});
        if (height > h) UpdateHorizontal(height);
    }
    Group::InsertPre(child);
}

void __cdecl Menu::NewsizeSub(Region*)
{
    const Size border = GetBorderSize();
    if (arrangement == Vertical) {
        const int width = GetMaximumWidth(0);
        SetSize({border.w + width, h});
        UpdateVertical(width);
    } else {
        const int height = GetMaximumHeight(0);
        SetSize({w, border.h + height});
        UpdateHorizontal(height);
    }
    ArrangeAll(nullptr);
}

bool __cdecl Menu::IsMenuEditable() const
{
    for (Region* parent = Parent(); parent; parent = parent->Parent())
        if (dynamic_cast<Dialog*>(parent) && parent->IsEditable()) return true;
    return false;
}

void __cdecl Menu::Show(const Point& point)
{
    if (!IsVisible() || root) {
        if (!canvas) {
            InitDisplay();
            SetDirty();
        }
        SetVisible(true);
        if (!active && !IsMenuEditable()) {
            active = true;
            GetDesktop()->context->root->AddControl(this);
        }
    }
    BringToFront();
    if (root) {
        MoveTo(point);
        return;
    }
    Point pos = point;
    const auto* context = GetDesktop()->context;
    if (pos.x + w > context->width) pos.x = context->width - w;
    if (pos.y + h > context->height) {
        pos = menuItem->GetAbsPos();
        pos.y -= h;
    }
    MoveTo({std::max(0, pos.x), std::max(0, pos.y)});
}

void __cdecl Menu::Hide()
{
    if (!IsVisible()) return;
    if (auto* item = dynamic_cast<MenuItem*>(current)) item->Unselect();
    current = nullptr;
    if (!root) {
        SetVisible(false);
        onClose();
    }
    if (active && !IsMenuEditable()) {
        GetDesktop()->context->root->UnlinkControl(this);
        active = false;
    }
}

void __cdecl Menu::Shutdown() { Hide(); }

void __cdecl Menu::NewPos()
{
    GControl::NewPos();
    if (current && current != menuItem) current->NewPos();
}

void __cdecl Menu::FocusObject(GControl* control)
{
    bool wasOpen = false;
    if (auto* item = dynamic_cast<MenuItem*>(current)) {
        if (!root) {
            item->HideSubMenu();
        } else if (item->IsOn()) {
            wasOpen = true;
            item->Unselect();
            if (active) {
                GetDesktop()->context->root->UnlinkControl(this);
                active = false;
            }
        }
    }
    current = control;
    if (auto* item = dynamic_cast<MenuItem*>(control)) {
        if (!root) {
            item->ShowSubMenu();
        } else if (wasOpen) {
            item->Select();
            if (!active) {
                GetDesktop()->context->root->AddControl(this);
                active = true;
            }
        }
    }
}

bool __cdecl Menu::LDown(Region** path, const Point& point)
{
    if (*path && *path != caption) return (*path)->LDown(path - 1, point);
    if (!docked) {
        handle = LookupResizeHandle(point);
        if (handle == Rect::None && root) dragMode = Moving;
        if (dragMode != Idle) {
            BringToFront();
            ResetAnchor();
            SetDeltaEvents(true);
            SetSticky(true);
            if (State* state = GetDesktop()->GetState()) state->SetFocus(this);
        }
    }
    return true;
}

bool __cdecl Menu::LUp(Region** path, const Point& point, bool inside)
{
    if (dragMode != Idle) {
        SetDeltaEvents(false);
        SetSticky(false);
        dragMode = Idle;
        handle = Rect::None;
        return *path && (*path)->LUp(path - 1, point, inside);
    }
    if (*path && caption && *path != caption) return Region::LUp(path, point, inside);
    if (!IsMenuEditable()) Shutdown();
    return true;
}

bool __cdecl Menu::Delta(Region** path, const Point& delta)
{
    if (*path) return (*path)->Delta(path - 1, delta);
    if (dragMode == Moving) MoveDelta(delta);
    else if (dragMode == Resizing) Resize(delta, handle);
    return true;
}

bool __cdecl Menu::KeyPress(KeyboardEvent event)
{
    if (!(event.data & 0x80)) return false;
    switch ((event.data >> 16) & 0xff) {
    case 0x5f: CursorPrev(); return true;
    case 0x64: CursorNext(); return true;
    default: return false;
    }
}

void __cdecl Menu::CursorNext() { MoveCursor(this, true); }
void __cdecl Menu::CursorPrev() { MoveCursor(this, false); }

GControl* __cdecl Menu::GetInsertPos(const Point& point, Point& pos)
{
    pos = {};
    GControl* after = nullptr;
    for (Region* item = FirstChild(); item; item = item->Next()) {
        if (!item->IsListNode() || item->IsSubControl()) continue;
        if (!after) pos = {item->x, item->y};
        if (arrangement == Vertical) {
            if (point.y < item->y + item->h / 2) break;
            pos.y = item->y + item->h;
        } else {
            if (point.x < item->x + item->w / 2) break;
            pos.x = item->x + item->w;
        }
        after = static_cast<GControl*>(item);
    }
    return after;
}

bool __cdecl Menu::DragGotFocus(DNDPack* pack, bool apply)
{
    auto* controls = dynamic_cast<DNDControlsPack*>(pack);
    if (!controls || !CanDrop<GControl>(controls, GetDialog())) return false;
    if (apply) {
        inserting = true;
        if (!insertCursor) insertCursor = ::new (Alloc::New(sizeof(Cursor))) Cursor;
        insertCursor->Init(GetDesktop()->database, PString("ArrowRight.cursor"), nullptr);
    }
    return true;
}

void __cdecl Menu::DragMoved(DNDPack*, const Point& point)
{
    const Point origin = GetAbsPos();
    insertPos = {point.x - origin.x, point.y - origin.y};
    Point pos;
    GetInsertPos(insertPos, pos);
    if (insertCursor) *insertCursor = Point{pos.x + origin.x, pos.y + origin.y};
}

void __cdecl Menu::DragLostFocus(DNDPack*)
{
    inserting = false;
    if (insertCursor) {
        insertCursor->~Cursor();
        Alloc::Delete(insertCursor);
        insertCursor = nullptr;
    }
}

void __cdecl Menu::DoDrop(DNDPack* pack)
{
    if (auto* controls = dynamic_cast<DNDControlsPack*>(pack)) {
        const Point origin = GetAbsPos();
        const Point mouse = GetDesktop()->GetMouse().pos;
        Point pos;
        GControl* after = GetInsertPos({mouse.x - origin.x, mouse.y - origin.y}, pos);
        while (Region* item = controls->Detach()) {
            InsertPre(item);
            if (after) InsertAfter(item, after);
            else Push(item);
            InsertPost(item);
            ArrangeAll(item);
        }
    }
    Menu::DragLostFocus(pack);
}

void __cdecl Menu::SetCallback(const PString& key, const CallBack& callback)
{
    if (key == kClose) onClose = callback;
    else Group::SetCallback(key, callback);
}

bool __cdecl Menu::GetProperties(ConfigData& data, bool all) const
{
    data(kPopup) << IsPopup();
    data(kIndent) << indent;
    data(kRoot) << IsRoot();
    data(kDocked) << IsDocked();
    return Group::GetProperties(data, all);
}

bool __cdecl Menu::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    bool isDocked = docked, isRoot = root;
    data(kDocked) >> isDocked;
    data(kRoot) >> isRoot;
    data(kIndent) >> indent;
    docked = isDocked;
    root = isRoot;
    return Group::SetProperties(data, tree);
}

void __cdecl Menu::Unlink()
{
    if (menuItem) menuItem->DetachMenu();
    Region::Unlink();
}

void __cdecl Menu::Dump(Console& console) const
{
    if (inserting) console.Printf(" - DraggingAt: %d,%d\n", insertPos.x, insertPos.y);
}

bool __cdecl Menu::Init()
{
    caption = static_cast<Static*>(FindChild(kMenu, true));
    if (!caption) return false;
    caption->ResizeTo(caption->GetAutoSize());
    caption->SetAutoSize();
    Point pos = GetBorderOffset();
    pos.y -= caption->h;
    caption->SetPos(pos);
    const int height = caption->h;
    caption->SetSize({GetViewSize().w, height});
    caption->SetFixedW();
    const bool result = Group::Init();
    ForceDirty();
    SetDrawn(true);
    if (IsVisible() && !canvas) InitDisplay();
    return result;
}

void __cdecl Menu::RefreshConfig()
{
    ArrangeAll(nullptr);
    Region::RefreshConfig();
}

MenuItem::MenuItem() : subMenu(nullptr) { SetDroppable(true); }
MenuItem::~MenuItem() = default;

void __cdecl MenuItem::SetDefaults() { Switch::SetDefaults(); }
void __cdecl MenuItem::SetDefaultGraphics(const PString& value) { Region::SetDefaultGraphics(value); }

void __cdecl MenuItem::SetNewDefaults()
{
    SetValueString(PString("Menu Item"));
    SetDefaultGraphics(kMenuItem);
}

void __cdecl MenuItem::SetCallback(const PString& key, const CallBack& callback)
{
    if (key == kSelect) onSelect = callback;
    else Switch::SetCallback(key, callback);
}

void __cdecl MenuItem::AttachMenu(Menu* menu)
{
    subMenu = menu;
    menu->SetSubMenu(this);
    subMenu->SetRoot(false);
}

Menu* __cdecl MenuItem::DetachMenu()
{
    Menu* menu = subMenu;
    if (menu) {
        menu->SetSubMenu(nullptr);
        menu->SetRoot(true);
        subMenu = nullptr;
    }
    return menu;
}

void __cdecl MenuItem::ShowSubMenu()
{
    if (!subMenu) return;
    auto* menu = dynamic_cast<Menu*>(Parent());
    if (!menu) return;
    Point point = GetAbsPos();
    if (menu->GetArrangement() == Group::Vertical) point.x += w;
    else point.y += h;
    if (menu->IsRoot()) menu->Show({menu->x, menu->y});
    subMenu->Show(point);
}

void __cdecl MenuItem::HideSubMenu()
{
    if (subMenu) subMenu->Hide();
}

void __cdecl MenuItem::HideRoot()
{
    Region* parent = Parent();
    while (auto* menu = dynamic_cast<Menu*>(parent)) {
        if (menu->IsRoot() || menu->IsPopup()) {
            menu->Shutdown();
            return;
        }
        MenuItem* item = menu->GetMenuItem();
        if (!item) return;
        parent = item->Parent();
    }
}

void __cdecl MenuItem::Select()
{
    ShowSubMenu();
    SetSwOn(true);
    UpdateState();
}

void __cdecl MenuItem::Unselect()
{
    HideSubMenu();
    Switch::Unselect();
}

void __cdecl MenuItem::SelectItem()
{
    if (IsOn()) {
        if (!subMenu) HideRoot();
        GControl::Select();
        onSelect();
    } else {
        GControl::Select();
        if (subMenu && !IsOn()) HideSubMenu();
    }
}

bool __cdecl MenuItem::GotFocus(Region** path)
{
    if ((GetDesktop()->GetMouse().buttons & 1) && !pressed) {
        pressed = true;
        if (!IsOn()) {
            SetSwOn(true);
            onSwitch();
        }
    }
    return Button::GotFocus(path);
}

bool __cdecl MenuItem::LostFocus(Region** path) { return Button::LostFocus(path); }

// Selection occurs on button release; the separate click notifications are consumed.
bool __cdecl MenuItem::LClick(Region**, const Point&) { return true; }
bool __cdecl MenuItem::DoubleLClick(Region**, const Point&) { return true; }

bool __cdecl MenuItem::LDown(Region**, const Point&)
{
    pressed = true;
    if (IsOn()) SetSwOn(false);
    else Select();
    UpdateState();
    SetDirty();
    onSwitch();
    return true;
}

bool __cdecl MenuItem::LUp(Region**, const Point&, bool inside)
{
    const bool wasPressed = pressed;
    pressed = false;
    if (inside && (!subMenu || !IsOn())) SelectItem();
    if (wasPressed) {
        UpdateState();
        SetDirty();
        onSwitch();
    }
    return true;
}

void __cdecl MenuItem::NewPos()
{
    EditBox::NewPos();
    if (subMenu && subMenu->IsVisible()) ShowSubMenu();
}

void __cdecl MenuItem::SetValueInt(int value)
{
    offText.Setf("%d", value);
    EditBox::SetValueInt(value);
}

void __cdecl MenuItem::SetValueFloat(float value)
{
    offText.Setf("%0.2f", value);
    EditBox::SetValueFloat(value);
}

void __cdecl MenuItem::SetValueString(const PString& value)
{
    offText = value;
    EditBox::SetValueString(value);
}

bool __cdecl MenuItem::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    // The link occupies the submenu field until Init resolves it against the root's children.
    unsigned long link = static_cast<unsigned long>(reinterpret_cast<std::uintptr_t>(subMenu));
    data(kLink) >> link;
    subMenu = reinterpret_cast<Menu*>(static_cast<std::uintptr_t>(link));
    return Switch::SetProperties(data, tree);
}

bool __cdecl MenuItem::GetProperties(ConfigData& data, bool all) const
{
    if (subMenu) data(kLink) << subMenu->GetId();
    return Switch::GetProperties(data, all);
}

bool __cdecl MenuItem::Init()
{
    if (subMenu) {
        Region* owner = this;
        while (owner->Parent()) owner = owner->Parent();
        const auto link = reinterpret_cast<std::uintptr_t>(subMenu);
        Region* match = owner->FindChild(static_cast<unsigned long>(link));
        if (!match) {
            for (match = owner->FirstChild(); match && match != subMenu; match = match->Next()) {}
        }
        subMenu = dynamic_cast<Menu*>(match);
        if (subMenu) AttachMenu(subMenu);
    }
    EditBox::Init();
    SetSwOn(false);
    return true;
}

bool __cdecl MenuItem::DragGotFocus(DNDPack* pack, bool apply)
{
    auto* controls = dynamic_cast<DNDControlsPack*>(pack);
    if (!controls) return GControl::DragGotFocus(pack, apply);
    if (subMenu || !CanDrop<Menu>(controls, GetDialog())) return false;
    if (apply) {
        SetDirty();
        SetFocus(true);
    }
    return true;
}

void __cdecl MenuItem::DragLostFocus(DNDPack*)
{
    SetDirty();
    SetFocus(false);
}

void __cdecl MenuItem::DoDrop(DNDPack* pack)
{
    auto* controls = dynamic_cast<DNDControlsPack*>(pack);
    if (!controls) return;
    Dialog* owner = GetDialog();
    while (Region* child = controls->Detach()) {
        const bool attach = !subMenu;
        owner->AddControl(child);
        if (attach) AttachMenu(static_cast<Menu*>(child));
    }
}

}  // namespace Jet::UI
