#pragma once

#include "AssetIndex.h"
#include "LocalConfig.h"

#include <filesystem>

namespace Trainz {

// The caller owns an isolated UserData directory and serializes edits with index readers.
class LocalPackages {
public:
    LocalPackages(std::filesystem::path privateRoot, AssetIndex& index, DependencyDatabase& dependencies);

    bool Scan(bool force = false);
    bool Install(const std::filesystem::path& directory, KUID& installed);
    bool Edit(KUID id, std::filesystem::path& directory);
    bool Commit(KUID id);
    bool Revert(KUID id);
    bool Remove(KUID id);
    bool Invalidate(KUID id);

    std::filesystem::path Directory(KUID id) const;
    const LocalConfig& Diagnostics() const { return diagnostics; }
    bool Changed() const { return changed; }

private:
    std::filesystem::path root;
    AssetIndex& index;
    DependencyDatabase& dependencies;
    std::unordered_map<KUID, uint64_t, KUIDHash> stamps;
    LocalConfig diagnostics;
    bool changed = false;

    bool Run(auto operation);
    bool Fail(const char* message);
    bool Publish(const std::filesystem::path& source, KUID* installed);
    bool Refresh(KUID id, bool local, bool original, const std::string& edit, bool force);
    bool Store(KUID id, AssetRecord record, std::span<const KUID> edges);
};

} // namespace Trainz
