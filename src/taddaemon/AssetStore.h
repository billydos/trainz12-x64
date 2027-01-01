#pragma once

#include "AssetIndex.h"
#include "DependencyDatabase.h"
#include "IndexReader.h"
#include "IndexWriter.h"
#include "LocalPackages.h"
#include "SaveScheduler.h"
#include "Transport.h"
#include <functional>

namespace Trainz {

// One owner per private profile. Stop readers before Close; check its result before exiting.
class AssetStore {
public:
    explicit AssetStore(std::filesystem::path privateRoot);
    bool Open(const std::filesystem::path& prebuilt, const std::function<void()>& beforeScan = {});
    bool Close();
    bool Tick(float now, bool busy = false);
    bool Flush();
    unsigned Dirty() { return scheduler.Dirty(); }
    unsigned TakeChanges() { return scheduler.TakeChanges(); }
    IndexSource Source() const { return source; }
    Listener& Endpoint() { return listener; }

    // Hold this lock across queries; never hold it across a worker join or network I/O.
    std::recursive_mutex& Mutex() { return scheduler.Mutex(); }
    std::timed_mutex& EditGate() { return snapshot.EditGate(); }
    // TrainzUtil requests a string setting even during compilation under the package lock.
    std::mutex& SettingsMutex() { return settingsMutex; }
    const AssetIndex& Index() const { return index; }
    AssetIndex& MutableIndex() { return index; }
    const std::filesystem::path& Root() const { return root; }
    const std::filesystem::path& GameRoot() const { return gameRoot; }
    bool PrivatePath(std::string_view input, std::filesystem::path& result) const;
    bool SetKUID(std::string_view section, std::string_view key, KUID id);
    std::filesystem::path Directory(KUID id) const { return packages.Directory(id); }
    uint64_t PackageGeneration() const { return packages.Generation(); }
    uint64_t ValidationRevision() const { return validationRevision; }
    bool MarkDirty(unsigned mask);
    bool MarkTablesDirty(unsigned noticeMask = 0);
    bool MarkRowDirty(const AssetRecord& row, unsigned mask);
    bool RepairStep(LocalPackages::RepairScan& scan, int level, unsigned batch = 32);
    bool FinishRepair(int level, bool success);
    void Touch();
    bool Update(unsigned command, TStream& input, TStream& output);

    bool Repair(unsigned level);
    bool Install(const std::filesystem::path& directory, KUID& id);
    bool ImportCdp(const std::function<bool()>& operation);
    bool InstallPackage(const std::filesystem::path& staged, const std::filesystem::path& target,
                        std::span<const KUID> ids);
    bool Edit(KUID id, std::filesystem::path& directory);
    bool AdoptEdit(KUID id, const std::string& edit);
    bool Commit(KUID id, bool keepEdit = false);
    bool Revert(KUID id);
    bool Remove(KUID id);
    bool Invalidate(KUID id);
    const LocalConfig& Diagnostics() const { return packages.Diagnostics(); }

private:
    bool Rotate();
    bool WriteTemp();
    bool Publish();
    bool ClearPackageMarker();
    bool UpdatePackages(auto&& operation);
    bool SetSetting(unsigned command, TStream& input);
    bool OpenSql(const std::filesystem::path& prebuilt, bool& rebuild);

    std::mutex settingsMutex;
    const std::filesystem::path root, primary, temp, backup, marker;
    std::filesystem::path gameRoot;
    AssetIndex index;
    DependencyDatabase database;
    LocalPackages packages;
    Listener listener;
    IndexSource source = IndexSource::None;
    std::atomic<float> clock{0};
    bool active = false;
    bool havePrimary = false;
    bool packagePending = false;
    uint64_t capturedGeneration = 0;
    uint64_t validationRevision = 1;
    IndexSnapshot snapshot;
    SaveScheduler scheduler;
};

} // namespace Trainz
