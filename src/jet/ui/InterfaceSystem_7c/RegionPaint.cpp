#include "Region.h"
#include "Base.h"
#include "Desktop.h"
#include "RegionDisplay.h"
#include "../RectMath.h"

#include <typeinfo>

namespace Jet::UI {

void __cdecl Region::PaintChildren(Bitmap& bitmap, const Point& offset, const Rect& clip)
{
    const Rect area = Translated(*this, offset);
    const Rect clipped = Intersect(area, clip);
    if (clipped.w <= 0 || clipped.h <= 0) return;

    const Point origin{area.x, area.y};
    for (Region* child = Child(); child; child = child->Next()) {
        if (!child->IsVisible()) continue;
        const Rect bounds = Translated(*child, origin);
        if ((child->IsDirty() && Overlaps(area, bounds)) || Overlaps(clipped, bounds))
            child->Paint(bitmap, origin, clipped);
    }
}

void __cdecl Region::PaintDirtyChildren(Bitmap& bitmap, const Point& offset, const Rect& clip)
{
    const Rect area = Translated(*this, offset);
    const Point origin{area.x, area.y};
    const Rect clipped = Intersect(clip, area);
    for (Region* child = Child(); child; child = child->Next()) {
        if (!child->IsDirty()) child->PaintDirtyChildren(bitmap, origin, clipped);
        else if (child->IsVisible()) child->Paint(bitmap, origin, clipped);
    }
}

void __cdecl Region::Paint(Bitmap& bitmap, const Point& offset, const Rect& clip)
{
    const Rect area = Translated(*this, offset);
    const Rect clipped = Intersect(area, clip);
    PaintBackground(bitmap, area, clipped);
    if (!IsBusy()) {
        PaintThis(bitmap, area, clipped);
        if (Child()) PaintChildren(bitmap, offset, clipped);
    }
    PaintFinal(bitmap, area, clipped);
    SetDrawn(true);
    SetRegionClean();
}

const Point __cdecl Region::GetAbsPos() const
{
    Region* p = Parent();
    if (!p) return {x, y};
    const Point offset = p->GetPosOffs();
    const Point origin = p->GetAbsPos();
    return {x + offset.x + origin.x, y + offset.y + origin.y};
}

const Rect Region::GetAbsParentRect() const
{
    if (Region* p = Parent()) return p->GetAbsRect();
    return {0, 0, desktop->context->width, desktop->context->height};
}

void __cdecl Region::SetRegionDirty() { SetDirty(GetAbsRect()); }

void __cdecl Region::SetDirty(const Rect& rect)
{
    Rect dirty = rect, bounds, clip;
    // Walk back down from the nearest canvas. Each parent clips its descendants, not itself.
    auto descend = [&](auto& visit, Region* node) -> Region* {
        if (node->canvas) {
            bounds = clip = *node;
            return node;
        }
        Region* p = node->Parent();
        if (!p) return nullptr;
        Region* root = visit(visit, p);
        if (!root) return nullptr;
        clip = Intersect(bounds, clip);
        dirty = Intersect(clip, dirty);
        if (dirty.w <= 0 || dirty.h <= 0) return nullptr;
        const Point pos{node->x, node->y};
        const Point offset = p->GetPosOffs();
        bounds = {bounds.x + pos.x + offset.x, bounds.y + pos.y + offset.y, node->w, node->h};
        return root;
    };
    if (Region* root = descend(descend, this)) {
        dirty.x -= root->x;
        dirty.y -= root->y;
        root->canvas->SetDirty(dirty);
    }
}

void __cdecl Region::SetChildrenDirty()
{
    for (Region* child = Child(); child; child = child->Next()) {
        if (typeid(*child) != typeid(Auxiliary)) child->SetDirty();
    }
}

}  // namespace Jet::UI
