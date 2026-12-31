#pragma once

#include <jet/Math.h>

namespace Jet {

inline Rect Translated(const Rect& r, const Point& offset)
{
    return {r.x + offset.x, r.y + offset.y, r.w, r.h};
}

// 0x1003cfff: only the earlier span's extent matters, even for zero-sized children.
inline bool Overlaps(const Rect& area, const Rect& child)
{
    return (area.x > child.x ? child.x + child.w > area.x : area.x + area.w > child.x) &&
           (area.y > child.y ? child.y + child.h > area.y : area.y + area.h > child.y);
}

// InterfaceResources 0x10001020, InterfaceSystem 0x100114c0.
inline Rect Intersect(const Rect& a, const Rect& b)
{
    const int rightA = a.x + a.w - 1, rightB = b.x + b.w - 1;
    const int bottomA = a.y + a.h - 1, bottomB = b.y + b.h - 1;
    Rect r;
    r.x = a.x > b.x ? a.x : b.x;
    r.y = a.y > b.y ? a.y : b.y;
    r.w = (rightA < rightB ? rightA : rightB) - r.x + 1;
    r.h = (bottomA < bottomB ? bottomA : bottomB) - r.y + 1;
    // A negative extent clears the opposite coordinate, as in KernelResources.
    if (r.h < 0) r.x = r.h = 0;
    if (r.w < 0) r.y = r.w = 0;
    return r;
}

}  // namespace Jet
