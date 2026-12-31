#include "Base.h"

#include "Desktop.h"
#include "Menu.h"
#include <jet/Config.h>

namespace Jet::UI {
namespace {

const PString kNormal("NormalBorder"), kFocus("FocusBorder"), kDisabled("DisabledBorder");
constexpr char kNormalSuffix[] = ".bmborder";
constexpr char kFocusSuffix[] = ",focus.bmborder";
constexpr char kDisabledSuffix[] = ",disable.bmborder";

}  // namespace

PString WithSuffix(const PString& name, const char* suffix)
{
    PString result(name);
    result.node = PString::Cache()->Ins(result.node, reinterpret_cast<const unsigned char*>(suffix), result.Length());
    return result;
}

Base::Base() : currentBorder(nullptr) {}
Base::~Base() = default;

const Border& __cdecl Base::GetNormalBorder() const { return normalBorder; }
const Border& __cdecl Base::GetFocusBorder() const { return focusBorder; }
const Border& __cdecl Base::GetDisabledBorder() const { return disabledBorder; }

const Border* __cdecl Base::GetCurrentBorderState() const
{
    if (IsDisabled()) return &disabledBorder;
    return IsFocus() ? &focusBorder : &normalBorder;
}

void __cdecl Base::UpdateBorderState()
{
    const Border* previous = currentBorder;
    currentBorder = GetCurrentBorderState();
    if (previous && currentBorder && previous != currentBorder && *currentBorder != *previous) SetDirty();
}

bool __cdecl Base::GotFocus(Region** path)
{
    const bool handled = Region::GotFocus(path);
    UpdateBorderState();
    return handled;
}

bool __cdecl Base::LostFocus(Region** path)
{
    const bool handled = Region::LostFocus(path);
    UpdateBorderState();
    return handled;
}

bool __cdecl Base::Init()
{
    currentBorder = GetCurrentBorderState();
    return true;
}

void __cdecl Base::InitBorders()
{
    const ResourceDatabase* db = GetResourceDatabase();
    normalBorder.Init(db);
    focusBorder.Init(db);
    disabledBorder.Init(db);
}

void __cdecl Base::SetDefaults() { InitBorders(); }

void __cdecl Base::InitGraphics()
{
    InitBorders();
    Region::InitGraphics();
}

void Base::DefaultBorders()
{
    if (!focusBorder) focusBorder.InitDefault(normalBorder);
    if (!disabledBorder) disabledBorder.InitDefault(normalBorder);
}

void __cdecl Base::InitMissingGraphics()
{
    Region::InitMissingGraphics();
    const PString graphics = GetDefaultGraphics();
    if (graphics.Text()) {
        if (!normalBorder) normalBorder.InitDefault(GetDesktop()->database, WithSuffix(graphics, kNormalSuffix));
        if (!focusBorder) focusBorder.InitDefault(GetDesktop()->database, WithSuffix(graphics, kFocusSuffix));
        if (!disabledBorder) disabledBorder.InitDefault(GetDesktop()->database, WithSuffix(graphics, kDisabledSuffix));
    }
    DefaultBorders();
}

void Base::LoadBorders(const ResourceDatabase* db, const PString& prefix)
{
    normalBorder.Init(db, WithSuffix(prefix, kNormalSuffix));
    focusBorder.Init(db, WithSuffix(prefix, kFocusSuffix), false);
    disabledBorder.Init(db, WithSuffix(prefix, kDisabledSuffix), false);
    DefaultBorders();
}

void __cdecl Base::SetBorder(const PString& prefix) { LoadBorders(GetResourceDatabase(), prefix); }
void __cdecl Base::SetBorder(const ResourceDatabase& db, const PString& prefix) { LoadBorders(&db, prefix); }

void __cdecl Base::SetBorder(int state, const PString& prefix)
{
    const ResourceDatabase* db = GetResourceDatabase();
    if (state == 0) {
        normalBorder.Init(db, WithSuffix(prefix, kNormalSuffix));
    } else if (state == 1 || state == 2) {
        Border& border = state == 1 ? focusBorder : disabledBorder;
        border.Init(db, WithSuffix(prefix, kNormalSuffix), false);
        if (!border) border.InitDefault(normalBorder);
    } else {
        return;
    }
    SetDirty();
}

void __cdecl Base::PaintBackground(Bitmap& dest, const Rect& area, const Rect& clip)
{
    if (currentBorder) currentBorder->Render(dest, area, clip);
}

bool __cdecl Base::GetProperties(ConfigData& data, bool compact) const
{
    auto write = [&](const PString& key, const PString& value) {
        if (!compact || value.Text()) data(key) << value;
    };
    write(kNormal, normalBorder);
    write(kFocus, focusBorder);
    write(kDisabled, disabledBorder);
    return Region::GetProperties(data, compact);
}

bool __cdecl Base::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    auto read = [&](const PString& key, PString& value) {
        if (const ConfigData& item = data(key)) item >> value;
    };
    read(kNormal, normalBorder);
    read(kFocus, focusBorder);
    read(kDisabled, disabledBorder);
    return Region::SetProperties(data, tree);
}

Auxiliary::Auxiliary()
{
    flags &= ~(Visible | Events);
    if (const Desktop* ui = GetDesktop()) {
        w = ui->context->width;
        h = ui->context->height;
    }
}

void __cdecl Auxiliary::SetDefaults() { SetName(PString("Aux")); }
bool __cdecl Auxiliary::IsOpaque() const { return false; }

bool __cdecl Auxiliary::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    Region::SetProperties(data, tree);
    const DesktopContext* context = GetDesktop()->context;
    x = y = 0;
    w = context->width;
    h = context->height;
    return true;
}

void __cdecl Auxiliary::AddControl(Region* control)
{
    Add(control);
    if (!dynamic_cast<Menu*>(control) && !control->IsCanvas()) {
        control->InitDisplay();
        control->NewPos();
    }
}

void __cdecl Auxiliary::UnlinkControl(Region* control)
{
    if (!dynamic_cast<Menu*>(control) && control->IsCanvas()) control->DoneDisplay();
}

void __cdecl Auxiliary::SetVisible(bool visible)
{
    Region::SetVisible(visible);
    for (Region* child = Child(); child; child = child->Next()) {
        if (!dynamic_cast<Menu*>(child)) child->SetVisible(visible);
    }
}

void Auxiliary::SetClipping(const Rect& clip)
{
    for (Region* child = Child(); child; child = child->Next()) child->SetClipping(clip);
}

void Auxiliary::SetCanvasOffset(int dx, int dy)
{
    for (Region* child = Child(); child; child = child->Next()) child->SetCanvasOffset(dx, dy);
}

}  // namespace Jet::UI
