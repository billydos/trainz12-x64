#include "DND.h"

#include "Desktop.h"
#include "Dialog.h"
#include "RegionDisplay.h"
#include "RegionSelect.h"

#include <jet/Render2DCore.h>

namespace Jet::UI {

namespace {

bool HasSelectedParent(Region* control)
{
    for (Region* parent = control->Parent(); parent; parent = parent->Parent())
        if (parent->IsSelected()) return true;
    return false;
}

void UnlinkControl(Region* control)
{
    if (Region* parent = control->Parent()) parent->UnlinkControl(control);
    control->Unlink();
}

}  // namespace

DNDPack::DNDPack() = default;
DNDPack::DNDPack(const DNDPack&) = default;
DNDPack& DNDPack::operator=(const DNDPack&) = default;
DNDPack::~DNDPack() = default;

// The base pack supplies inert hooks (0x8c00, 0xa840) and never requests cancellation.
void DNDPack::Moved(const Point&) {}
bool DNDPack::DoAbort() { return false; }
void DNDPack::Abort() {}
void DNDPack::SetValid(bool) {}
void DNDPack::NewDialog(Dialog*) {}

DNDControlsPack::Node::Node(Region* region, bool terminate)
    : control(region), position{region->x, region->y}, parent(region->Parent()),
      terminateOnAbort(terminate), hadCanvas(region->IsCanvas())
{
    if (!hadCanvas) control->InitDisplay();
    control->SetCanvasOpacity(0.5f);
}

DNDControlsPack::Node::~Node()
{
    if (!control->IsSubControl()) {
        control->Unlink();
        control->SetDirty();
    }
    control->SetCanvasOpacity(1.0f);
    if (!hadCanvas) control->DoneDisplay();
    control->SetDragging(false);
    if (control->IsDeleted()) Desktop::ReleaseTree(control);
}

DNDControlsPack::DNDControlsPack() = default;

// Copies own the chunk ring, not duplicate nodes. Only Detach and Abort destroy nodes.
DNDControlsPack::DNDControlsPack(const DNDControlsPack& other) : DNDPack(other)
{
    nodes.AppendChunks(other.nodes);
}

DNDControlsPack& DNDControlsPack::operator=(const DNDControlsPack& other)
{
    nodes.RemoveAll();
    nodes.AppendChunks(other.nodes);
    return *this;
}

DNDControlsPack::~DNDControlsPack() = default;

DNDControlsPack::DNDControlsPack(Region* control, bool terminate)
{
    // The single-control constructor keeps the existing parent and local coordinates.
    control->ResetAnchor();
    control->SetDragging(true);
    nodes.Add(new Node(control, terminate));
}

DNDControlsPack::DNDControlsPack(const DLList<SelectBase>& selection, bool terminate)
{
    for (auto* item = selection.First(); item; item = selection.Next(item)) {
        if (item->type != 1) continue;
        Region* control = static_cast<RegionSelect*>(item)->GetRegion();
        // Unlike a direct AddToPack, a selection filters subcontrols by ancestry too.
        if (control->IsSubControl() && HasSelectedParent(control)) continue;
        AddToPack(control, terminate);
    }
}

void DNDControlsPack::AddToPack(Region* control, bool terminate)
{
    if (control->IsSubControl()) {
        if (!control->IsSubMovable()) return;
    } else {
        if (HasSelectedParent(control)) return;
        const Point pos = control->GetAbsPos();
        UnlinkControl(control);
        control->AddRoot();
        control->x = pos.x;
        control->y = pos.y;
    }
    nodes.Add(new Node(control, terminate));
    control->SetDragging(true);
    control->ResetAnchor();
}

DNDControlsPack::Iterator DNDControlsPack::First() { return nodes.First(); }
DNDControlsPack::Iterator DNDControlsPack::End() { return nodes.End(); }
DNDControlsPack::Iterator DNDControlsPack::Remove(Iterator& it) { return nodes.Remove(it); }

void DNDControlsPack::Moved(const Point& delta)
{
    for (auto it = First(); it != End(); ++it) (*it)->control->MoveDelta(delta);
}

void DNDControlsPack::NewDialog(Dialog* dialog)
{
    for (auto it = First(); it != End(); ++it) {
        Region* control = (*it)->control;
        if (control->IsSubControl()) continue;
        control->Unlink();
        if (dialog) {
            dialog->Add(control);
            control->NewDialog();
        } else {
            control->AddRoot();
        }
    }
}

void DNDControlsPack::Abort()
{
    for (auto it = First(); it != End(); ++it) {
        Node* node = *it;
        Region* control = node->control;
        control->SetDragging(false);
        if (node->terminateOnAbort) control->Terminate();
        else if (control->IsSubControl()) control->MoveTo(node->position);
        else control->MoveToAbs(node->position);
    }
    // Finish restoring the entire selection before unlinking any of its controls.
    for (auto it = First(); it != End(); ++it) delete *it;
    nodes.RemoveAll();
}

Region* DNDControlsPack::Detach()
{
    while (!nodes.IsEmpty()) {
        auto it = First();
        Region* control = (*it)->control;
        delete *it;
        const bool subControl = control->IsSubControl();
        Remove(it);
        if (!subControl) return control;
    }
    return nullptr;
}

int DNDShadowControlPack::defaultDepth = 20000;

void __cdecl DNDShadowControlPack::SetDefaultDepth(int depth) { defaultDepth = depth; }

DNDShadowControlPack::DNDShadowControlPack(Region* region)
    : control(region), offset{}, origin(region->GetAbsPos())
{
    shadow = new RegionDisplay(region, defaultDepth);
    shadow->SetOpacity(0.5f);
}

// The display manager owns the shared shadow and retires it after the fade.
DNDShadowControlPack::DNDShadowControlPack(const DNDShadowControlPack&) = default;
DNDShadowControlPack& DNDShadowControlPack::operator=(const DNDShadowControlPack&) = default;
DNDShadowControlPack::~DNDShadowControlPack() { shadow->DoneDisplay(); }

const Region* DNDShadowControlPack::GetControl() const { return control; }

void DNDShadowControlPack::Moved(const Point& delta)
{
    shadow->SetPos({origin.x + delta.x, origin.y + delta.y});
}

void DNDShadowControlPack::SetValid(bool valid)
{
    const float tint = valid ? 1.0f : 0.5f;
    shadow->layer->SetColor(1.0f, tint, tint);
}

Region* DNDShadowControlPack::Detach()
{
    Region* region = control;
    UnlinkControl(region);
    control = nullptr;
    return region;
}

}  // namespace Jet::UI
