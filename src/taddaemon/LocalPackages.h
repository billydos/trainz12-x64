#pragma once

#include "AssetIndex.h"
#include "LocalConfig.h"

#include <filesystem>
#include <functional>

#include <map>

namespace Trainz {
std::string PackageLeaf(KUID id);
std::filesystem::path InstalledPackageDirectory(const std::filesystem::path& root, KUID id);

// The caller owns an isolated UserData directory and serializes edits with index readers.
class LocalPackages {
public:
    LocalPackages(std::filesystem::path privateRoot, AssetIndex& index, DependencyDatabase& dependencies);

    bool Scan(bool force = false);
    struct RepairScan {
        struct Folders { bool local = false, original = false; std::string edit; };
        std::map<KUID, Folders, KUIDLess> pending;
        size_t total = 0;
        uint64_t generation = 0;
        bool reordered = false, invalidated = false;
    };
    bool Step(RepairScan& scan, bool force, unsigned batch = 32);
    bool Install(const std::filesystem::path& directory, KUID& installed);
    bool ImportCdp(const std::function<bool()>& operation);
    bool InstallPackage(const std::filesystem::path& staged, const std::filesystem::path& target,
                        std::span<const KUID> ids);
    bool Edit(KUID id, std::filesystem::path& directory);
    bool AdoptEdit(KUID id, const std::string& edit);
    bool Commit(KUID id, bool keepEdit = false);
    bool Revert(KUID id);
    bool Remove(KUID id);
    bool Invalidate(KUID id);

    std::filesystem::path Directory(KUID id) const;
    const LocalConfig& Diagnostics() const { return diagnostics; }
    bool Changed() const { return changed && !running; }

private:
    std::filesystem::path root;
    AssetIndex& index;
    DependencyDatabase& dependencies;
    std::unordered_map<KUID, uint64_t, KUIDHash> stamps;
    LocalConfig diagnostics;
    struct PendingPackage;
    PendingPackage* pending = nullptr;
    bool running = false, changed = false, reordered = false, live = false;
    uint64_t generation = 0;

    bool Run(auto&& operation, RepairScan* scan = nullptr);
    bool Fail(const char* message);
    bool Publish(const std::filesystem::path& source, KUID* installed, bool keepEdit);
    bool Refresh(KUID id, bool local, bool original, const std::string& edit, bool force, bool publishing = false);
    bool Store(KUID id, AssetRecord record, std::span<const KUID> edges);
};

} // namespace Trainz
