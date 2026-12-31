#pragma once

#include "AssetIndex.h"
#include "DependencyDatabase.h"
#include "IndexReader.h"
#include "LocalPackages.h"
#include "SaveScheduler.h"
#include "Transport.h"

namespace Trainz {

// One owner per private profile. Stop readers before Close; check its result before exiting.
class AssetStore {
public:
    explicit AssetStore(std::filesystem::path privateRoot);
    bool Open(const std::filesystem::path& prebuilt);
    bool Close();
    bool Tick(float now, bool busy = false);
    bool Flush();
    unsigned Dirty() { return scheduler.Dirty(); }
    unsigned TakeChanges() { return scheduler.TakeChanges(); }
    IndexSource Source() const { return source; }
    Listener& Endpoint() { return listener; }

    // Hold this lock across queries; never hold it across a worker join or network I/O.
    std::recursive_mutex& Mutex() { return scheduler.Mutex(); }
    const AssetIndex& Index() const { return index; }
    void Touch();
    bool Update(unsigned command, TStream& input, TStream& output);

    bool Repair(unsigned level);
    bool Install(const std::filesystem::path& directory, KUID& id);
    bool Edit(KUID id, std::filesystem::path& directory);
    bool Commit(KUID id);
    bool Revert(KUID id);
    bool Remove(KUID id);
    bool Invalidate(KUID id);
    const LocalConfig& Diagnostics() const { return packages.Diagnostics(); }

private:
    bool Rotate();
    bool WriteTemp();
    bool Publish();
    bool PackageResult(bool success);
    bool SetSetting(unsigned command, TStream& input);
    bool OpenSql(const std::filesystem::path& prebuilt, bool& rebuild);

    const std::filesystem::path root, primary, temp, backup;
    AssetIndex index;
    DependencyDatabase database;
    LocalPackages packages;
    Listener listener;
    IndexSource source = IndexSource::None;
    std::atomic<float> clock{0};
    bool active = false;
    bool havePrimary = false;
    SaveScheduler scheduler;
};

} // namespace Trainz
