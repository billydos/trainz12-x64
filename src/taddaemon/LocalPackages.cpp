#include "LocalPackages.h"
#include "AssetState.h"
#include "DependencyDatabase.h"
#include "LocalScript.h"

#include <jet/KernelStandard.h>
#include <windows.h>

#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace Trainz {
namespace {
namespace fs = std::filesystem;
constexpr KUID invalid{-1, -1, 127};

// 46BD25: revision is not part of the bucket. 585100 / 57F370: minus becomes '_'.
std::string PackageName(KUID id)
{
    unsigned hash = unsigned(id.author) ^ unsigned(id.asset);
    hash ^= hash >> 16;
    hash ^= hash >> 8;
    char name[64];
    const bool plain = id.revision == (id.author < 0 ? 127 : 0);
    if (plain) std::snprintf(name, sizeof(name), "hash-%02x\\kuid %d %d", hash & 255, id.author, id.asset);
    else std::snprintf(name, sizeof(name), "hash-%02x\\kuid2 %d %d %d", hash & 255, id.author, id.asset, id.revision);
    std::replace(name + 8, name + std::strlen(name), '-', '_');
    return name;
}

bool PackageID(std::string name, KUID& id)
{
    const bool extended = name.starts_with("kuid2 ");
    if (!extended && !name.starts_with("kuid ")) return false;
    std::replace(name.begin(), name.end(), '_', '-');
    const char* p = name.data() + (extended ? 6 : 5);
    const char* end = name.data() + name.size();
    auto number = [&](int& word) {
        const auto result = std::from_chars(p, end, word);
        p = result.ptr;
        return result.ec == std::errc{};
    };
    if (!number(id.author) || p == end || *p++ != ' ' || !number(id.asset)) return false;
    id.revision = id.author < 0 ? 127 : 0;
    if (extended && (p == end || *p++ != ' ' || !number(id.revision))) return false;
    return p == end && id != invalid && unsigned(id.revision) < 128;
}

bool SafeEdit(std::string_view name)
{
    // 44B8AD removes the eight-byte prefix before formatting editing:%s.
    if (!name.starts_with("editing\\")) return false;
    name.remove_prefix(8);
    return !name.empty() && name.size() < 240 && name.back() != ' ' &&
           name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _") == name.npos;
}

// Test each ancestor before accessing the next one. symlink_status alone misses junctions.
DWORD Attributes(const fs::path& path)
{
    const auto value = GetFileAttributesW(path.c_str());
    if (value == INVALID_FILE_ATTRIBUTES) {
        const auto error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return 0;
        throw fs::filesystem_error("Cannot inspect package", path, std::error_code(error, std::system_category()));
    }
    if (value & FILE_ATTRIBUTE_REPARSE_POINT)
        throw fs::filesystem_error("Package link", path, std::make_error_code(std::errc::invalid_argument));
    return value;
}

bool SafePath(const fs::path& path)
{
    if (!path.is_absolute() || path.root_name().native().size() != 2 || !path.has_relative_path()) return false;
    auto parent = path.root_path();
    for (const auto& part : path.relative_path()) {
        const auto& text = part.native();
        if (text.empty() || text.back() == '.' || text.back() == ' ' || text.find(':') != text.npos ||
            text.find(wchar_t{}) != text.npos) return false;
        parent /= part;
        if (const auto attr = Attributes(parent); attr && !(attr & FILE_ATTRIBUTE_DIRECTORY)) return false;
    }
    return true;
}

struct Contents {
    uint64_t stamp = 0;
    uint32_t size = 0;
    uint32_t token = 0;
    bool scripts = false;
};

// 457510 / 57F700: direct Jet entries have zero CRC; use _finddata.time_write.
bool Walk(const fs::path& directory, Contents& files, uint32_t& token, unsigned depth)
{
    if (depth > 64) {
        std::fputs("package walk failed reason=depth_limit\n", stderr);
        return false;
    }
    for (const auto& entry : fs::directory_iterator(directory)) {
        WIN32_FILE_ATTRIBUTE_DATA data;
        if (!GetFileAttributesExW(entry.path().c_str(), GetFileExInfoStandard, &data)) {
            std::fprintf(stderr, "package walk failed reason=attributes win32=%lu path_chars=%zu\n",
                         GetLastError(), entry.path().native().size());
            return false;
        }
        if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            std::fputs("package walk failed reason=reparse_point\n", stderr);
            return false;
        }
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            uint32_t child = 0;
            if (!Walk(entry.path(), files, child, depth + 1)) return false;
            token = std::rotl(token, 6) ^ (child + 11);
            continue;
        }
        if (data.nFileSizeHigh || data.nFileSizeLow > UINT32_MAX - files.size) {
            std::fputs("package walk failed reason=size_limit\n", stderr);
            return false;
        }
        if (!entry.is_regular_file() || entry.hard_link_count() != 1) {
            std::fputs("package walk failed reason=non_regular_or_shared_file\n", stderr);
            return false;
        }
        files.size += data.nFileSizeLow;
        const auto time = (uint64_t(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
        token = std::rotl(token, 5) ^ uint32_t(time / 10000000 - 11644473600ULL);
        // Detect same-second edits too while the daemon is running.
        files.stamp = files.stamp * 31 + fs::hash_value(entry.path());
        files.stamp = files.stamp * 31 + time + data.nFileSizeLow;
        // 459C87 / 445F90 include sources in subdirectories even without a script tag.
        const auto ext = entry.path().extension();
        files.scripts |= !_wcsicmp(ext.c_str(), L".gs") || !_wcsicmp(ext.c_str(), L".gse");
    }
    if (!token) token = 1;
    return true;
}

bool Inspect(const fs::path& directory, Contents& files)
{
    return SafePath(directory) && Attributes(directory) && Walk(directory, files, files.token, 0);
}

// Only move existing assets into a newly created private backup. Never recursively
// delete a directory named by a caller, a TDX record, or an unfinished edit.
class Change {
public:
    explicit Change(const fs::path& root)
    {
        for (auto n = Jet::Time::TimeStamp(); ; ++n) {
            work = root / (".package-" + std::to_string(n));
            if (fs::create_directory(work)) break;
        }
    }
    ~Change()
    {
        std::error_code ec;
        while (used) {
            auto& [from, to] = moves[--used];
            fs::rename(to, from, ec);
            if (ec) std::fprintf(stderr, "Package rollback failed: %ls (%d)\n", to.c_str(), ec.value());
        }
        fs::remove_all(work / "incoming", ec); // only our unpublished copy, never a backup
        fs::remove(work, ec); // succeeds only for an empty staging directory
    }
    void Move(const fs::path& from, const fs::path& to)
    {
        moves[used] = {from, to};
        fs::rename(from, to);
        ++used;
    }
    void Finish() { used = 0; }
    fs::path work;
private:
    std::pair<fs::path, fs::path> moves[3];
    unsigned used = 0;
};

bool WriteConfig(const fs::path& path, const std::string& data)
{
    std::ofstream file(path, std::ios::binary);
    file.write(data.data(), data.size());
    file.close();
    return !file.fail();
}

bool Original(const AssetRecord& r) { return r.text64 == "original" && !r.text60.empty(); }
} // namespace

std::string PackageLeaf(KUID id) { return PackageName(id).substr(8); }

LocalPackages::LocalPackages(fs::path privateRoot, AssetIndex& index, DependencyDatabase& dependencies)
    : root(std::move(privateRoot)), index(index), dependencies(dependencies)
{
}

bool LocalPackages::Fail(const char* message)
{
    diagnostics.errors.emplace_back(message);
    return false;
}

bool LocalPackages::Run(auto&& operation, RepairScan* scan)
{
    diagnostics = {};
    // CDP members use the normal install and adopt paths under one outer operation.
    const bool outer = !running;
    if (outer) changed = graphChanged = reordered = live = false;
    bool ok = false;
    try {
        if (outer) {
            if (!SafePath(root) || !Attributes(root)) {
                if (scan) std::fputs("scan reason=invalid_private_root\n", stderr);
                return Fail("Invalid private package root");
            }
            index.dependencies = &dependencies; // LoadIndex may have replaced the snapshot.
            running = true;
        }
        ok = operation();
        // Scan failures end in a fixed Fail() reason. Earlier validation messages can contain user text.
        if (scan && !ok && !diagnostics.errors.empty())
            std::fprintf(stderr, "scan reason=%s\n", diagnostics.errors.back().c_str());
    } catch (const fs::filesystem_error& e) {
        if (scan) std::fprintf(stderr, "scan reason=filesystem category=%s code=%d path_chars=%zu\n",
                               e.code().category().name(), e.code().value(), e.path1().native().size());
        Fail(e.what());
    }
    if (!outer) return ok;
    running = false;
    if (changed) {
        ++generation;
        // Repairs can span many ticks. Refreshed rows have no valid dependency caches.
        if (graphChanged && (!scan || !scan->invalidated)) {
            InvalidateDependencies(index);
            if (scan) scan->invalidated = true;
        }
    }
    if (scan) scan->reordered |= reordered;
    if ((!live || !ok) && (scan ? scan->reordered : reordered)) index.RefreshDisplayOrder();
    return ok;
}

fs::path InstalledPackageDirectory(const fs::path& root, KUID id)
{
    const auto name = PackageName(id);
    try {
        for (auto location : {"local", "original"}) {
            const auto directory = root / location / name;
            if (!SafePath(directory)) return {};
            if (Attributes(directory)) return directory;
        }
    } catch (const fs::filesystem_error&) { return {}; }
    return {};
}

fs::path LocalPackages::Directory(KUID id) const
{
    const auto* r = index.Find(id);
    if (!r) return {};
    const auto name = PackageName(id);
    fs::path path;
    if (!r->text68.empty()) {
        if (r->text68 != "local\\" + name) return {};
        path = root / "local" / name;
    } else if (SafeEdit(r->text5c)) path = root / r->text5c;
    else if (Original(*r) && r->text60 == name) path = root / "original" / name;
    try {
        if (SafePath(path) && Attributes(path)) return path;
    } catch (const fs::filesystem_error&) { return {}; }
    return {};
}

struct LocalPackages::PendingPackage {
    struct Row { AssetRecord record; std::vector<KUID> obsolete; };
    std::vector<Row> rows;
    std::vector<DependencyDatabase::Update> updates;
};

bool LocalPackages::Store(KUID id, AssetRecord record, std::span<const KUID> edges, std::span<const KUID> obsolete)
{
    if (pending) {
        pending->rows.push_back({std::move(record), {obsolete.begin(), obsolete.end()}});
        pending->updates.push_back({id, {edges.begin(), edges.end()}});
        return true;
    }
    // Re-inserting old edges after a failed commit changes the first reverse match.
    const DependencyDatabase::Update update{id, {edges.begin(), edges.end()}};
    const auto result = dependencies.ReplacePackage({&update, 1});
    if (result != DependencyDatabase::PackageResult::Stored) {
        if (result == DependencyDatabase::PackageResult::RollbackFailed) {
            changed = graphChanged = true;
            return Fail("Dependency database needs repair");
        }
        return Fail("Cannot replace package dependencies");
    }
    reordered |= index.StorePackage(std::move(record), live, obsolete);
    changed = graphChanged = true;
    return true;
}

bool LocalPackages::Refresh(KUID id, bool local, bool original, const std::string& edit, bool force, bool publishing)
{
    const auto* before = index.Find(id);
    const auto name = PackageName(id);
    const auto localName = "local\\" + name;
    const bool builtin = before && !before->text60.empty() && !Original(*before);
    if (!edit.empty() && !SafeEdit(edit)) return Fail("Unsafe editing path");
    // 448CB1 / 45885D discard local paths for the base mount, including on reload.
    if (builtin && before->text64 == "base" && local && !original && before->text68.empty()) return true;
    // 4A2741 / 4A27C8: an open edit and its builtin source are independent.
    // Never publish the draft's metadata or dependencies over the installed asset.
    if (builtin && !local && !original && before->text68.empty() && before->text5c.empty() && !edit.empty())
        return AdoptEdit(id, edit); // Interrupted import: recheck permission, contents and KUID.
    if (builtin && !local && !original && before->text68.empty() && SafeEdit(before->text5c)) {
        if (edit == before->text5c) return true;
        if (edit.empty()) {
            index.records[before - index.records.data()].text5c.clear();
            changed = true;
            return true;
        }
    }
    if (before && ((!before->text68.empty() && before->text68 != localName) ||
                   (Original(*before) && before->text60 != name) ||
                   (builtin && (original || !local))))
        return Fail("Package conflicts with an existing non-local asset");
    if (!local && !original && edit.empty()) {
        if (!before) return true;
        auto r = *before;
        r.text68.clear(); r.text60.clear(); r.text64.clear(); r.text5c.clear();
        r.flags[4] &= 0x3f;
        r.flags[5] = 0;
        r.flags[12] |= 0x0c;
        r.flags[13] = 0;
        r.word10 = 0;
        r.word0c = UINT32_MAX;
        r.value30 = r.value38 = 0;
        if (!Store(id, std::move(r), {})) return false;
        stamps.erase(id);
        return true;
    }
    const auto directory = local ? root / "local" / name : original ? root / "original" / name : root / edit;
    Contents files;
    if (!Inspect(directory, files)) return Fail("Unsafe or missing package directory");
    if (!local && !original) files.token = 0;
    bool unchanged = !publishing && before && before->word10 == files.token && before->word0c == files.size &&
                     local == !before->text68.empty() && original == Original(*before) &&
                     (local || original || before->text5c == edit);
    if (unchanged) {
        const auto [it, first] = stamps.try_emplace(id, files.stamp);
        unchanged = first || it->second == files.stamp;
        if (unchanged && !force && (before->text5c != edit || (before->flags[5] & 0x80))) {
            // 4BA134 / 4BA2DD: closing a draft alone does not reload the installed package.
            if (before->text5c != edit) {
                index.records[before - index.records.data()].text5c = edit;
                changed = true;
            }
            return true;
        }
    }
    diagnostics = {};
    const bool parsed = ReadLocalConfig(directory, diagnostics);
    auto& r = diagnostics.record;
    // Keep an incomplete draft bound to its registered KUID across restarts.
    if (!local && !original && !parsed &&
        ((before && before->text5c == edit && r.id == invalid) ||
         (!Attributes(directory / "config.txt") && !Attributes(directory / "config.chump")))) {
        r = {};
        diagnostics.dependencies.clear();
        diagnostics.obsolete.clear();
        r.id = id;
        r.flags[12] = 0x0c;
        r.text50 = before ? before->text50 : edit.substr(8);
        r.BuildSearchText();
    }
    if (r.id != id) {
        std::fprintf(stderr, "package expected=%d:%d:%d config=%d:%d:%d\n",
                     id.author, id.asset, id.revision, r.id.author, r.id.asset, r.id.revision);
        if (r.id == invalid && !diagnostics.errors.empty()) {
            const auto& error = diagnostics.errors.front();
            if (error == "Cannot read config.txt" || error.starts_with("Invalid config.txt near line ") ||
                error == "Missing or invalid config.chump" || error == "Malformed ACS config tag" ||
                error == "Invalid local file path" || error == "Missing or invalid kuid")
                std::fprintf(stderr, "package reason=%s\n", error.c_str());
        }
        return Fail("Package KUID does not match its directory");
    }
    bool valid = parsed && ValidateLocalScript(directory, diagnostics, root);
    if (publishing && !valid) return false;
    // Reject publication, but keep an existing bad package editable without poisoning every save.
    for (auto* field : {&r.text50, &r.text4c, &r.text6c, &r.text70, &r.text74}) {
        if (field->size() <= 0xfffe && field->find('\0') == field->npos) continue;
        if (publishing) return Fail("Invalid TDX package text");
        diagnostics.errors.emplace_back("Invalid TDX package text");
        field->clear();
        valid = false;
    }
    if (before) {
        if (unchanged) r.text4c = before->text4c; // Command 54 can explicitly clear the config keywords.
        r.text54 = before->text54;
        r.text48 = before->text48;
        r.rating = before->rating;
        r.value30 = before->value30;
        r.value40 = before->value40;
        r.flags[4] |= before->flags[4] & 0x3b;
    } else r.flags[4] |= 1; // 457126: newly constructed rows start enabled.
    if (builtin) {
        // A modified copy can overlay a builtin: keep the original location and download flags.
        r.text60 = before->text60;
        r.text64 = before->text64;
        r.flags[4] |= before->flags[4] & 0xc0;
        // A private config cannot grant permissions or remove listing restrictions on a mounted asset.
        r.flags[12] = before->flags[12];
    }
    // 459B4D: modified packages have an update time; preserve the first installation date.
    if (local) r.text68 = localName;
    if (local || !original) r.value38 = Jet::Time::TimeStamp();
    if (!r.value30 && !(r.flags[4] & 0x80)) r.value30 = r.value38 ? r.value38 : Jet::Time::TimeStamp();
    if (original) {
        r.text64 = "original";
        r.text60 = name;
        r.flags[4] |= 0x40;
    }
    r.text5c = edit;
    r.word0c = files.size;
    r.word10 = files.token;
    // 448CD1 clears availability above the supported build, even on forced path requests.
    r.flags[5] = (r.flags[5] & 1) | 0x80 | (valid ? 0 : 8) | (diagnostics.warnings.empty() ? 0 : 16);
    r.flags[13] = files.scripts;
    if (!Store(id, r, diagnostics.dependencies, diagnostics.obsolete)) return false;
    stamps[id] = files.stamp;
    return true;
}

bool LocalPackages::Scan(bool force)
{
    RepairScan scan;
    return Step(scan, force, UINT_MAX);
}

bool LocalPackages::Step(RepairScan& scan, bool force, unsigned batch)
{
    auto& found = scan.pending;
    const auto started = GetTickCount64();
    auto last = started;
    const char* phase = "index";
    KUID current = invalid;
    auto progress = [&] {
        const auto now = GetTickCount64();
        if (now - last < 5000) return;
        std::fprintf(stderr, "scan stage=%s pending=%zu elapsed_ms=%llu\n", phase, found.size(), now - started);
        last = now;
    };
    auto discover = [&] {
        std::map<std::string, KUID> edits;
        for (const auto& r : index.records) {
            if (!r.text60.empty() && !Original(r) && !SafeEdit(r.text5c)) {
                // 4A1029 / 4A1215: a lost override needs mounted metadata we cannot rebuild.
                if (!r.text68.empty() && Directory(r.id).empty()) scan.complete = false;
                continue;
            }
            if (!r.text68.empty() || Original(r) || !r.text5c.empty()) found.try_emplace(r.id);
            if (SafeEdit(r.text5c) && !edits.emplace(r.text5c, r.id).second) {
                current = r.id;
                return Fail("Duplicate editing path");
            }
        }
        // 453400 scans hash-00..hash-FF under each of the two package roots.
        for (bool local : {false, true}) {
            phase = local ? "local" : "original";
            const auto base = root / (local ? "local" : "original");
            if (!Attributes(base)) continue;
            for (unsigned i = 0; i < 256; ++i) {
                progress();
                char bucket[8];
                std::snprintf(bucket, sizeof(bucket), "hash-%02x", i);
                const auto folder = base / bucket;
                if (!Attributes(folder)) continue;
                for (const auto& entry : fs::directory_iterator(folder)) {
                    if (!(Attributes(entry.path()) & FILE_ATTRIBUTE_DIRECTORY)) continue;
                    const auto leaf = entry.path().filename().string();
                    KUID id;
                    if (!PackageID(leaf, id)) continue;
                    if (PackageName(id) != std::string(bucket) + "\\" + leaf) {
                        current = id;
                        std::fprintf(stderr, "scan bucket=%s\n", bucket);
                        return Fail("Wrong package bucket");
                    }
                    auto& slots = found[id];
                    (local ? slots.local : slots.original) = true;
                }
            }
        }
        phase = "editing";
        if (Attributes(root / "editing")) {
            for (const auto& entry : fs::directory_iterator(root / "editing")) {
                progress();
                if (!(Attributes(entry.path()) & FILE_ATTRIBUTE_DIRECTORY)) continue;
                auto name = "editing\\" + entry.path().filename().string();
                if (!SafeEdit(name)) continue;
                for (auto& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
                Contents files;
                if (!Inspect(entry.path(), files)) return Fail("Unsafe edit directory");
                KUID id;
                if (auto it = edits.find(name); it != edits.end()) id = it->second;
                else {
                    LocalConfig config;
                    ReadLocalConfig(entry.path(), config);
                    id = config.record.id;
                    if (id == invalid) continue;
                }
                auto& slot = found[id].edit;
                if (!slot.empty()) {
                    current = id;
                    return Fail("Duplicate open edits");
                }
                slot = std::move(name);
            }
        }
        scan.total = found.size();
        std::fprintf(stderr, "scan discovered=%zu elapsed_ms=%llu\n", scan.total, GetTickCount64() - started);
        return true;
    };
    const bool success = Run([&] {
        // A commit, edit or revert between ticks invalidates the captured folder choices.
        if (!scan.total || scan.generation != generation) {
            found.clear();
            scan.invalidated = false;
            if (!discover()) return false;
        }
        live = found.size() > batch;
        while (batch-- && !found.empty()) {
            const auto& [id, slots] = *found.begin();
            current = id;
            phase = slots.local ? "refresh_local" : slots.original ? "refresh_original" :
                    !slots.edit.empty() ? "refresh_editing" : "refresh_index";
            progress();
            if (!Refresh(id, slots.local, slots.original, slots.edit, force)) return false;
            found.erase(found.begin());
        }
        return true;
    }, &scan);
    scan.generation = generation;
    if (!success) {
        std::fprintf(stderr, "scan failed stage=%s pending=%zu kuid=%d:%d:%d elapsed_ms=%llu\n",
                     phase, found.size(), current.author, current.asset, current.revision, GetTickCount64() - started);
    }
    return success;
}

bool LocalPackages::Invalidate(KUID id)
{
    return Run([&] {
        const auto* r = index.Find(id);
        if (!r || !IsInstalled(*r)) return Fail("Unknown package");
        return Refresh(id, !r->text68.empty(), Original(*r), r->text5c, true);
    });
}

bool LocalPackages::Publish(const fs::path& source, KUID* installed, bool keepEdit)
{
    Contents files;
    if (!SafePath(source) || !Attributes(source)) return Fail("Unsafe installation source");
    for (auto parent = root; parent.has_relative_path(); parent = parent.parent_path())
        if (fs::equivalent(source, parent)) return Fail("Installation source contains the private root");
    if (!Walk(source, files, files.token, 0)) return Fail("Unsafe installation source");
    if (!ReadLocalConfig(source, diagnostics)) return false;
    const KUID id = diagnostics.record.id;
    if (pending && source.filename() != PackageLeaf(id)) return Fail("Content package KUID does not match its directory");
    const auto* before = index.Find(id);
    if (before && !before->text60.empty() && !Original(*before)) return Fail("Cannot replace a built-in package");
    if (before && installed && !before->text5c.empty()) return Fail("Already open for edit");
    if (!installed && (!before || !SafeEdit(before->text5c) || root / before->text5c != source))
        return Fail("Edited KUID changed");
    if (!ValidateLocalScript(source, diagnostics, root)) return false;
    const auto path = root / "local" / PackageName(id);
    if (!SafePath(path)) return Fail("Unsafe installation target");
    const bool replace = before && before->text68 == "local\\" + PackageName(id);
    if (replace != bool(Attributes(path))) return Fail("Unexpected files in package directory");
    if (replace) {
        Contents previous;
        if (!Inspect(path, previous)) return Fail("Unsafe replacement target");
        for (auto parent = source; parent.has_relative_path(); parent = parent.parent_path())
            if (fs::equivalent(path, parent)) return Fail("Source is inside the replacement target");
    }
    Change change(root);
    const auto staged = change.work / "incoming";
    fs::copy(source, staged, fs::copy_options::recursive);
    if (fs::exists(staged / "config.txt")) {
        std::string bytes;
        if (!CompileLocalConfig(staged, bytes) || !WriteConfig(staged / "config.chump", bytes))
            return Fail("Cannot compile config.txt");
        fs::remove(staged / "config.txt");
        if (!installed && (replace || Original(*before))) {
            const auto previous = replace ? path : root / "original" / PackageName(id);
            Contents original;
            if (!replace && !Inspect(previous, original)) return Fail("Unsafe original package");
            if (!fs::exists(previous / "config.txt") && !LocalAsset::StageTextures(staged, previous))
                return Fail("Cannot restore compiled textures");
        }
    }
    fs::create_directories(path.parent_path());
    if (replace) change.Move(path, change.work / "previous");
    if (!installed && !keepEdit) change.Move(source, change.work / "edit");
    change.Move(staged, path);
    if (!Refresh(id, true, before && Original(*before), keepEdit ? before->text5c : std::string{}, true, true))
        return false;
    change.Finish();
    if (installed) *installed = id;
    return true;
}

bool LocalPackages::Install(const fs::path& directory, KUID& installed)
{
    return Run([&] { return Publish(directory, &installed, false); });
}

bool LocalPackages::ImportCdp(const std::function<bool()>& operation)
{
    return Run(operation);
}

bool LocalPackages::InstallPackage(const fs::path& staged, const fs::path& target, std::span<const KUID> ids)
{
    return Run([&] {
        if (ids.empty() || target.parent_path() != root / "packages" || staged.parent_path().parent_path() != root ||
            !staged.parent_path().filename().native().starts_with(L".package-") || !SafePath(staged) ||
            !SafePath(target) || Attributes(target)) return Fail("Invalid content package paths");
        for (auto id : ids)
            if (const auto* row = index.Find(id); row && IsInstalled(*row)) return Fail("Already installed");
        PendingPackage package;
        package.rows.reserve(ids.size());
        package.updates.reserve(ids.size());
        fs::create_directory(target.parent_path());
        fs::rename(staged, target);
        // Only new local directories can be published. Leave old rows and caches untouched
        // until every file is in place and the complete dependency update has committed.
        pending = &package;
        const bool ready = Run([&] {
            for (auto id : ids) {
                KUID installed;
                if (!Publish(target / "content" / PackageLeaf(id), &installed, false)) return false;
            }
            return true;
        });
        pending = nullptr;
        bool rollbackFailed = false;
        if (ready) {
            const auto result = dependencies.ReplacePackage(package.updates);
            if (result == DependencyDatabase::PackageResult::Stored) {
                for (auto& row : package.rows)
                    reordered |= index.StorePackage(std::move(row.record), false, row.obsolete);
                changed = graphChanged = true;
                return true;
            }
            rollbackFailed = result == DependencyDatabase::PackageResult::RollbackFailed;
            Fail("Cannot store content package dependencies");
        }
        std::error_code ec;
        for (const auto& entry : package.rows) {
            const auto& row = entry.record;
            stamps.erase(row.id);
            fs::rename(root / row.text68, staged.parent_path() / PackageLeaf(row.id), ec);
            if (ec) rollbackFailed = true;
        }
        fs::rename(target, staged, ec);
        if (ec || rollbackFailed) {
            if (rollbackFailed) changed = graphChanged = true;
            std::fprintf(stderr, "Content package rollback failed: %ls\n", target.c_str());
            return Fail("Content package rollback failed; repair required");
        }
        return false;
    });
}

bool LocalPackages::Edit(KUID id, fs::path& directory)
{
    return Run([&] {
        const auto* r = index.Find(id);
        if (!r || !r->text5c.empty()) return Fail("Package missing or already open for edit");
        if (!(r->flags[12] & 8)) return Fail("Editing not permitted");
        const auto source = Directory(id);
        Contents files;
        // 4BBF60: an indexed archive member has no package yet. The host fills the empty edit.
        const bool archived = r->text60.empty() && r->text68.empty() && IsArchived(index, *r);
        if (!archived && !Inspect(source, files)) return Fail("Unsafe package directory");
        // 46BB3C: try the first 40 bytes of the display name before the 'edit ' fallback.
        auto leaf = (r->text54.empty() ? r->text50 : r->text54).substr(0, 40);
        for (auto& c : leaf) {
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != ' ') c = '_';
        }
        while (!leaf.empty() && leaf.back() == ' ') leaf.pop_back();
        const auto base = root / "editing";
        if (!SafePath(base)) return Fail("Unsafe editing root");
        fs::create_directory(base);
        if (leaf.empty() || Attributes(base / leaf)) leaf = "edit " + PackageLeaf(id);
        const auto target = base / leaf;
        if (Attributes(target)) return Fail("Editing directory exists");
        Change change(root);
        const auto staged = change.work / "incoming";
        if (archived) fs::create_directory(staged);
        else fs::copy(source, staged, fs::copy_options::recursive);
        if (!archived && !fs::exists(staged / "config.txt")) {
            std::string text;
            if (!ExportLocalConfig(staged, text) || !WriteConfig(staged / "config.txt", text))
                return Fail("Cannot export config.chump");
            if (!LocalAsset::StageTextures(staged)) return Fail("Cannot prepare editable textures");
        }
        fs::remove(staged / "config.chump");
        change.Move(staged, target);
        auto& current = index.records[r - index.records.data()];
        current.text5c = "editing\\" + leaf;
        if (!current.value30) current.value30 = Jet::Time::TimeStamp();
        change.Finish();
        directory = target;
        changed = true;
        graphChanged |= archived;
        return true;
    });
}

bool LocalPackages::AdoptEdit(KUID id, const std::string& edit)
{
    return Run([&] {
        if (!id.author || id == invalid || !SafeEdit(edit)) return Fail("Invalid new edit");
        const auto* r = index.Find(id);
        if (r && (!r->text5c.empty() || !(r->flags[12] & 8))) return Fail("Cannot open package for edit");
        if (!r || !IsInstalled(*r)) return Refresh(id, false, false, edit, true);
        // 49013C / 4BBF60: an import over existing content opens an edit, not a new installed row.
        const auto path = root / edit;
        Contents files;
        if (!Inspect(path, files) || !ReadLocalConfig(path, diagnostics) || diagnostics.record.id != id)
            return Fail("Invalid imported edit");
        auto& current = index.records[r - index.records.data()];
        current.text5c = edit;
        if (!current.value30) current.value30 = Jet::Time::TimeStamp();
        changed = true;
        return true;
    });
}

bool LocalPackages::Commit(KUID id, bool keepEdit)
{
    return Run([&] {
        const auto* r = index.Find(id);
        if (!r || !SafeEdit(r->text5c)) return Fail("Not open for edit");
        if (!(r->flags[12] & 4)) return Fail("Commit not permitted");
        return Publish(root / r->text5c, nullptr, keepEdit);
    });
}

bool LocalPackages::Revert(KUID id)
{
    return Run([&] {
        const auto* r = index.Find(id);
        if (!r || !SafeEdit(r->text5c)) return Fail("Not open for edit");
        const auto path = root / r->text5c;
        Contents files;
        if (!Inspect(path, files)) return Fail("Unsafe editing directory");
        Change change(root);
        change.Move(path, change.work / "edit");
        if (!Refresh(id, !r->text68.empty(), Original(*r), {}, false)) return false;
        change.Finish();
        return true;
    });
}

bool LocalPackages::Remove(KUID id)
{
    return Run([&] {
        const auto* r = index.Find(id);
        if (!r || !r->text5c.empty()) return Fail("Package missing or open for edit");
        // 4520FB / 4502B5: erasing even a locationless record clears its outgoing edges.
        if (!IsInstalled(*r)) return Refresh(id, false, false, {}, true);
        if (!r->text60.empty() && !Original(*r)) return Fail("Cannot restore mounted package metadata");
        const auto path = Directory(id);
        Contents files;
        if (!Inspect(path, files)) return Fail("Unsafe removal target");
        Change change(root);
        change.Move(path, change.work / "previous");
        if (!Refresh(id, false, !r->text68.empty() && Original(*r), {}, true)) return false;
        change.Finish();
        return true;
    });
}

} // namespace Trainz
