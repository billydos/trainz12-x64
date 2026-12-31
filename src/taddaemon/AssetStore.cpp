#include "AssetStore.h"
#include "IndexWriter.h"

#include <windows.h>
#include <algorithm>

namespace Trainz {
namespace fs = std::filesystem;
namespace {

bool PlainDirectory(const fs::path& path)
{
    const auto flags = GetFileAttributesW(path.c_str());
    return flags != INVALID_FILE_ATTRIBUTES && (flags & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == FILE_ATTRIBUTE_DIRECTORY;
}

// The caller owns an isolated, quiescent profile. Never follow junctions or update a shared inode.
bool PrivateFile(const fs::path& path)
{
    const auto flags = GetFileAttributesW(path.c_str());
    if (flags == INVALID_FILE_ATTRIBUTES) return GetLastError() == ERROR_FILE_NOT_FOUND;
    std::error_code ec;
    return !(flags & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) && fs::hard_link_count(path, ec) == 1;
}

bool Unlink(const fs::path& path)
{
    return DeleteFileW(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
}

bool Move(const fs::path& from, const fs::path& to)
{
    return MoveFileW(from.c_str(), to.c_str()) != 0;
}

bool Exists(const fs::path& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }
} // namespace

AssetStore::AssetStore(fs::path privateRoot)
    : root(fs::absolute(privateRoot).lexically_normal()), primary(root / "assets.tdx"),
      temp(root / "cache/assets.tdx"), backup(root / "cache/assets.bku"), packages(root, index, database),
      scheduler([this] { return Rotate(); }, [this] { return WriteTemp(); }, [this] { return Publish(); }) {}

bool AssetStore::OpenSql(const fs::path& prebuilt, bool& rebuild)
{
    const auto path = root / "assets.sql";
    const auto stock = prebuilt / "assets.sql";
    const auto name = path.u8string();
    DependencyDatabase::OpenError error;
    const auto open = [&] { return database.Open(reinterpret_cast<const char*>(name.c_str()), &error); };
    for (auto file : {"assets.sql", "assets.sql-wal", "assets.sql-shm", "assets.sql-journal"})
        if (!PrivateFile(root / file)) return false;
    const auto seed = [&] {
        for (auto file : {"assets.sql-wal", "assets.sql-shm", "assets.sql-journal"})
            if (Exists(root / file)) return false;
        if (!Exists(stock)) return true;
        std::error_code ec;
        return fs::copy_file(stock, path, ec);
    };
    rebuild = !Exists(path);
    if (rebuild && !seed()) return false;
    if (open()) return true;
    // 475260 recreates an incompatible schema. Keep the failed input, never replace a prior rescue copy.
    if (error != DependencyDatabase::OpenError::RecreateRequired) return false;
    for (auto file : {"assets.sql-wal", "assets.sql-shm", "assets.sql-journal"})
        if (Exists(root / file)) return false;
    if (!Move(path, root / "cache/assets.sql.invalid")) return false;
    rebuild = true;
    return seed() && open();
}

bool AssetStore::Open(const fs::path& prebuilt)
{
    if (listener.Port() || root == root.root_path() || prebuilt.empty()) return false;
    for (auto p = root; p != p.root_path(); p = p.parent_path()) if (!PlainDirectory(p)) return false;
    const auto cache = root / "cache";
    if (!PlainDirectory(cache) && !CreateDirectoryW(cache.c_str(), nullptr)) return false;
    if (!PrivateFile(primary) || !PrivateFile(temp) || !PrivateFile(backup)) return false;
    const auto name = primary.string();
    if (name.size() >= MAX_PATH || !listener.Start(name.c_str())) return false;
    source = LoadIndex(root, prebuilt, index);
    havePrimary = source == IndexSource::Primary;
    bool rebuild = false;
    if (!OpenSql(prebuilt, rebuild)) return false;
    index.dependencies = &database;
    // 46D800: never discard the only readable index while generating its replacement.
    if (source == IndexSource::Temporary && (!Unlink(backup) || !Move(temp, backup))) return false;
    const bool recovered = !havePrimary;
    if (recovered || rebuild) {
        // 46D885 and 46DAA6 request normal repair. Only a failed BKU reaches 46DB8C.
        const unsigned level = source == IndexSource::None || source == IndexSource::Prebuilt ? 150 : 100;
        index.tables.state = std::max(index.tables.state, level);
    }
    if (!packages.Scan(rebuild) || index.records.empty()) return false;
    if (!recovered && !rebuild && !packages.Changed()) {
        active = true;
        return true;
    }
    index.tables.build = 61388;
    if (!scheduler.MarkDirty(1, clock)) return false;
    // Stock immediately republishes a rescued cache before accepting another write.
    if (recovered && !scheduler.Flush()) return false;
    active = true;
    return true;
}

// 46AD00: rotate the primary once on the first dirty transition, not on every edit.
bool AssetStore::Rotate()
{
    if (!havePrimary) return true;
    if (!PlainDirectory(root / "cache") || !PrivateFile(primary) || !Exists(primary) ||
        !PrivateFile(backup) || !PrivateFile(temp)) return false;
    if (!Unlink(temp) || !Unlink(backup) || !Move(primary, backup)) return false;
    havePrimary = false;
    return true;
}

bool AssetStore::WriteTemp()
{
    return PlainDirectory(root / "cache") && PrivateFile(temp) && Unlink(temp) && WriteIndex(temp, index);
}

// 46B64E: disk publication is outside the index lock. A failed rename never bumps IPC.
bool AssetStore::Publish()
{
    if (!PrivateFile(primary) || !Unlink(primary)) return false;
    havePrimary = false;
    if (!Move(temp, primary)) return false;
    havePrimary = true;
    return listener.Published();
}

bool AssetStore::Tick(float now, bool busy)
{
    if (!active) return false;
    clock = now;
    return scheduler.Tick(now, listener.PendingSeconds(now), busy);
}

void AssetStore::Touch() { scheduler.Touch(clock); }
bool AssetStore::Flush() { return active && scheduler.Flush(); }

bool AssetStore::Close()
{
    if (!active) return false;
    active = false;
    const bool saved = scheduler.Close();
    database.Close();
    index.dependencies = nullptr;
    return saved;
}

bool AssetStore::PackageResult(bool success)
{
    if (packages.Changed() && !scheduler.MarkDirty(1, clock)) return false;
    return success;
}

bool AssetStore::Repair(unsigned level)
{
    std::lock_guard lock(Mutex());
    if (!active || (level != 50 && level != 100 && level != 150)) return false;
    if (level >= 100 && !PackageResult(packages.Scan(level >= 150))) return false;
    if (level < index.tables.state) return true;
    index.tables.state = 0;
    return scheduler.MarkDirty(0x10, clock);
}

bool AssetStore::Install(const fs::path& directory, KUID& id)
{
    std::lock_guard lock(Mutex());
    return active && PackageResult(packages.Install(directory, id));
}

bool AssetStore::Edit(KUID id, fs::path& directory)
{
    std::lock_guard lock(Mutex());
    return active && PackageResult(packages.Edit(id, directory));
}

bool AssetStore::Commit(KUID id)
{
    std::lock_guard lock(Mutex());
    return active && PackageResult(packages.Commit(id));
}

bool AssetStore::Revert(KUID id)
{
    std::lock_guard lock(Mutex());
    return active && PackageResult(packages.Revert(id));
}

bool AssetStore::Remove(KUID id)
{
    std::lock_guard lock(Mutex());
    return active && PackageResult(packages.Remove(id));
}

bool AssetStore::Invalidate(KUID id)
{
    std::lock_guard lock(Mutex());
    return active && PackageResult(packages.Invalidate(id));
}

} // namespace Trainz
