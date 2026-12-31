#include "Region.h"

#include "Desktop.h"
#include "Dialog.h"
#include "Tab.h"
#include "Tree.h"
#include "../RectMath.h"

namespace Jet::UI {

void __cdecl Region::Add(Region* child, DLTree<Region>* tree)
{
    child->id = GetUniqueId();
    (tree ? *tree : desktop->context->regions).Add(child, this);
}

void __cdecl Region::Add(Region* child) { Add(child, nullptr); }

void __cdecl Region::InsertAfter(Region* child, Region* sibling)
{
    child->id = GetUniqueId();
    desktop->context->regions.InsertAfter(child, sibling);
}

void __cdecl Region::InsertBefore(Region* child, Region* sibling)
{
    child->id = GetUniqueId();
    desktop->context->regions.InsertBefore(child, sibling);
}

void __cdecl Region::AddExisting(Region* child, DLTree<Region>* tree)
{
    Region* sibling = FirstChild();
    while (sibling && child->id > sibling->id) sibling = sibling->Next();
    DLTree<Region>& target = tree ? *tree : desktop->context->regions;
    if (sibling) target.InsertBefore(child, sibling);
    else target.Add(child, this);
}

void __cdecl Region::Del(Region* child, DLTree<Region>* tree)
{
    (tree ? *tree : desktop->context->regions).Unlink(child);
    child->id = 0;
}

void __cdecl Region::Del(Region* child) { Del(child, nullptr); }

void __cdecl Region::Push(Region* child, DLTree<Region>* tree)
{
    child->id = GetUniqueId();
    (tree ? *tree : desktop->context->regions).Push(child, this);
}

void __cdecl Region::Push(Region* child) { Push(child, nullptr); }

void __cdecl Region::AddRoot()
{
    id = GetUniqueId();
    desktop->context->regions.Add(this);
}

void __cdecl Region::Terminate()
{
    flags |= Deleted;
    desktop->flags |= 2;
    if (!canvas) SetVisible(false);
}

Region* __cdecl Region::FindChild(const PString& target, bool recursive)
{
    if (!target.Length()) return nullptr;
    Region* end = Next();
    for (Region* r = FirstChild(); r && r != end; r = recursive ? r->Walk() : r->Next())
        if (r->name == target) return r;
    if (recursive) {
        PString message;
        message.Setf("Child '%s' not found!", target.Text());
        desktop->DisplayMessage(message);
    }
    return nullptr;
}

Region* __cdecl Region::FindChild(unsigned long target)
{
    for (Region* child = FirstChild(); child; child = child->Next())
        if (child->id == target) return child;
    return nullptr;
}

bool __cdecl Region::IsChildOf(Region* ancestor) const
{
    if (!ancestor) return false;
    for (Region* r = Parent(); r; r = r->Parent())
        if (r == ancestor) return true;
    return false;
}

Region* __cdecl Region::FindRegionAt(const Point& point, const Rect& origin, const Rect& clip, unsigned long filter)
{
    for (Region* r = this; r; r = r->Prev()) {
        if (!(r->flags & Visible) || (r->flags & (Deleted | Dragging)) || (r->flags2 & Shadow)) continue;
        Rect bounds{origin.x + r->x, origin.y + r->y, r->w, r->h};
        const Rect visible = Intersect(bounds, clip);
        if (visible.w <= 0 || visible.h <= 0 || point.x < visible.x || point.x > visible.x + visible.w - 1 ||
            point.y < visible.y || point.y > visible.y + visible.h - 1) continue;

        if (r->flags & Masked) {
            const Point pos = r->GetAbsPos();
            const Point pixel{point.x - pos.x, point.y - pos.y};
            const Size size = r->mask.GetSize();
            if (pixel.x >= size.w || pixel.y >= size.h || !(r->mask.GetPixel(pixel) & 0xffffff)) continue;
        }
        if (r->Child()) {
            const Point offset = r->GetPosOffs();
            bounds.x += offset.x;
            bounds.y += offset.y;
            if (Region* hit = r->LastChild()->FindRegionAt(point, bounds, visible, filter)) return hit;
        }
        if ((filter & 1) && !(r->flags & Events)) continue;
        if ((filter & 2) && !(r->flags & Droppable)) continue;
        if (!r->IsClassType(typeid(Tab))) return r;
    }
    return nullptr;
}

Region* __cdecl Region::WalkNext() const
{
    Region* r = DLTree<Region>::FromNode(DLTreeNode::WalkNext());
    while (r != this && r->IsDeleted()) r = r->WalkNext();
    return r;
}

Region* __cdecl Region::WalkPrev() const
{
    Region* r = DLTree<Region>::FromNode(DLTreeNode::WalkPrev());
    while (r != this && r->IsDeleted()) r = r->WalkPrev();
    return r;
}

Region* __cdecl Region::GetMainControl()
{
    Region* r = this;
    while ((r->flags & SubControl) && r->parent) r = r->Parent();
    return r;
}

Region* __cdecl Region::GetDraggable()
{
    Region* r = this;
    while ((r->flags & (Draggable | SubControl)) != Draggable && r->parent) r = r->Parent();
    return r;
}

void __cdecl Region::Unlink() { desktop->context->regions.Unlink(this); }

void __cdecl Region::AddControl(Region* child)
{
    const Point pos = GetAbsPos();
    child->x -= pos.x;
    child->y -= pos.y;
    Add(child);
}

Region* __cdecl Region::GetControl(const PString& target) const
{
    Region* end = Next();
    for (Region* r = Walk(); r && r != end; r = r->Walk())
        if (!(r->flags & SubControl) && r->name.Text() && r->name == target) return r;
    return nullptr;
}

Dialog* __cdecl Region::GetDialog() const
{
    Region* root = Parent();
    while (root && root->parent) root = root->Parent();
    return static_cast<Dialog*>(root);
}

void __cdecl Region::ReassignChildIds() const
{
    unsigned long nextId = 1;
    for (Region* child = FirstChild(); child; child = child->Next()) child->id = nextId++;
}

}  // namespace Jet::UI
