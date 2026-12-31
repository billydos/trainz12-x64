#include "RegionDisplay.h"
#include "Desktop.h"
#include "Dialog.h"
#include "Tree.h"
#include "../RectMath.h"

#include <jet/Render2DCore.h>
#include <cstring>

namespace Jet::UI {

namespace {

// OptimalRects owns the nodes. Canvas consumes the same links as a read-only RectList.
RectList Rectangles(const OptimalRects& rects)
{
    return RectList(reinterpret_cast<const RectList::Node*>(rects.First()));
}

void ClearRects(OptimalRects& rects)
{
    for (auto* node = Rectangles(rects).First(); node;) {
        auto* next = node->Next();
        Alloc::Delete(const_cast<RectList::Node*>(node));
        node = next;
    }
    rects = {};
}

}  // namespace

RegionDisplayManager* RegionDisplayManager::current = nullptr;

RegionDisplayManager::RegionDisplayManager(LayerGroup* layers) : group(layers)
{
    current = this;
}

RegionDisplayManager::~RegionDisplayManager()
{
    while (!displays.IsEmpty()) delete *displays.First();
    current = nullptr;
}

void RegionDisplayManager::Update(float dt)  // 0x6f40
{
    // Repaints and fades queued during this pass belong to the next frame.
    FastDynamicArray<RegionDisplay*> frame;
    frame.head = pending.head;
    pending.head = nullptr;
    for (auto it = frame.First(); it != frame.End(); ++it) (*it)->Update(dt);
}

RegionDisplay::RegionDisplay(Region* owner, int priority)
    : region(owner), position{owner->x, owner->y}, depth(priority), queued(false), visible(owner->IsVisible()),
      closing(false)
{
    Resize({owner->w, owner->h});
    RegionDisplayManager::current->displays.Add(this);
}

RegionDisplay::~RegionDisplay()
{
    delete layer;
    auto* manager = RegionDisplayManager::current;
    manager->displays.Remove(manager->displays.Find(this));
    manager->pending.Remove(manager->pending.Find(this));
    ClearRects(active);
    ClearRects(dirty);
}

void RegionDisplay::DoneDisplay()
{
    visible = false;
    closing = true;
    Queue();
}

void RegionDisplay::Resize(const Size& size)  // 0x22f80
{
    if (size.w > width || size.h > height) {
        Done();
        delete layer;
        layer = nullptr;
        Init({(size.w + 63) & ~63, (size.h + 63) & ~63}, 0, ARGB, nullptr, 0);
        CreateLayer();
    }
    Clear();
    ClearRects(active);
    if (size.w > 0 && size.h > 0) {
        const Rect area{0, 0, size.w, size.h};
        active.Invalidate(area);
        active.Process();
        SetDirty(area);
    }
}

void RegionDisplay::CreateLayer()  // 0x230a0
{
    auto* group = RegionDisplayManager::current->group;
    auto* dialog = region->GetDialog();
    if (dialog && depth == 0)
        layer = new Canvas(group, dialog->GetFile(), dialog->GetDepth(), true);
    else
        layer = new Canvas(group, PString("?"), depth, true);
    layer->Create({0, 0}, {0, 0, width, height});
    layer->SetOpacity(opacity);
    layer->SetVisible(visible);
    SetPos(position);
}

void RegionDisplay::Queue()
{
    if (!queued && RegionDisplayManager::current) {
        RegionDisplayManager::current->pending.Add(this);
        queued = true;
    }
}

void RegionDisplay::SetDirty(const Rect& rect)  // 0x23310
{
    Rect r = rect;
    if (r.x & 1) { --r.x; ++r.w; }
    if (r.y & 1) { --r.y; ++r.h; }
    r.w += r.w & 1;
    r.h += r.h & 1;
    dirty.Invalidate(r);
    Queue();
}

void RegionDisplay::Update(float dt)  // 0x233b0
{
    queued = false;
    if (!layer) {
        ClearRects(dirty);
        return;
    }
    dirty.Process();
    if (dirty.First() && !closing) {
        const Rect clip = Intersect({0, 0, region->w, region->h}, dirty.Combine());
        region->Paint(*this, {-region->x, -region->y}, clip);
        layer->Update(Rectangles(dirty), Rectangles(active), reinterpret_cast<unsigned long*>(data),
                      pitch / bytesPerPixel);
        ClearRects(dirty);
    }
    Fade(dt * 100.0f);
}

void RegionDisplay::Fade(float step)  // 0x23560
{
    const float target = visible ? targetOpacity : 0.0f;
    if (visible && target > opacity) {
        opacity = target > opacity + step ? opacity + step : target;
        layer->SetOpacity(opacity);
        if (target > opacity) Queue();
        return;
    }
    if (opacity > target) {
        opacity = opacity - step > target ? opacity - step : target;
        layer->SetOpacity(opacity);
    }
    if (opacity > target) {
        Queue();
    } else if (!visible) {
        layer->SetVisible(false);
        if (closing) delete this;
    }
}

void RegionDisplay::SetVisible(bool show)
{
    if (visible == show) return;
    visible = show;
    if (layer) layer->SetVisible(show);
    Queue();
}

void RegionDisplay::SetOpacity(float value)
{
    if (targetOpacity == value) return;
    targetOpacity = value;
    Queue();
}

void RegionDisplay::SetPos(const Point& pos)
{
    position = pos;
    if (layer) layer->SetPosition(position.x + offset.x, position.y + offset.y);
}

void RegionDisplay::SetOffset(int x, int y)
{
    offset = {x, y};
    SetPos(position);
}

void RegionDisplay::SetClipping(const Rect& rect)
{
    clipping = {rect.x + offset.x, rect.y + offset.y, rect.w, rect.h};
    if (layer) layer->SetClipping(clipping);
}

void RegionDisplay::BringToFront()
{
    if (!layer) return;
    if (Dialog* dialog = region->GetDialog()) layer->SetPriority(dialog->GetDepth());
    layer->BringToFront();
}

void __cdecl Region::InitGraphics()
{
    mask.Init(GetResourceDatabase());
    for (Region* child = Child(); child; child = child->Next()) child->InitGraphics();
}

void __cdecl Region::SetVisible(bool show)
{
    if (IsVisible() != show) {
        SetVisibleFlag(show);
        if (!canvas) SetRegionDirty();
    }
    if (canvas) canvas->SetVisible(show);
}

bool __cdecl Region::IsEditMode()
{
    Dialog* dialog = GetDialog();
    return dialog && dialog->IsEditMode();
}

void __cdecl Region::NewDialogAll()
{
    for (Region* child = Child(); child; child = child->Next()) {
        child->NewDialog();
        if (child->Child()) child->NewDialogAll();
    }
}

void __cdecl Region::SetEditHidden(bool) { flags2 &= ~EditHidden; }  // 0x40ce0 ignores the argument

const ResourceDatabase* __cdecl Region::GetResourceDatabase() const
{
    Dialog* dialog = GetDialog();
    const ResourceDatabase* db = dialog ? dialog->GetResourceDatabase() : nullptr;
    return db ? db : desktop->database;
}

PString __cdecl Region::GetTypeName() const
{
    const char* type = typeid(*this).name() + 6;  // skip MSVC's "class "
    if (const char* colon = std::strrchr(type, ':')) type = colon + 1;
    if (*type == 'U') ++type;
    PString result;
    result.node = PString::Cache()->CreateANSI(reinterpret_cast<const unsigned char*>(type), -1);
    return result;
}

void __cdecl Region::InitDisplay() { canvas = new RegionDisplay(this); }

void __cdecl Region::DoneDisplay()
{
    if (canvas) {
        canvas->DoneDisplay();
        canvas = nullptr;
    }
}

void __cdecl Region::NewPos()
{
    if (canvas) canvas->SetPos({x, y});
    for (Region* child = Child(); child; child = child->Next()) child->NewPos();
    OnPosChanged();
}

void __cdecl Region::BringToFront()
{
    // 0xe880 raises the dialog's immediate child, then reinserts the dialog by depth.
    Region* control = this;
    Region* root = Parent();
    if (root) {
        while (Region* ancestor = root->Parent()) {
            control = root;
            root = ancestor;
        }
        auto& tree = desktop->context->regions;
        tree.Unlink(control);
        tree.Add(control, root);
        tree.Unlink(root);
        desktop->AddDialog(static_cast<Dialog*>(root));
    }
    BringCanvasToFront();
}

void __cdecl Region::BringCanvasToFront()
{
    if (canvas) canvas->BringToFront();
    for (Region* child = Child(); child; child = child->Next()) child->BringCanvasToFront();
}

void __cdecl Region::SetCanvasVisible(bool show)
{
    if (canvas) canvas->SetVisible(show && IsVisible());
    for (Region* child = Child(); child; child = child->Next()) child->SetCanvasVisible(show);
}

void __cdecl Region::SetCanvasOpacity(float value)
{
    if (canvas) canvas->SetOpacity(value);
}

bool __cdecl Region::Init() { return true; }  // 0x411a0

void __cdecl Region::InitMissingGraphics()
{
    for (Region* child = Child(); child; child = child->Next()) child->InitMissingGraphics();
}

float __cdecl Region::GetCanvasOpacity() const { return canvas ? canvas->opacity : 0.0f; }

void __cdecl Region::SetClipping(const Rect& rect)
{
    if (canvas) canvas->SetClipping(rect);
}

Rect __cdecl Region::GetClipping() { return canvas ? canvas->clipping : Rect{-1, -1, -1, -1}; }

void __cdecl Region::SetCanvasOffset(int dx, int dy)
{
    if (canvas) canvas->SetOffset(dx, dy);
}

void __cdecl Region::SetViewPortSize(const Rect& rect)
{
    for (Region* child = Child(); child; child = child->Next()) child->SetViewPortSize(rect);
}

void __cdecl Region::OnPosChanged()
{
    for (Region* child = Child(); child; child = child->Next()) child->OnPosChanged();
}

}  // namespace Jet::UI
