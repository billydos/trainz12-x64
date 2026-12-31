#include "Dialog.h"

#include "Base.h"
#include "DND.h"
#include "Desktop.h"
#include "Menu.h"
#include "Window.h"

#include <jet/KernelStandard.h>
#include <jet/VCall.h>

namespace Jet::UI {
namespace {

const PString kClass("Class"), kGameTransparent("GameTransparent"), kDialog("IDialog"), kOnClose("OnClose");

enum DialogFlag : unsigned {
    Loaded = 1,
    SnapMode = 2,
    Active = 4,
    EditMode = 8,
    GameTransparent = 0x80,
};

}  // namespace

Dialog::Dialog() { InitMembers(); }
Dialog::Dialog(int initialDepth) : Dialog() { depth = initialDepth; }
Dialog::~Dialog() = default;

void __cdecl Dialog::InitMembers()
{
    flags = (flags & ~(Events | Editable)) | Droppable;
    auxiliary = nullptr;
    database = nullptr;
    horizontalSnap = verticalSnap = 32;
    horizontalDiv = verticalDiv = 8;
    dialogFlags = 0x60 | SnapMode;
    depth = 1000;
    if (desktop) typeName = kDialog;
    x = y = 0;
    w = desktop ? desktop->context->width : 0;
    h = desktop ? desktop->context->height : 0;
    SetDirty(false);
    loadCRC = 0;
    stringTable = nullptr;
    stringID = 0;
}

bool __cdecl Dialog::Init()
{
    auxiliary = static_cast<Auxiliary*>(FindChild(PString("Aux"), false));
    SetActive(false);
    return true;
}

// The integer setters share the bare return at 0x10008c00. The viewport owns this rectangle.
void __cdecl Dialog::SetPos(int, int) {}
void __cdecl Dialog::SetSize(int, int) {}

void __cdecl Dialog::SetDefaults()
{
    Region::SetSize(Size{desktop->context->width, desktop->context->height});
}

void __cdecl Dialog::SetViewPortSize(const Rect& viewport)
{
    static_cast<Rect&>(*this) = viewport;
    Region::SetViewPortSize(viewport);
}

void __cdecl Dialog::SetDirty(bool dirty)
{
    if (dirty) SetChildrenDirty();
    else flags &= ~Dirty;
}

void __cdecl Dialog::SetVerticalSnap(int value)
{
    verticalSnap = value;
    if (IsSnapMode()) SetDirty(true);
}

void __cdecl Dialog::SetHorizontalSnap(int value)
{
    horizontalSnap = value;
    if (IsSnapMode()) SetDirty(true);
}

void __cdecl Dialog::SetVerticalSnapDiv(int value)
{
    verticalDiv = value;
    if (IsSnapMode()) SetDirty(true);
}

void __cdecl Dialog::SetHorizontalSnapDiv(int value)
{
    horizontalDiv = value;
    if (IsSnapMode()) SetDirty(true);
}

void __cdecl Dialog::SetSnapMode(bool enabled)
{
    dialogFlags = enabled ? dialogFlags | SnapMode : dialogFlags & ~SnapMode;
    SetDirty(true);
}

void __cdecl Dialog::SnapXYToGrid(Point& pos)
{
    if (!IsEditMode() || !IsSnapMode()) return;
    // 0x10012780 uses the vertical step and divisor for both axes, with signed truncation.
    const auto snap = [this](int value) {
        const int half = static_cast<int>(verticalSnap + 1u) / 2;
        const int scaled = static_cast<int>(static_cast<unsigned>(value) * verticalDiv + half);
        return static_cast<int>(static_cast<unsigned>(scaled / verticalSnap) * verticalSnap) / verticalDiv;
    };
    pos.x = snap(pos.x);
    pos.y = snap(pos.y);
}

bool __cdecl Dialog::IsSnapMode() const { return (dialogFlags & SnapMode) != 0; }
bool __cdecl Dialog::IsActive() const { return (dialogFlags & Active) != 0; }
bool __cdecl Dialog::IsLoaded() const { return (dialogFlags & Loaded) != 0; }
bool __cdecl Dialog::IsEditMode() const { return (dialogFlags & EditMode) != 0; }
bool __cdecl Dialog::IsGameTransparent() const { return (dialogFlags & GameTransparent) != 0; }

void __cdecl Dialog::SetLoaded(bool loaded)
{
    dialogFlags = loaded ? dialogFlags | Loaded : dialogFlags & ~Loaded;
}

void __cdecl Dialog::SetEditMode(bool editing)
{
    dialogFlags = editing ? dialogFlags | EditMode : dialogFlags & ~EditMode;
    NewDialogAll();
}

void __cdecl Dialog::SetActive(bool active)
{
    dialogFlags = active ? dialogFlags | Active : dialogFlags & ~Active;
    if (auxiliary && auxiliary->IsVisible() != active) auxiliary->SetVisible(active);
}

void __cdecl Dialog::SetVisible(bool visible)
{
    if (IsVisible() == visible) return;
    SetVisibleFlag(visible);
    SetCanvasVisible(visible);
    if (!visible) desktop->HideDialog(this);
}

int __cdecl Dialog::GetDepth() const { return depth; }

void __cdecl Dialog::SetDepth(int value)
{
    depth = value;
    auto& tree = desktop->context->regions;
    if (tree.Contains(this)) {
        tree.Unlink(this);
        desktop->AddDialog(this);
    }
    for (Region* child = FirstChild(); child; child = child->Next()) child->BringCanvasToFront();
}

void __cdecl Dialog::SetOpacity(float opacity)
{
    for (Region* child = FirstChild(); child; child = child->Next()) child->SetCanvasOpacity(opacity);
}

void Dialog::SetCanvasOffset(int dx, int dy)
{
    for (Region* child = FirstChild(); child; child = child->Next()) child->SetCanvasOffset(dx, dy);
    if (auxiliary) auxiliary->SetCanvasOffset(dx, dy);
}

void Dialog::SetClipping(const Rect& clip)
{
    if (auxiliary) auxiliary->SetClipping(clip);
    for (Region* child = FirstChild(); child; child = child->Next()) child->SetClipping(clip);
    Region::SetClipping(clip);
}

Rect Dialog::GetClipping() { return Region::GetClipping(); }
Auxiliary* __cdecl Dialog::GetAuxiliary() { return auxiliary; }

void __cdecl Dialog::AddToAux(Region* control)
{
    if (!auxiliary) {
        auxiliary = new Auxiliary;
        Add(auxiliary);
        auxiliary->SetDefaults();
        static_cast<Rect&>(*auxiliary) = *this;
        auxiliary->SetVisible(true);
    }
    auxiliary->AddControl(control);
}

bool __cdecl Dialog::DragGotFocus(DNDPack* pack, bool)
{
    return IsEditable() && dynamic_cast<DNDControlsPack*>(pack);
}

void __cdecl Dialog::DoDrop(DNDPack* pack)
{
    auto* controls = dynamic_cast<DNDControlsPack*>(pack);
    if (!controls) return;
    while (Region* child = controls->Detach()) {
        if (dynamic_cast<Window*>(child) || dynamic_cast<Menu*>(child)) AddControl(child);
        else AddToAux(child);
    }
}

void __cdecl Dialog::DoClose()
{
    if (IsDeleted()) return;
    Terminate();
    onClose();
}

CallBack __cdecl Dialog::GetCallback(const PString& key)
{
    if (key.Compare("DoClose") == 0) return CallBack(this, &Dialog::DoClose);
    return Region::GetCallback(key);
}

void __cdecl Dialog::SetCallback(const PString& key, const CallBack& callback)
{
    if (key == kOnClose) onClose = callback;
    else Region::SetCallback(key, callback);
}

const PString& __cdecl Dialog::GetFile() const { return file; }
void __cdecl Dialog::SetFile(const PString& path) { file = path; }
const PString& Dialog::GetFileName() const { return resource.GetName(); }
void __cdecl Dialog::SetResource(const DialogInstance& instance) { resource = instance; }
void __cdecl Dialog::SetResourceDatabase(const ResourceDatabase* db) { database = db; }
const ResourceDatabase* __cdecl Dialog::GetResourceDatabase() const { return database; }
void __cdecl Dialog::SetLoadCRC(unsigned long crc) { loadCRC = crc; }
unsigned long __cdecl Dialog::GetLoadCRC() const { return loadCRC; }
PString __cdecl Dialog::GetTypeName() const { return typeName; }

bool __cdecl Dialog::GetProperties(ConfigData& data, bool full) const
{
    data(kClass) << typeName;
    if (!full) return true;
    data(kGameTransparent) << IsGameTransparent();
    return Region::GetProperties(data, full);
}

bool __cdecl Dialog::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    data(kClass) >> typeName;
    bool transparent = IsGameTransparent();
    data(kGameTransparent) >> transparent;
    dialogFlags = transparent ? dialogFlags | GameTransparent : dialogFlags & ~GameTransparent;
    const bool result = Region::SetProperties(data, tree);
    static_cast<Rect&>(*this) = {0, 0, desktop->context->width, desktop->context->height};
    return result;
}

void __cdecl Dialog::Dump(Console& console) const
{
    Region::Dump(console);
    console.Printf(" - Depth: ?\n");
}

const char* __cdecl Dialog::GetString(const PString& key)
{
    if (!key.Text()) return nullptr;
    void* table = desktop->GetStringTable();
    if (!table) {
        stringTable = nullptr;
        stringID = 0;
        return nullptr;
    }
    if (table != stringTable) {
        stringTable = table;
        if (name.Text() && VCall<bool>(table, sizeof(void*)))
            stringID = VCall<unsigned long>(stringTable, 2 * sizeof(void*), &name);
        if (!stringID) stringID = id;
    }
    if (!stringID) return nullptr;
    return VCall<const char*>(stringTable, 4 * sizeof(void*), stringID, &key);
}

}  // namespace Jet::UI
