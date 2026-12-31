#include "Region.h"

#include <jet/Config.h>

namespace Jet::UI {
namespace {

const PString kId("Id"), kRegion("Region"), kRelative("Relative"), kOffset("Offset"), kNode("Node");
const PString kToolTip("ToolTip"), kMask("Mask"), kName("Name"), kDefaultGraphics("DefaultGraphics");
const PString kFlags("RegionFlags"), kFlagsEx("RegionFlagsEx");
const PString kFixed[] = {PString("FixedX"), PString("FixedY"), PString("FixedW"), PString("FixedH")};
const PString kSet[] = {PString("SetX"), PString("SetY"), PString("SetW"), PString("SetH")};

// Persisted names in bit order. In particular, the move-events bit is stored as "Bool".
const PString kFlagNames[] = {
    PString("Dirty"), PString("Sticky"), PString("Repeatleft"), PString("Fastleft"),
    PString("Repeatright"), PString("Fastright"), PString("Keyfocus"), PString("Focus"),
    PString("Bool"), PString("Deltaevents"), PString("Visible"), PString("Leftclick"),
    PString("Rightclick"), PString("Tabstop"), PString("Events"), PString("Isselected"),
    PString("Isdeleted"), PString("Masked"), PString("Disabled"), PString("Sub"),
    PString("Draggable"), PString("Droppable"), PString("Dragging"), PString("Editable"),
    PString("Hilited"), PString("Listnode"), PString("Listnodeopen"), PString("Listselected"),
    PString("Transparent"), PString("Submovable"), PString("Subremovable"), PString("Stippled")
};
const PString kExtraNames[] = {
    PString("Drawn"), PString("Busy"), PString("Edithidden"), PString("Newsizelock"),
    PString("Shadow"), PString("NoKeyFocus")
};

template <size_t N>
void WriteBits(ConfigData& data, const PString (&names)[N], unsigned bits)
{
    for (const PString& key : names) {
        data(key) << ((bits & 1) != 0);
        bits >>= 1;
    }
}

template <size_t N>
unsigned ReadBits(const ConfigData& data, const PString (&names)[N], unsigned bits)
{
    unsigned bit = 1;
    for (const PString& key : names) {
        bool value = (bits & bit) != 0;
        data(key) >> value;
        bits = value ? bits | bit : bits & ~bit;
        bit <<= 1;
    }
    return bits;
}

}  // namespace

Region::Relative::Relative() : offsets{}, active(0)
{
    fixed &= 0xf0;
}

Region::Relative::Relative(const Relative& other)
    : offsets(other.offsets), fixed(other.fixed), active(other.active) {}

Region::Relative& Region::Relative::operator=(const Relative& other)
{
    offsets = other.offsets;
    fixed = other.fixed;
    active = other.active;
    return *this;
}

bool __cdecl Region::Relative::GetProperties(ConfigData& data, bool) const
{
    data(kOffset) << offsets;
    WriteBits(data, kFixed, fixed);
    WriteBits(data, kSet, active);
    return true;
}

bool __cdecl Region::Relative::SetProperties(const ConfigData& data, DLTree<Region>*)
{
    data(kOffset) >> offsets;
    fixed = static_cast<unsigned char>(ReadBits(data, kFixed, fixed));
    active = ReadBits(data, kSet, active);
    return true;
}

bool __cdecl Region::GetProperties(ConfigData& data, bool all) const
{
    data << GetTypeName();
    data(kId) << static_cast<unsigned>(id);
    data(kRegion) << static_cast<const Rect&>(*this);
    relative.GetProperties(data(kRelative), all);
    if (!all || toolTip.Text()) data(kToolTip) << toolTip;
    if (!all || mask.GetName().Text()) data(kMask) << mask.GetName();
    if (!all || name.Text()) data(kName) << name;
    ConfigData& packed = data(kFlags);
    packed << static_cast<unsigned long>(flags);
    packed(kFlagsEx) << static_cast<unsigned long>(flags2);
    WriteBits(packed, kFlagNames, flags);
    WriteBits(packed, kExtraNames, flags2);
    data(kDefaultGraphics) << defaultGraphics;
    for (Region* child = FirstChild(); child; child = child->Next()) {
        if (all || (child->flags & SubControl)) child->GetProperties(data(kNode), all);
    }
    return true;
}

bool __cdecl Region::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    unsigned savedId = id;
    data(kId) >> savedId;
    id = savedId;
    data(kRegion) >> static_cast<Rect&>(*this);
    data(kToolTip) >> toolTip;
    PString& maskName = mask;
    data(kMask) >> maskName;
    data(kDefaultGraphics) >> defaultGraphics;
    relative.SetProperties(data(kRelative), tree);
    data(kName) >> name;

    // Named properties override the packed words; transient state is never restored.
    const ConfigData& packed = data(kFlags);
    packed >> flags;
    packed(kFlagsEx) >> flags2;
    flags = ReadBits(packed, kFlagNames, flags);
    flags2 = ReadBits(packed, kExtraNames, flags2);
    flags &= ~(KeyFocus | Focus | Selected | Masked | Hilited);
    flags |= Dirty;
    if (maskName.Length()) flags |= Masked;

    for (int i = 0; ; ++i) {
        const ConfigData& node = data(kNode, i);
        if (&node == &ConfigData::unknownItem) return true;
        unsigned long childId = 0;
        node(kId) >> childId;
        Region* child = FindChild(childId);
        if (!child) {
            PString type;
            node >> type;
            child = CreateInstance(type);
            if (!child) return false;
            child->id = childId ? childId : GetUniqueId();
            AddExisting(child, tree);
        }
        child->SetProperties(node, tree);
    }
}

void __cdecl Region::RefreshConfig()
{
    InitGraphics();
    InitMissingGraphics();
    InitAll();
    const Point pos = GetAbsPos();
    SetDirty(Rect{pos.x, pos.y, w, h});
}

}  // namespace Jet::UI
