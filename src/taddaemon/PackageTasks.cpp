#include "PackageTasks.h"
#include "Acs.h"
#include "AssetState.h"
#include "AssetStore.h"
#include "IndexTasks.h"
#include "LocalScript.h"
#include "Stream.h"
#include "../jet/core/Kernel_7c/JetLzss.h"

#include <windows.h>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <set>

namespace Trainz {
namespace {
namespace fs = std::filesystem;
using View = std::string_view;
using Acs::Tag;
constexpr KUID invalid{-1, -1, 127};
constexpr uint64_t noHandle = UINT64_MAX;

bool Flag(TStream& output, uint8_t value) { return output.Write(&value, 1) == 1; }
bool Done(TStream& input) { return !input.Failed() && input.AtEnd(); }

bool Files(auto operation)
{
    try { return operation(); }
    catch (const fs::filesystem_error&) { return false; }
}

// A transaction only cleans up its own unpublished copies, never a request path.
struct Staging {
    fs::path path;
    explicit Staging(const AssetStore& store)
    {
        for (auto n = GetTickCount64(); ; ++n) {
            path = store.Root() / (".package-" + std::to_string(n));
            if (fs::create_directory(path)) break;
        }
    }
    ~Staging()
    {
        std::error_code ec;
        if (!path.empty()) fs::remove_all(path, ec);
    }
    void Publish(const fs::path& destination)
    {
        fs::rename(path, destination);
        path.clear();
    }
};

bool WriteFileBytes(const fs::path& file, View bytes)
{
    std::ofstream out(file, std::ios::binary);
    if (!bytes.empty()) out.write(bytes.data(), bytes.size());
    out.close();
    return out.good();
}

bool PlainTree(const fs::path& path)
{
    if (path.empty() || !fs::is_directory(path)) return false;
    for (fs::recursive_directory_iterator it(path), end; it != end; ++it) {
        if (it.depth() >= 64 || (GetFileAttributesW(it->path().c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        if (!it->is_directory() && (!it->is_regular_file() || it->hard_link_count() != 1)) return false;
    }
    return true;
}

std::string KuidBytes(KUID id)
{
    const unsigned words[]{(unsigned(id.author) & 0x1ffffff) | (unsigned(id.revision) << 25), unsigned(id.asset)};
    return {reinterpret_cast<const char*>(words), sizeof(words)};
}

bool Validate(const AssetStore& store, const fs::path& path, KUID expected, LocalConfig& config)
{
    return PlainTree(path) && ReadLocalConfig(path, config) &&
           (expected == invalid || expected == config.record.id) && ValidateLocalScript(path, config, store.Root());
}

// 4572B0 / 457390 return a null mount and a physical path; originals use 457470.
bool Paths(const AssetStore& store, KUID id, bool editing, TStream& output)
{
    const auto* row = store.Index().Find(id);
    if (row) {
        const auto& text = editing ? row->text5c : row->text68;
        fs::path path;
        if (!text.empty() && store.PrivatePath(text, path) && fs::is_directory(path))
            return output.WriteString({}) && output.WriteString(path.string());
        if (!editing && !row->text60.empty())
            return output.WriteString(row->text64) && output.WriteString(row->text60);
    }
    return output.WriteString({}) && output.WriteString("");
}

bool Adopt(AssetStore& store, Staging& source, KUID id, std::string name, bool importing = false)
{
    if (!id.author || id == invalid || (!importing && store.Index().Find(id))) return false;
    name.resize(std::min<size_t>(name.size(), 40));
    name = LocalAsset::Lower(name);
    for (char& c : name) if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != ' ') c = '_';
    while (!name.empty() && name.back() == ' ') name.pop_back();
    fs::path target;
    if (name.empty() || !store.PrivatePath("editing\\" + name, target) || fs::exists(target)) {
        name = "edit " + PackageLeaf(id);
        if (!store.PrivatePath("editing\\" + name, target) || fs::exists(target)) return false;
    }
    fs::create_directory(target.parent_path());
    fs::rename(source.path, target);
    if (!store.AdoptEdit(id, "editing\\" + name)) {
        const auto* row = store.Index().Find(id);
        if (!row || row->text5c.empty()) fs::rename(target, source.path);
        return false;
    }
    source.path.clear();
    return true;
}

// 4BCDF0 / 490EA6 call 4B4640(true) after publishing the already dirty row.
void RateInstalled(AssetStore& store, KUID id)
{
    auto& index = store.MutableIndex();
    index.records[index.Find(id) - index.records.data()].rating = 5;
}

// 4BCA30: bit 0 requests an initial config, bit 1 requires the local author.
bool Create(AssetStore& store, KUID& id, const std::string& name, unsigned flags)
{
    if ((flags & 2) && (store.Index().generatorAuthor == -2 ||
                        (id != invalid && store.Index().generatorAuthor != id.author))) return false;
    if (id == invalid && !IndexTasks::Generate(store, id)) return false;
    Staging stage(store);
    if ((flags & 1) && !WriteFileBytes(stage.path / "config.txt", "kuid " + Acs::KuidText(id) + "\r\nkind \"unknown\"\r\n"))
        return false;
    if (!Adopt(store, stage, id, name.empty() ? "New Asset" : name)) return false;
    RateInstalled(store, id);
    return true;
}

bool ConfigBytes(const fs::path& folder, std::string& bytes)
{
    if (fs::exists(folder / "config.txt")) return CompileLocalConfig(folder, bytes);
    return LocalAsset::ReadFileBytes(folder / "config.chump", bytes) && bytes.size() > 16 && bytes.starts_with("ACS$");
}

bool Editable(const fs::path& path, const std::string& bytes)
{
    std::string text;
    if (!fs::exists(path / "config.txt") && !LocalAsset::StageTextures(path)) return false;
    if (!WriteFileBytes(path / "config.chump", bytes) || !ExportLocalConfig(path, text) ||
        !WriteFileBytes(path / "config.txt", text)) return false;
    return fs::remove(path / "config.chump");
}

// 4BE090: mode 1 makes a new revision, except for negative authors or exhausted revisions.
bool Clone(AssetStore& store, KUID source, unsigned mode, KUID& result)
{
    const auto* row = store.Index().Find(source);
    if (!row || !(row->flags[12] & 8) || !IsLocal(store.Index(), *row)) return false;
    // 4BE694/8 test both currency bits from 4BD52F–4BD564.
    if (mode == 1 && (source.author != store.Index().generatorAuthor ||
                      !PrimaryMatchesSecondary(store.Index(), *row) || IsObsolete(store.Index(), *row))) return false;
    // 4BE0EE opens a read handle. A draft must never substitute for the committed source.
    const auto folder = InstalledPackageDirectory(store.Root(), source);
    if (row->text68.empty()) {
        if (row->text64 != "original" || folder != store.Root() / "original" / row->text60) return false;
    } else if (folder != store.Root() / row->text68) return false;
    std::string bytes;
    if (!PlainTree(folder) || !ConfigBytes(folder, bytes)) return false;
    Staging stage(store);
    fs::copy(folder, stage.path, fs::copy_options::recursive);
    if (mode == 1 && source.author >= 0 && source.revision < 127) result = {source.author, source.asset, source.revision + 1};
    else if (!IndexTasks::Generate(store, result)) return false;
    std::string body = bytes.substr(16);
    if (!Acs::SetTag(body, {"kuid", KuidBytes(result), 13})) return false;
    if (mode == 1 && (source.author != result.author || source.asset != result.asset)) {
        std::string obsolete;
        View tags = body;
        Tag tag;
        while (Acs::TakeTag(tags, tag)) if (tag.name == "obsolete-table") obsolete = tag.data;
        if (!Acs::SetTag(obsolete, {"previous", KuidBytes(source), 13}) ||
            !Acs::SetTag(body, {"obsolete-table", obsolete, 0})) return false;
    }
    bytes.resize(16);
    bytes += body;
    Acs::FinishTag(bytes, 12);
    if (!Editable(stage.path, bytes) || !Adopt(store, stage, result, row->text50)) return false;
    if (!mode) { // 4BEC07 sets the second RPC 21 attribute only for an ordinary clone.
        auto& index = store.MutableIndex();
        index.records[index.Find(result) - index.records.data()].flags[4] |= 2;
    }
    return true;
}

// 4BA173 routes a new draft through the same erasure rules as RPC 36.
bool Erasable(const AssetIndex& index, const AssetRecord& row)
{
    return !(row.flags[4] & 0xa0) && !IsArchived(index, row);
}

void EraseRow(AssetIndex& index, KUID id)
{
    index.RemoveVersion(id);
    index.records.erase(index.records.begin() + (index.Find(id) - index.records.data()));
    index.Rebuild();
}

// 4B9EF9 / 4BA1F0: "unchanged only" must not discard an edited file, even at identical size.
bool SameFiles(const fs::path& a, const fs::path& b, bool editing = false)
{
    if (!PlainTree(a) || !PlainTree(b)) return false;
    std::string first, second;
    if (!ConfigBytes(a, first) || !ConfigBytes(b, second) || first != second) return false;
    const bool exported = editing && !fs::exists(b / "config.txt");
    auto includes = [exported](const fs::path& dir, const fs::path& other, bool compare) {
        for (const auto& entry : fs::recursive_directory_iterator(dir)) {
            const auto leaf = entry.path().lexically_relative(dir);
            if (leaf == "config.txt") continue;
            if (leaf == "config.chump") {
                // 4BA018 skips compilation if a chump already exists. Do not ignore that second file.
                if (fs::exists(dir / "config.txt") && !LocalAsset::SameFile(entry.path(), other / leaf)) return false;
                continue;
            }
            const auto copy = other / leaf;
            if (entry.is_directory()) {
                if (!fs::is_directory(copy)) return false;
                continue;
            }
            if (exported && !compare && LocalAsset::DerivedTexture(entry.path())) {
                if (fs::exists(copy)) return false;
                continue;
            }
            if (!fs::is_regular_file(copy) || entry.file_size() != fs::file_size(copy)) return false;
            if (compare && !LocalAsset::SameFile(entry.path(), copy)) return false;
        }
        return true;
    };
    return includes(a, b, true) && includes(b, a, false);
}

bool Install(AssetStore& store, const fs::path& path, unsigned flags, bool prompt, KUID& id)
{
    LocalConfig config;
    if (!Validate(store, path, invalid, config)) return false;
    const auto* before = store.Index().Find(config.record.id);
    if (before) {
        if (!(before->flags[12] & 8) || !before->text5c.empty()) return false;
        if (IsInstalled(*before)) {
            if (prompt) return false;
            // 48FD1B/48FD2F → 4900B5: an installed conflict always clears auto-commit.
            flags &= ~2u;
        } else if ((flags & 2) && !(before->flags[12] & 4)) return false;
    }
    // 490DB1 selects commit vs leaving the imported asset in editing.
    if (flags & 2) {
        if (!store.Install(path, id)) return false;
    } else {
        Staging stage(store);
        fs::copy(path, stage.path, fs::copy_options::recursive);
        if (!fs::exists(stage.path / "config.txt")) {
            std::string bytes;
            if (!ConfigBytes(stage.path, bytes) || !Editable(stage.path, bytes)) return false;
        }
        id = config.record.id;
        if (!Adopt(store, stage, id, config.record.text50, true)) return false;
    }
    RateInstalled(store, id);
    return true;
}

bool SafeName(View name)
{
    if (name.empty() || name.ends_with('.') || name.ends_with(' ') || name.find_first_of("\\/:*?\"<>|") != name.npos ||
        std::any_of(name.begin(), name.end(), [](unsigned char ch) { return ch < 32 || ch >= 127; })) return false;
    auto base = LocalAsset::Lower(name.substr(0, name.find('.')));
    while (!base.empty() && base.back() == ' ') base.pop_back();
    return !base.empty() && base != "nul" && base != "aux" && base != "prn" && base != "con" &&
           base != "conin$" && base != "conout$" && !(base.size() == 4 && (base.starts_with("com") || base.starts_with("lpt")) &&
               base[3] >= '0' && base[3] <= '9');
}

// 4864E0 / 484600: each file is compressed separately. Do not follow reference-file entries.
bool Extract(const fs::path& folder, View files, bool compressed, unsigned& budget, unsigned depth = 0)
{
    if (depth > 64) return false;
    while (!files.empty()) {
        Tag tag;
        if (!Acs::TakeTag(files, tag) || !SafeName(tag.name)) return false;
        const auto path = folder / tag.name;
        if (fs::exists(path)) return false;
        if (!tag.type) {
            if (!fs::create_directory(path) || !Extract(path, tag.data, compressed, budget, depth + 1)) return false;
            continue;
        }
        if (tag.type != 4) return false;
        View bytes = tag.data;
        std::vector<uint8_t> plain;
        if (compressed) {
            unsigned expected;
            if (bytes.size() < 4) return false;
            std::memcpy(&expected, bytes.data(), 4);
            bytes.remove_prefix(4);
            if (expected > budget || expected > 64 * 1024 * 1024) return false;
            if (!bytes.empty() && !Jet::JetLzss::Decompress(reinterpret_cast<const uint8_t*>(bytes.data()),
                    static_cast<unsigned>(bytes.size()), plain, expected)) return false;
            if (plain.size() != expected) return false;
            bytes = expected ? View(reinterpret_cast<const char*>(plain.data()), expected) : View{};
        }
        if (bytes.size() > budget || !WriteFileBytes(path, bytes)) return false;
        budget -= static_cast<unsigned>(bytes.size());
    }
    return true;
}

Tag Field(View body, View name)
{
    Tag tag;
    while (Acs::TakeTag(body, tag)) if (tag.name == name) return tag;
    return {};
}

bool Manifest(const fs::path& folder, std::string& bytes, bool& built)
{
    if (!PlainTree(folder) || !CompileLocalConfig(folder, bytes)) return false;
    const auto body = View(bytes).substr(16);
    if (Acs::TagText(Field(body, "kind")) != "content-package" ||
        Acs::TagText(Field(body, "target-platform")) != "desktop") return false;
    built = Acs::TagWord(Field(Field(body, "target-build-versions").data, "61388"), 0) != 0;
    return true;
}

bool PackageAssets(const AssetStore& store, const fs::path& folder, View bytes, std::vector<KUID>& ids)
{
    View assets = Field(bytes.substr(16), "assets").data;
    std::set<KUID, KUIDLess> seen;
    while (!assets.empty()) {
        Tag entry;
        if (!Acs::TakeTag(assets, entry) || entry.type) return false;
        const auto id = Acs::TagKUID(Field(entry.data, "kuid").data);
        if (id == invalid || !seen.insert(id).second) return false;
        LocalConfig config;
        if (!Validate(store, folder / "content" / PackageLeaf(id), id, config) || !config.script.empty()) return false;
        ids.push_back(id);
    }
    return !ids.empty();
}

bool InstallPackage(AssetStore& store, const fs::path& folder, View identifier)
{
    fs::path target;
    if (!SafeName(identifier) || LocalAsset::Lower(identifier) != identifier ||
        !store.PrivatePath("packages\\" + std::string(identifier), target) || fs::exists(target)) return false;
    std::string bytes;
    std::vector<KUID> ids;
    bool built;
    if (!Manifest(folder, bytes, built) || !built || !PackageAssets(store, folder, bytes, ids)) return false;
    return store.InstallPackage(folder, target, ids);
}

bool ExtractFiles(const fs::path& folder, View body, unsigned& budget)
{
    const auto compression = Acs::TagText(Field(body, "compression"));
    const auto files = Field(body, "files");
    return (compression.empty() || compression == "LZSS") && !files.name.empty() && !files.type &&
           fs::create_directory(folder) && Extract(folder, files.data, !compression.empty(), budget);
}

// 483A80 / 492C10: archive v1 has parallel contents-table and assets containers.
unsigned InstallCdp(AssetStore& store, const fs::path& path, unsigned flags, bool prompt, bool package)
{
    std::string bytes;
    if (!LocalAsset::ReadFileBytes(path, bytes)) return 0;
    Jet::DynamicBuffer source(bytes.data(), static_cast<unsigned>(bytes.size()), true);
    TBuffer input(source);
    IndexTree tree;
    if (!Acs::ReadTree(input, tree) || !Done(input) || LocalAsset::Lower(Acs::TagText(Field(tree.data, "kind"))) != "archive" ||
        Acs::TagWord(Field(tree.data, "package-version"), 0) != 1) return 0;
    const auto contents = Field(tree.data, "contents-table"), assets = Field(tree.data, "assets");
    if (contents.type || assets.type || contents.data.empty() || assets.data.empty()) return 0;
    const auto identifier = Acs::TagText(Field(tree.data, "package-identifier"));
    if (package != !identifier.empty()) return 0;
    View table = contents.data, entries = assets.data;
    Staging stage(store);
    std::vector<fs::path> staged;
    unsigned budget = 256 * 1024 * 1024;
    while (!entries.empty()) {
        Tag entry, item;
        if (!Acs::TakeTag(entries, entry) || entry.type || !Acs::TakeTag(table, item) ||
            staged.size() >= 4096 || (package && !entries.empty())) return 0;
        const auto folder = stage.path / std::to_string(staged.size());
        if (package) return table.empty() && ExtractFiles(folder, entry.data, budget) && InstallPackage(store, folder, identifier);
        const auto expected = Acs::TagKUID(item.data);
        if (item.type != 13 || !PackageTasks::UnpackMember(store, folder, entry.data, expected, budget))
            return 0;
        staged.push_back(folder);
    }
    if (!table.empty()) return 0;
    unsigned count = 0;
    const bool ok = store.ImportCdp([&] {
        for (const auto& folder : staged) {
            KUID id;
            if (Install(store, folder, flags, prompt, id)) ++count;
        }
        return count != 0;
    });
    return ok ? count : 0;
}

// 496170 / 491A70: content/<kuid>, config.txt and the build-specific script library directory.
bool Build(AssetStore& store, const fs::path& path, const std::string& platform, std::vector<KUID>& ids)
{
    if (platform != "desktop" || ids.empty() || fs::exists(path) || !fs::is_directory(path.parent_path())) return false;
    Staging stage(store);
    fs::create_directory(stage.path / "content");
    fs::create_directory(stage.path / "asset-libraries-61388");
    std::string manifest = "kind \"content-package\"\r\ntarget-platform \"desktop\"\r\ntarget-build-versions\r\n{\r\n  61388 1\r\n}\r\nassets\r\n{\r\n";
    std::set<KUID, KUIDLess> included(ids.begin(), ids.end());
    unsigned ordinal = 0;
    for (size_t i = 0; i < ids.size(); ++i) {
        const auto id = ids[i];
        const auto* row = store.Index().Find(id);
        if (!row || !row->text5c.empty() || IsObsolete(store.Index(), *row) || IsFaulty(store.Index(), *row)) return false;
        const auto source = store.Directory(id);
        LocalConfig config;
        if (!Validate(store, source, id, config) || !config.script.empty()) return false;
        for (auto dep : config.dependencies) {
            dep = ResolveSecondary(store.Index(), dep);
            const auto* child = store.Index().Find(dep);
            if (!child || !IsInstalled(*child)) return false;
            if (!(child->flags[4] & 0x80) && included.insert(dep).second) ids.push_back(dep);
        }
        const auto destination = stage.path / "content" / PackageLeaf(id);
        fs::copy(source, destination, fs::copy_options::recursive);
        if (fs::exists(destination / "config.txt")) {
            std::string compiled;
            if (!CompileLocalConfig(destination, compiled) || !WriteFileBytes(destination / "config.chump", compiled)) return false;
            fs::remove(destination / "config.txt");
        }
        manifest += "  " + std::to_string(ordinal++) + "\r\n  {\r\n    kuid " + Acs::KuidText(id) + "\r\n    filehash " +
                    std::to_string(static_cast<int>(row->word10)) + "\r\n  }\r\n";
    }
    manifest += "}\r\n";
    if (!WriteFileBytes(stage.path / "config.txt", manifest)) return false;
    stage.Publish(path);
    return true;
}

bool CompilePackage(AssetStore& store, const fs::path& path)
{
    std::string bytes;
    bool built;
    if (!Manifest(path, bytes, built)) return false;
    if (built) return true; // 4950C3 -> 496147: already compiled, before visiting any members.
    std::vector<KUID> ids;
    if (fs::exists(path / "asset-libraries-61388") || !PackageAssets(store, path, bytes, ids)) return false;
    // Edit the typed manifest, not an arbitrary matching token in a comment or nested value.
    Staging stage(store);
    std::string body = bytes.substr(16);
    std::string versions(Field(body, "target-build-versions").data);
    if (!Acs::SetTag(versions, {"61388", View("\1\0\0\0", 4), 1}) || !Acs::SetTag(body, {"target-build-versions", versions, 0})) return false;
    bytes.resize(16);
    bytes += body;
    Acs::FinishTag(bytes, 12);
    if (!Editable(stage.path, bytes)) return false;
    const auto folder = path / "asset-libraries-61388";
    if (!fs::create_directory(folder)) return false;
    std::error_code error;
    fs::rename(stage.path / "config.txt", path / "config.txt", error);
    if (error) fs::remove(folder);
    return !error;
}
} // namespace

bool PackageTasks::UnpackMember(const AssetStore& store, const fs::path& folder, View body, KUID expected, unsigned& budget)
{
    const auto id = Field(body, "kuid");
    fs::path staging;
    if (expected == invalid || id.type != 13 || Acs::TagKUID(id.data) != expected ||
        !store.PrivatePath(folder.string(), staging) || !ExtractFiles(staging, body, budget) ||
        fs::exists(staging / "config.txt") || fs::exists(staging / "config.chump")) return false;
    std::string config("ACS$\1\0\0\0\0\0\0\0\0\0\0\0", 16);
    while (!body.empty()) {
        const auto before = body;
        Tag field;
        if (!Acs::TakeTag(body, field)) return false;
        if (field.name != "compression" && field.name != "files" && field.name != "dsid" && field.name != "folder-icon")
            config.append(before.substr(0, before.size() - body.size()));
    }
    Acs::FinishTag(config, 12);
    LocalConfig checked;
    return WriteFileBytes(staging / "config.chump", config) && Validate(store, staging, expected, checked);
}

struct PackageTasks::Repair {
    unsigned level;
    LocalPackages::RepairScan scan;
};

PackageTasks::PackageTasks() = default;
PackageTasks::~PackageTasks() = default;

void PackageTasks::Tick(AssetStore& store)
{
    if (!repair) return;
    const int level = int(repair->level);
    const bool ok = store.RepairStep(repair->scan, level);
    if (ok && repair->scan.More()) return;
    store.FinishRepair(level, ok);
    repair.reset();
}

void PackageTasks::Disconnect(unsigned connection)
{
    std::erase_if(handles, [=](const auto& entry) { return entry.first >> 32 == connection; });
}

bool PackageTasks::ValidationPath(const AssetStore& store, const AssetRecord& row,
                                  std::string& package, std::string& path, bool installed)
{
    // 476C4C / 4BBFEC / 4BC805: validate through the same edit or read gate as an open.
    const bool editing = !installed && !row.text5c.empty();
    if (editing ? !(row.flags[12] & 8) : !IsLocal(store.Index(), row)) return false;
    if (editing || !row.text68.empty()) {
        package = editing ? "editing" : "local";
        const auto& relative = editing ? row.text5c : row.text68;
        if (!relative.starts_with(package + "\\")) return false;
        path = relative.substr(package.size() + 1);
    } else {
        package = row.text64;
        path = row.text60;
    }
    if (path.empty() || path.size() >= MAX_PATH || path.front() == '\\' || path.front() == '/' ||
        path.find_first_of(":*?") != path.npos || path.find("..") != path.npos || path.find('\0') != path.npos)
        return false;
    if (package == "local" || package == "editing" || package == "original") {
        fs::path folder;
        return store.PrivatePath(package + "\\" + path, folder) && Files([&] { return PlainTree(folder); });
    }
    if (package != "base" && package != "data" &&
        !(package.starts_with("builtin\\") && SafeName(View(package).substr(8)))) return false;
    const auto archive = store.GameRoot() / (package + ".ja");
    return !(GetFileAttributesW(archive.parent_path().c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) &&
           !(GetFileAttributesW(archive.c_str()) & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}

bool PackageTasks::Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output)
{
    if (cmd == 3) {
        const auto level = input.Read32();
        uint8_t user;
        if (input.Read(&user, 1) != 1 || !Done(input)) return false;
        // 4B60A0 replaces the global task; 472540 releases handles, not the repair, on disconnect.
        repair = std::make_unique<Repair>();
        repair->level = level;
        return true;
    }
    if (cmd == 4) {
        const float fraction = repair ? repair->scan.Progress() : 0.f;
        const View phase = !repair ? View{} : repair->scan.CheckingMounted() ? "$tadtask_repair_deletes" :
                           repair->scan.total ? "$tadtask_repair_changes" : "$tadtask_repair_start";
        return Done(input) && Flag(output, repair != nullptr) && output.Write(&fraction, 4) == 4 && output.WriteString(phase);
    }
    if (cmd == 30 || cmd == 35) {
        const auto requested = input.ReadKUID();
        auto id = requested;
        uint8_t edit = 1;
        std::string name;
        unsigned flags = 0;
        if (cmd == 35) {
            if (!Acs::ReadText(input, name)) return false;
            flags = input.Read32();
        } else if (input.Read(&edit, 1) != 1) return false;
        if (!Done(input)) return false;
        uint64_t value = noHandle;
        const bool ok = handles.size() < 65536 && Files([&] {
            if (cmd == 35) return Create(store, id, name, flags);
            const auto* row = store.Index().Find(id);
            if (!row) return false;
            if (!edit) return IsLocal(store.Index(), *row) && (!row->text60.empty() || !store.Directory(id).empty());
            if (!(row->flags[12] & 8)) return false;
            fs::path path;
            if (!row->text5c.empty()) return store.PrivatePath(row->text5c, path) && fs::is_directory(path);
            return store.Edit(id, path);
        });
        if (ok) {
            // 4688E0 / 4684A0: the upper word is the owning connection, not a pointer.
            do { value = (uint64_t(connection) << 32) | ++serial; }
            while (!serial || value == noHandle || handles.contains(value));
            handles.emplace(value, Handle{id, edit != 0});
        }
        // 45F2A4 skips the KUID replacement on failure, not the write at 45F33F.
        return output.Write(&value, 8) == 8 && (cmd != 35 || output.WriteKUID(ok ? id : requested) == 4) &&
               Paths(store, ok ? id : invalid, edit != 0, output) && !output.Failed();
    }
    if (cmd >= 31 && cmd <= 34) {
        uint64_t value;
        if (input.Read(&value, 8) != 8) return false;
        const auto flags = cmd >= 33 ? input.Read32() : 0;
        if (!Done(input)) return false;
        const auto it = value >> 32 == connection ? handles.find(value) : handles.end();
        const auto handle = it == handles.end() ? Handle{invalid, false} : it->second;
        if (cmd == 31) {
            if (it != handles.end()) handles.erase(it);
            return true;
        }
        if (cmd == 32) return Paths(store, handle.id, handle.editing, output);
        const auto* row = store.Index().Find(handle.id);
        bool ok = false;
        bool reverted = false;
        if (cmd == 34) {
            ok = handle.editing && row && (row->flags[12] & 4) && store.Commit(handle.id, (flags & 1) != 0);
        } else if (row) {
            // 4B9E6F / 4BA1C1 distinguish edits, new assets and overlays of originals.
            if (!row->text5c.empty()) {
                const bool existing = !row->text68.empty() || !row->text60.empty();
                const bool erase = !existing && Erasable(store.Index(), *row);
                // 44CE88 rejects a zero-row TDX. Do not lose the last draft before save.
                if (erase && store.Index().records.size() == 1) return Flag(output, 0);
                ok = handle.editing && (flags & (existing ? 1 : 2)) && Files([&] {
                    if (flags & 8) {
                        fs::path edit, source;
                        if (!store.PrivatePath(row->text5c, edit)) return false;
                        if (!row->text68.empty()) {
                            if (!store.PrivatePath(row->text68, source)) return false;
                        } else if (row->text64 != "original" || !store.PrivatePath("original\\" + row->text60, source)) return false;
                        if (!SameFiles(edit, source, true)) return false;
                    }
                    return store.Revert(handle.id);
                });
                if (!ok) return Flag(output, 0);
                if (erase) {
                    EraseRow(store.MutableIndex(), handle.id);
                    std::erase_if(handles, [&](const auto& entry) { return entry.second.id == handle.id; });
                    return Flag(output, 1);
                }
                reverted = true;
                row = store.Index().Find(handle.id);
            }
            // 4BA1A9 continues after disposing the draft, even if the overlay comparison fails.
            if ((flags & 4) && !row->text68.empty() && !row->text60.empty()) {
                ok = Files([&] {
                    fs::path local, source;
                    if ((flags & 8) && (row->text64 != "original" || !store.PrivatePath(row->text68, local) ||
                        !store.PrivatePath("original\\" + row->text60, source) || !SameFiles(local, source))) return false;
                    return store.Remove(handle.id);
                });
            }
        }
        // 4B9D56 downgrades the committing handle. Other editors still own a retained draft.
        if (ok && cmd == 34 && (flags & 1)) it->second.editing = false;
        else if (ok || reverted) for (auto& [key, other] : handles) if (other.id == handle.id) other.editing = false;
        // 4B9B3D reports failure to dispose of the edit separately. Our publisher moves it before success.
        return Flag(output, ok) && (cmd != 34 || Flag(output, 0));
    }
    if (cmd == 36 || cmd == 41 || cmd == 49 || cmd == 62) {
        const auto id = input.ReadKUID();
        uint8_t erase = 0;
        if (cmd == 36 && input.Read(&erase, 1) != 1) return false;
        const auto word = cmd == 41 || cmd == 49 ? input.Read32() : 0;
        if (!Done(input)) return false;
        const auto* row = store.Index().Find(id);
        if (cmd == 36) {
            if (!row || std::any_of(handles.begin(), handles.end(), [&](const auto& h) { return h.second.id == id; }))
                return Flag(output, 0);
            const bool eraseRow = erase && Erasable(store.Index(), *row);
            if (eraseRow && store.Index().records.size() == 1) return Flag(output, 0);
            // 4B8879/4B8B32: even a hit without locations can be erased, including its SQL edges.
            if (!IsInstalled(*row)) {
                if (eraseRow) {
                    if (!store.Remove(id)) return Flag(output, 0);
                    EraseRow(store.MutableIndex(), id);
                }
                return Flag(output, 1);
            }
            bool removed = false;
            if (!row->text5c.empty()) {
                removed = store.Revert(id);
                if (!removed) return Flag(output, 0);
            }
            while (!store.Directory(id).empty()) {
                if (!store.Remove(id)) return Flag(output, 0);
                removed = true;
            }
            row = store.Index().Find(id);
            if (removed && eraseRow && !IsInstalled(*row)) EraseRow(store.MutableIndex(), id);
            return Flag(output, removed);
        }
        if (cmd == 49) {
            KUID result = invalid;
            if (!Files([&] { return Clone(store, id, word, result); })) result = invalid;
            return output.WriteKUID(result) == 4 && !output.Failed();
        }
        if (!row) return true;
        auto& record = store.MutableIndex().records[row - store.Index().records.data()];
        if (cmd == 41) {
            // 4B48E2 skips the assignment for known sizes, but not the change mask.
            if (record.word0c == UINT32_MAX) record.word0c = word;
            return store.MarkRowDirty(record, 2);
        }
        if (record.flags[5] & 8) return true;
        record.flags[5] |= 8;
        InvalidateDependencies(store.MutableIndex());
        return store.MarkDirty(2);
    }
    if (cmd != 39 && cmd != 40 && cmd != 61 && cmd != 63 && cmd != 64 && cmd != 65) return false;
    std::string mount, name;
    if ((cmd == 61 || cmd == 64) && !Acs::ReadText(input, mount)) return false;
    if (!Acs::ReadText(input, name)) return false;
    if (cmd == 39 || cmd == 40) {
        const auto flags = input.Read32();
        uint8_t prompt;
        if (input.Read(&prompt, 1) != 1 || !Done(input)) return false;
        KUID id = invalid;
        unsigned count = 0;
        const bool success = Files([&] {
            fs::path path;
            if (!store.PrivatePath(name, path)) return false;
            if (cmd == 39) return Install(store, path, flags, prompt != 0, id);
            count = InstallCdp(store, path, flags, prompt != 0, false);
            return count != 0;
        });
        return (cmd == 39 ? output.WriteKUID(success ? id : invalid) == 4 : output.Write32(count) == 4) &&
               Flag(output, 0) && !output.Failed();
    }
    std::vector<KUID> ids;
    std::vector<std::string> required;
    if (cmd == 61) {
        const unsigned count = input.Read32();
        if (input.Failed() || count > (input.Size() - input.Position()) / 8) return false;
        for (unsigned i = 0; i < count; ++i) ids.push_back(input.ReadKUID());
        const auto packages = input.Read32();
        if (input.Failed() || packages > (input.Size() - input.Position()) / 4) return false;
        for (unsigned i = 0; i < packages; ++i) if (!Acs::ReadText(input, required.emplace_back())) return false;
    }
    if (!Done(input)) return false;
    return Flag(output, Files([&] {
        fs::path path;
        if (cmd == 64 && !mount.empty()) {
            if ((mount != "local" && mount != "editing" && mount != "original") || name.empty() ||
                name.front() == '/' || name.front() == '\\' || name.find(':') != name.npos) return false;
            if (name.ends_with('/') || name.ends_with('\\')) name.pop_back();
            if (name.empty()) return false;
            name = mount + "\\" + name;
        }
        if (!store.PrivatePath(name, path)) return false;
        if (cmd == 65) return InstallCdp(store, path, 0, false, true) != 0;
        if (cmd == 63) return CompilePackage(store, path);
        if (cmd == 64) {
            LocalConfig config;
            return Validate(store, path, invalid, config) && (config.script.empty() || config.scriptCompiled);
        }
        for (const auto& package : required) {
            fs::path dependency;
            if (!SafeName(package) || !store.PrivatePath("packages\\" + package, dependency) || !fs::is_directory(dependency)) return false;
        }
        return Build(store, path, LocalAsset::Lower(mount), ids);
    }));
}

} // namespace Trainz
