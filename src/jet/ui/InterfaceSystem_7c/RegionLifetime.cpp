#include "Region.h"

namespace Jet::UI {

Desktop* Region::desktop = nullptr;

Region::Region()
    : Rect{}, id(0), canvas(nullptr),
      flags(Dirty | Visible | LeftClick | RightClick | Events | Editable), flags2(0)
{
    // The anchor is captured by ResetAnchor, not by construction.
}

Region::~Region()
{
    DoneDisplay();
}

}  // namespace Jet::UI
