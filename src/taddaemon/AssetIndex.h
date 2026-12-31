#pragma once

#include "KUID.h"

#include <map>
#include <string>
#include <unordered_map>
#include <utility>

namespace Trainz {

// Read-only during dispatch. A record's linked KUID (+18) is not the record key.
struct AssetIndex {
    std::unordered_map<KUID, KUID, KUIDHash> links;
    std::unordered_map<KUID, KUID, KUIDHash> mappings;
    std::map<std::pair<std::string, std::string>, std::string> settings;

    KUID ResolveRecordKUID(const KUID& id) const;
};

}  // namespace Trainz
