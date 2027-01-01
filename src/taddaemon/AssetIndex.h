#pragma once

#include "AssetRecord.h"
#include "IndexTables.h"

#include <map>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>

namespace Trainz {

class DependencyDatabase;

// Populate records in file order, then Rebuild before sharing this snapshot with readers.
struct AssetIndex {
    AssetIndex() = default;
    AssetIndex(AssetIndex&&) = default;
    AssetIndex& operator=(AssetIndex&&) = default;

    std::vector<AssetRecord> records;
    std::vector<const AssetRecord*> displayOrder;
    std::unordered_map<KUID, KUID, KUIDHash> mappings, secondaryMappings;
    std::unordered_multimap<KUID, KUID, KUIDHash> aliases;
    std::unordered_set<KUID, KUIDHash> listed;
    std::map<std::pair<std::string, std::string>, std::string> settings;
    IndexTables tables;
    std::unordered_map<unsigned, size_t> byAuthor;
    const DependencyDatabase* dependencies = nullptr;
    int generatorAuthor = -2;

    void Rebuild();
    void RefreshDisplayOrder();
    // Returns whether the final display permutation needs refreshing.
    bool StorePackage(AssetRecord&& row, bool keepDisplaySorted, std::span<const KUID> obsolete = {});
    bool MapVersion(KUID from, KUID to);  // Returns whether secondary resolution changed.
    void RemoveVersion(KUID id);
    void RefreshGenerator();
    const AssetRecord* Find(const KUID& id) const;
    std::span<const size_t> Versions(const KUID& id) const;

    KUID ResolveRecordKUID(const KUID& id) const;

private:
    std::vector<size_t> byId;
    decltype(aliases) localAliases;
    void AddVersion(KUID id, std::span<const KUID> obsolete = {});
    void InvalidateObsolete(KUID id);
};

}  // namespace Trainz
