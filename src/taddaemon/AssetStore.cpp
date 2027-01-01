#include "AssetStore.h"

#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdio>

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

bool Replace(const fs::path& from, const fs::path& to)
{
    return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

bool Exists(const fs::path& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

bool CreateMarker(const fs::path& path)
{
    FILE* file = nullptr;
    return !_wfopen_s(&file, path.c_str(), L"wbx") && !std::fclose(file);
}
} // namespace

AssetStore::AssetStore(fs::path privateRoot)
    : root(fs::absolute(privateRoot).lexically_normal()), primary(root / "assets.tdx"),
      temp(root / "cache/assets.tdx"), backup(root / "cache/assets.bku"),
      marker(root / "cache/assets.sql.rebuild"), packages(root, index, database),
      scheduler([this] { return WriteTemp(); }, [this] { return Rotate(); }, [this] { return Publish(); }) {}

bool AssetStore::PrivatePath(std::string_view input, fs::path& result) const
{
    if (input.empty() || input.size() >= MAX_PATH || input.find('\0') != input.npos) return false;
    fs::path path(input);
    if (path.has_root_path()) {
        if (!path.is_absolute() || path.root_name().native().size() != 2) return false;
        auto part = path.begin();
        for (const auto& expected : root) {
            if (part == path.end() || _wcsicmp(part->c_str(), expected.c_str())) return false;
            ++part;
        }
        fs::path relative;
        for (; part != path.end(); ++part) relative /= *part;
        path = std::move(relative);
    }
    if (path.empty() || !path.has_filename()) return false;
    fs::path candidate = root;
    for (const auto& part : path) {
        auto name = part.native();
        if (name.empty() || name.back() == '.' || name.back() == ' ' ||
            name.find_first_of(L":*?\"<>|~") != name.npos) return false;
        for (auto& ch : name) {
            if (ch < 32) return false;
            if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        }
        const auto stem = name.substr(0, name.find_first_of(L". "));
        if (stem == L"CON" || stem == L"PRN" || stem == L"AUX" || stem == L"NUL" ||
            stem == L"CONIN$" || stem == L"CONOUT$" ||
            (stem.size() == 4 && (stem.starts_with(L"COM") || stem.starts_with(L"LPT")) &&
             std::wstring_view(L"0123456789\u00b9\u00b2\u00b3").find(stem[3]) != std::wstring_view::npos) ||
            name == L"ASSETS.TDX" || name == L"ASSETS.BKU" || name.starts_with(L"ASSETS.SQL")) return false;
        candidate /= part;
        const auto flags = GetFileAttributesW(candidate.c_str());
        if (flags == INVALID_FILE_ATTRIBUTES) {
            const auto error = GetLastError();
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) return false;
        } else if (flags & FILE_ATTRIBUTE_REPARSE_POINT ||
                   (!(flags & FILE_ATTRIBUTE_DIRECTORY) && !PrivateFile(candidate))) return false;
    }
    if (candidate.native().size() >= MAX_PATH) return false;
    result = std::move(candidate);
    return true;
}

bool AssetStore::OpenSql(const fs::path& prebuilt, bool& rebuild)
{
    const auto path = root / "assets.sql";
    const auto stock = prebuilt / "assets.sql";
    if (!PrivateFile(marker)) return false;
    const auto name = path.u8string();
    DependencyDatabase::OpenError error;
    const auto open = [&] {
        if (database.Open(reinterpret_cast<const char*>(name.c_str()), &error)) return true;
        using Error = DependencyDatabase::OpenError;
        std::fprintf(stderr, "open sql=%s\n", error == Error::Connection ? "connection_failed" :
                     error == Error::RecreateRequired ? "recreate_required" : "statement_failed");
        return false;
    };
    for (auto file : {"assets.sql", "assets.sql-wal", "assets.sql-shm", "assets.sql-journal"})
        if (!PrivateFile(root / file)) return false;
    const auto seed = [&] {
        // A v2 schema alone does not mean every package has been scanned.
        if (!Exists(marker) && !CreateMarker(marker)) return false;
        for (auto file : {"assets.sql-wal", "assets.sql-shm", "assets.sql-journal"})
            if (Exists(root / file)) return false;
        if (!Exists(stock)) return true;
        // Never expose a short copy as the next startup's dependency database.
        for (auto file : {"assets.sql-wal", "assets.sql-journal"})
            if (Exists(prebuilt / file)) return false;
        const auto staged = root / "cache/assets.sql.seed";
        std::error_code ec;
        return PrivateFile(staged) && Unlink(staged) && fs::copy_file(stock, staged, ec) && Move(staged, path);
    };
    const bool missing = !Exists(path);
    rebuild = missing || Exists(marker);
    if (missing && !seed()) return false;
    if (open()) return true;
    // 475260 recreates an incompatible schema. Keep the failed input, never replace a prior rescue copy.
    if (error != DependencyDatabase::OpenError::RecreateRequired) return false;
    for (auto file : {"assets.sql-wal", "assets.sql-shm", "assets.sql-journal"})
        if (Exists(root / file)) return false;
    if (!Move(path, root / "cache/assets.sql.invalid")) return false;
    rebuild = true;
    return seed() && open();
}

bool AssetStore::Open(const fs::path& prebuilt, const std::function<void()>& beforeScan)
{
    const auto started = GetTickCount64();
    const auto failed = [&](const char* stage) {
        std::fprintf(stderr, "open failed stage=%s elapsed_ms=%llu\n", stage, GetTickCount64() - started);
        return false;
    };
    std::fprintf(stderr, "open begin build=61388 acp=%u root_chars=%zu\n", GetACP(), root.native().size());
    if (listener.Port() || root == root.root_path() || prebuilt.empty()) return failed("arguments");
    gameRoot = fs::absolute(prebuilt).lexically_normal().parent_path();
    for (auto p = root; p != p.root_path(); p = p.parent_path())
        if (!PlainDirectory(p)) return failed("profile_directory");
    const auto cache = root / "cache";
    if (!PlainDirectory(cache) && !CreateDirectoryW(cache.c_str(), nullptr)) return failed("cache_directory");
    if (!PrivateFile(primary)) return failed("primary_file");
    if (!PrivateFile(temp)) return failed("temporary_file");
    if (!PrivateFile(backup)) return failed("backup_file");
    auto name = primary.string();
    if (root == gameRoot / "UserData") {
        // The retail clients use a case-sensitive named mutex and a mixed-slash login path.
        name = gameRoot.string();
        for (auto& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        name += "/UserData/assets.tdx";
    }
    if (name.size() >= MAX_PATH) return failed("path_length");
    if (!listener.Start(name.c_str())) return failed("listener");
    std::fputs("open stage=index\n", stderr);
    source = LoadIndex(root, prebuilt, index);
    if (source == IndexSource::Unavailable) return failed("index_unavailable");
    constexpr const char* sources[] = {"none", "primary", "temporary", "backup", "prebuilt"};
    std::fprintf(stderr, "open stage=sql index=%s records=%zu elapsed_ms=%llu\n",
                 sources[static_cast<unsigned>(source)], index.records.size(), GetTickCount64() - started);
    havePrimary = source == IndexSource::Primary;
    bool rebuild = false;
    if (!OpenSql(prebuilt, rebuild)) return failed("sql");
    index.dependencies = &database;
    // 46D800: never discard the only readable index while generating its replacement.
    if (source == IndexSource::Temporary && (!CanReplaceIndex(backup) || !Replace(temp, backup)))
        return failed("rescue_temporary");
    const bool recovered = !havePrimary;
    if (recovered || rebuild) {
        // 46D885 and 46DAA6 request normal repair. Only a failed BKU reaches 46DB8C.
        const unsigned level = source == IndexSource::None || source == IndexSource::Prebuilt ? 150 : 100;
        index.tables.state = std::max(index.tables.state, level);
    }
    {
        std::lock_guard lock(Mutex());
        // 46DBCF -> 46DBF5: a readable primary bypasses the recovery scan.
        if (beforeScan) beforeScan();
        if (recovered || rebuild) {
            std::fprintf(stderr, "open stage=scan rebuild_sql=%d recovery=%d elapsed_ms=%llu\n",
                         rebuild, recovered, GetTickCount64() - started);
            if (!packages.Scan(rebuild)) return failed("scan");
        } else {
            std::fputs("open stage=warm index=primary\n", stderr);
        }
        if (index.records.empty()) return failed("empty_index");
    }
    std::fprintf(stderr, "open stage=finalize records=%zu changed=%d elapsed_ms=%llu\n",
                 index.records.size(), packages.Changed(), GetTickCount64() - started);
    if (!recovered && !rebuild) {
        active = true;
        return true;
    }
    index.tables.build = 61388;
    if (!scheduler.MarkDirty(1, clock)) return failed("mark_dirty");
    // A readable but stale primary would bypass the forced scan after a restart.
    if (!scheduler.Flush()) return failed("publish_recovered_index");
    if (rebuild && !Unlink(marker)) return failed("clear_sql_marker");
    active = true;
    return true;
}

// The old primary remains readable until a complete, flushed successor exists.
bool AssetStore::Rotate()
{
    if (!havePrimary) return true;
    if (!PlainDirectory(root / "cache") || !PrivateFile(primary) || !Exists(primary) || !CanReplaceIndex(primary) ||
        !PrivateFile(backup) || !CanReplaceIndex(backup) || !PrivateFile(temp)) return false;
    const auto start = std::chrono::steady_clock::now();
    if (!Replace(primary, backup)) return false;
    std::fprintf(stderr, "backup us=%lld\n", std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - start).count());
    havePrimary = false;
    return true;
}

bool AssetStore::WriteTemp()
{
    if (!PlainDirectory(root / "cache") || !PrivateFile(temp) || !CanReplaceIndex(temp)) return false;
    {
        // A later edit may miss this snapshot. Only its own publication can clear the marker.
        std::lock_guard lock(Mutex());
        capturedGeneration = packages.Generation();
    }
    const auto start = std::chrono::steady_clock::now();
    if (!snapshot.Capture(index, Mutex())) return false;
    const auto captured = std::chrono::steady_clock::now();
    if (!Unlink(temp) || !snapshot.Write(temp)) return false;
    std::error_code ec;
    const auto bytes = fs::file_size(temp, ec);
    if (ec) return false;
    using Ms = std::chrono::duration<double, std::milli>;
    std::fprintf(stderr, "snapshot ms=%.2f write ms=%.2f bytes=%llu\n", Ms(captured - start).count(),
                 Ms(std::chrono::steady_clock::now() - captured).count(), bytes);
    return true;
}

bool AssetStore::ClearPackageMarker()
{
    if (!packagePending) return true;
    // ReplacePackage disconnects if it cannot establish that rollback succeeded.
    if (!database.IsOpen() || !Unlink(marker)) return false;
    packagePending = false;
    return true;
}

// 46B64E: disk publication is outside the index lock. A failed rename never bumps IPC.
bool AssetStore::Publish()
{
    if (!PrivateFile(primary) || !CanReplaceIndex(primary) || !PrivateFile(temp) || !Replace(temp, primary))
        return false;
    havePrimary = true;
    {
        std::lock_guard lock(Mutex());
        // The rename committed. Retrying rotation for a locked marker would overwrite the preceding BKU.
        if (capturedGeneration == packages.Generation() && !ClearPackageMarker())
            std::fputs("save marker cleanup deferred\n", stderr);
    }
    return listener.Published();
}

bool AssetStore::Tick(float now, bool busy)
{
    if (!active) return false;
    clock = now;
    return scheduler.Tick(now, listener.PendingSeconds(now), busy);
}

void AssetStore::Touch() { scheduler.Touch(clock); }

bool AssetStore::Flush()
{
    if (!active || !scheduler.Flush()) return false;
    std::lock_guard lock(Mutex());
    // A package edit after the joined write still needs its own publication.
    return scheduler.Dirty() || ClearPackageMarker();
}

bool AssetStore::Close()
{
    if (!active) return false;
    active = false;
    // 467690 joins the dirty worker; 46C288 retries any outstanding generation inline.
    scheduler.Flush();
    const bool saved = scheduler.Close() && ClearPackageMarker();
    database.Close();
    index.dependencies = nullptr;
    return saved;
}

bool AssetStore::MarkDirty(unsigned mask)
{
    std::lock_guard lock(Mutex());
    if (!active) return false;
    if (mask & 3) {
        snapshot.Invalidate();
        ++validationRevision;
    }
    return scheduler.MarkDirty(mask, clock);
}

bool AssetStore::MarkTablesDirty(unsigned mask)
{
    std::lock_guard lock(Mutex());
    if (!active) return false;
    return scheduler.MarkDirty(mask, clock);
}

bool AssetStore::MarkRowDirty(const AssetRecord& row, unsigned mask)
{
    std::lock_guard lock(Mutex());
    if (!active) return false;
    snapshot.Invalidate(&row - index.records.data());
    ++validationRevision;
    return scheduler.MarkDirty(mask, clock);
}

bool AssetStore::UpdatePackages(auto&& operation)
{
    // Package directories and SQL can reach disk before the coalesced TDX save.
    const bool first = !packagePending;
    if (first) {
        if (!PlainDirectory(root / "cache") || !CreateMarker(marker)) return false;
        packagePending = true;
    }
    const bool success = operation();
    if (packages.Changed()) return MarkDirty(1) && success;
    if (first && !ClearPackageMarker()) return false;
    return success;
}

bool AssetStore::RepairStep(LocalPackages::RepairScan& scan, int level, unsigned batch)
{
    if (!active) return false;
    if (level < 20) return true;
    if (!scan.total && scan.mounts.empty()) {
        // 4A191C–4A1FC0: the discovery list is fixed; do not walk arbitrary package names from the TDX.
        scan.mounts.try_emplace("base");
        if (level > 20) {
            for (auto name : {"1", "2", "3", "4", "5", "6", "7", "8", "ts12a", "ts12b", "ts12c",
                              "ts12d", "ts12e", "ts12f", "ts12g", "ts12h", "ptp2", "trainz-mobile-development-studio"})
                scan.mounts.try_emplace(std::string("builtin\\") + name);
        }
        for (const auto& row : index.records) {
            if (row.text60.empty()) continue;
            auto it = scan.mounts.find(row.text64);
            if (it == scan.mounts.end()) continue;
            it->second.push_back(row.id);
            ++scan.mounted;
        }
    }
    unsigned remaining = batch;
    while (!scan.mounts.empty()) {
        const auto& [package, ids] = *scan.mounts.begin();
        if (!scan.archive) scan.archive.emplace();
        while (scan.next < ids.size()) {
            if (!remaining) return true;
            --remaining;
            const auto* row = index.Find(ids[scan.next++]);
            ++scan.checked;
            // 4A0A7F / 457500: the short passes select flagged rows, base only at 20.
            if (!row || row->text64 != package || (level <= 50 && !(row->flags[4] & 0x80))) continue;
            if (!scan.archive->CheckOriginal(*this, *row)) {
                scan.complete = false;
                continue;
            }
            // 4A1306–4A14FD: a missing edit is independent of the installed source and its SQL edges.
            if (level <= 50 && !row->text5c.empty()) {
                fs::path edit;
                if (!row->text5c.starts_with("editing\\") || !PrivatePath(row->text5c, edit)) {
                    scan.complete = false;
                } else if (!Exists(edit)) {
                    index.records[row - index.records.data()].text5c.clear();
                    if (!MarkRowDirty(*row, 1)) return false;
                }
            }
        }
        if (!scan.archive->CheckArchive(*this, package, ids)) scan.complete = false;
        scan.archive.reset();
        scan.mounts.erase(scan.mounts.begin());
        scan.next = 0;
    }
    if (level > 50 && !UpdatePackages([&] { return packages.Step(scan, level >= 150, batch); })) return false;
    return scan.More() || scan.complete;
}

bool AssetStore::FinishRepair(int level, bool success)
{
    auto& state = index.tables.state;
    if (!active) return false;
    if (success && level >= 150) {
        // 4A38A5 -> 49FFE2: discard both dependency results and their validity, including untouched rows.
        bool changed = false;
        for (auto& row : index.records) {
            if (!(row.flags[5] & 0x66)) continue;
            row.flags[5] &= 0x99;
            changed = true;
        }
        if (changed && !MarkDirty(1)) return false;
    }
    if (level < int(state)) return success;
    // 447FFD–448032 marks even an already-clear level. Keep incomplete work pending locally.
    state = success ? 0 : unsigned(level);
    return scheduler.MarkDirty(0x10, clock) && success;
}

bool AssetStore::Repair(unsigned level)
{
    std::lock_guard lock(Mutex());
    if (!active || (level != 20 && level != 50 && level != 100 && level != 150)) return false;
    LocalPackages::RepairScan scan;
    do {
        if (!RepairStep(scan, int(level), UINT_MAX)) return FinishRepair(int(level), false);
    } while (scan.More());
    return FinishRepair(int(level), true);
}

bool AssetStore::Install(const fs::path& directory, KUID& id)
{
    std::lock_guard lock(Mutex());
    return active && UpdatePackages([&] { return packages.Install(directory, id); });
}

bool AssetStore::ImportCdp(const std::function<bool()>& operation)
{
    std::lock_guard lock(Mutex());
    return active && UpdatePackages([&] { return packages.ImportCdp(operation); });
}

bool AssetStore::InstallPackage(const fs::path& staged, const fs::path& target, std::span<const KUID> ids)
{
    std::lock_guard lock(Mutex());
    return active && UpdatePackages([&] { return packages.InstallPackage(staged, target, ids); });
}

bool AssetStore::Edit(KUID id, fs::path& directory)
{
    std::lock_guard lock(Mutex());
    return active && UpdatePackages([&] { return packages.Edit(id, directory); });
}

bool AssetStore::AdoptEdit(KUID id, const std::string& edit)
{
    std::lock_guard lock(Mutex());
    return active && UpdatePackages([&] { return packages.AdoptEdit(id, edit); });
}

bool AssetStore::Commit(KUID id, bool keepEdit)
{
    std::lock_guard lock(Mutex());
    return active && UpdatePackages([&] { return packages.Commit(id, keepEdit); });
}

bool AssetStore::Revert(KUID id)
{
    std::lock_guard lock(Mutex());
    return active && UpdatePackages([&] { return packages.Revert(id); });
}

bool AssetStore::Remove(KUID id)
{
    std::lock_guard lock(Mutex());
    return active && UpdatePackages([&] { return packages.Remove(id); });
}

bool AssetStore::Invalidate(KUID id)
{
    std::lock_guard lock(Mutex());
    return active && UpdatePackages([&] { return packages.Invalidate(id); });
}

} // namespace Trainz
