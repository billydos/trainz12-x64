#include "Region.h"

#include <jet/Config.h>

namespace Jet::UI {

Region* __cdecl Region::Clone() const
{
    ConfigData data(GetTypeName());
    GetProperties(data, true);
    Region* copy = CreateInstance(data, false);
    if (!copy) return nullptr;

    // Retail requires an attached source and temporarily parents the copy at the top level.
    Region* root = nullptr;
    for (Region* ancestor = Parent(); ancestor; ancestor = ancestor->Parent()) root = ancestor;
    root->Add(copy);
    copy->InitGraphics();
    copy->InitMissingGraphics();
    copy->InitAll();
    copy->Unlink();
    return copy;
}

unsigned long __cdecl Region::GetUniqueId()
{
    unsigned long highest = 0;
    for (Region* child = FirstChild(); child; child = child->Next())
        if (child->id > highest) highest = child->id;
    return highest + 1;
}

void __cdecl Region::Dump(Console& console) const
{
    static const PString onGotFocus("OnGotFocus"), onLostFocus("OnLostFocus");
    const PString type = GetTypeName();
    console.Printf("%s\n - Rect(%d,%d,%d,%d)%s\n", type.Text() ? type.Text() : "(Unknown)",
                   x, y, w, h, IsDisabled() ? " Disabled" : "");
    if (toolTip.Length()) console.Printf(" - ToolTip:%s\n", toolTip.Text());
    DumpCallback(console, onGotFocus, gotFocus);
    DumpCallback(console, onLostFocus, lostFocus);
}

}  // namespace Jet::UI
