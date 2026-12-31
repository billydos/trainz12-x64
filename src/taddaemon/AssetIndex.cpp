#include "AssetIndex.h"

namespace Trainz {

KUID AssetIndex::ResolveRecordKUID(const KUID& id) const
{
    // 4B6DD0 / 456EB0: one mapping only. A missing or invalid mapping keeps the link.
    constexpr KUID invalid{-1, -1, 127};
    const auto record = links.find(id);
    if (record == links.end() || record->second == invalid) return invalid;
    const auto target = mappings.find(record->second);
    return target == mappings.end() || target->second == invalid ? record->second : target->second;
}

}  // namespace Trainz
