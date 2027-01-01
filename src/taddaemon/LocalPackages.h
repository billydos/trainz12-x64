#pragma once

#include "AssetIndex.h"
#include "InfoQueries.h"
#include "LocalConfig.h"

#include <filesystem>
#include <functional>

#include <map>
#include <optional>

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

        std::map<std::string, std::vector<KUID>> mounts;
        std::optional<InfoQueries> archive;
        size_t mounted = 0, checked = 0, next = 0;
        bool complete = true;
        bool CheckingMounted() const { return !mounts.empty(); }
        bool More() const { return CheckingMounted() || !pending.empty(); }
        float Progress() const
        {
            if (CheckingMounted()) return mounted ? 0.5f * float(checked) / float(mounted) : 0.f;
            const float fraction = total ? float(total - pending.size()) / float(total) : 0.f;
            return mounted ? 0.5f + 0.5f * fraction : fraction;
        }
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
    uint64_t Generation() const { return generation; }

private:
    std::filesystem::path root;
    AssetIndex& index;
    DependencyDatabase& dependencies;
    std::unordered_map<KUID, uint64_t, KUIDHash> stamps;
    LocalConfig diagnostics;
    struct PendingPackage;
    PendingPackage* pending = nullptr;
    bool running = false, changed = false, graphChanged = false, reordered = false, live = false;
    uint64_t generation = 0;

    bool Run(auto&& operation, RepairScan* scan = nullptr);
    bool Fail(const char* message);
    bool Publish(const std::filesystem::path& source, KUID* installed, bool keepEdit);
    bool Refresh(KUID id, bool local, bool original, const std::string& edit, bool force, bool publishing = false);
    bool Store(KUID id, AssetRecord record, std::span<const KUID> edges, std::span<const KUID> obsolete = {});
};

} // namespace Trainz
