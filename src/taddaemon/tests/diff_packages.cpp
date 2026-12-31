// Optional argument: an existing stock package directory, copied into the private fixture.
#undef NDEBUG
#include "../LocalPackages.h"
#include "../AssetState.h"
#include "../DependencyDatabase.h"
#include "../LocalScript.h"

#include <windows.h>
#include <cassert>
#include <cstdio>
#include <fstream>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;
constexpr KUID parent{4, 17, 3}, child{4, 18, 0};

void Config(const fs::path& directory, const char* name, bool dependency = false, bool other = false)
{
    fs::create_directories(directory);
    std::ofstream out(directory / "config.txt", std::ios::binary);
    out << "kuid " << (other ? "<kuid:4:18>" : "<kuid2:4:17:3>") << "\n"
        << "kind \"library\"\ncategory-class \"YL\"\ntrainz-build 3.3\nusername \"" << name << "\"\n";
    if (dependency) out << "kuid-table\n{\n  part <kuid:4:18>\n}\n";
    out.close();
    assert(out.good());
}

void Exercise(const fs::path& root, const fs::path& source)
{
    AssetIndex index;
    AssetRecord builtin;
    builtin.id = {7, 42, 0};
    builtin.text64 = "builtin\\ts12a";
    builtin.text60 = "hash-2d\\kuid 7 42";
    index.records.push_back(builtin);
    index.Rebuild();
    DependencyDatabase db;
    assert(db.Open(":memory:"));
    LocalPackages packages(root, index, db);
    assert(packages.Scan() && !packages.Changed());
    assert(!packages.Remove(builtin.id) && IsInstalled(*index.Find(builtin.id)));

    const auto original = root / "original/hash-15/kuid2 4 17 3";
    Config(original, "Original");
    assert(packages.Scan() && packages.Changed());
    const auto* r = index.Find(parent);
    assert(r && r->text64 == "original" && r->text60 == "hash-15\\kuid2 4 17 3");
    assert(!IsModified(*r) && packages.Directory(parent) == original);
    WIN32_FILE_ATTRIBUTE_DATA attrs;
    assert(GetFileAttributesExW((original / "config.txt").c_str(), GetFileExInfoStandard, &attrs));
    const uint64_t ticks = (uint64_t(attrs.ftLastWriteTime.dwHighDateTime) << 32) | attrs.ftLastWriteTime.dwLowDateTime;
    assert(r->word0c == attrs.nFileSizeLow && r->word10 == ticks / 10000000 - 11644473600ULL);
    assert(packages.Scan() && !packages.Changed());

    KUID installed{};
    Config(source, std::string(65534, 'x').c_str());
    assert(packages.Install(source, installed) && index.Find(parent)->text50.size() == 65534);
    Config(source, std::string(65535, 'y').c_str(), true);
    assert(!packages.Install(source, installed) && !packages.Changed());
    assert(index.Find(parent)->text50 == std::string(65534, 'x'));
    assert(packages.Scan(true) && index.Find(parent)->text50 == std::string(65534, 'x'));
    Config(source, "My Asset", true);
    assert(!packages.Install(root / ".." / source.filename(), installed));
    assert(!LocalPackages(root / "..", index, db).Install(source, installed));
    assert(!packages.Install(root.parent_path(), installed));
    assert(packages.Install(source, installed) && installed == parent && packages.Changed());
    const auto local = root / "local/hash-15/kuid2 4 17 3";
    r = index.Find(parent);
    assert(r && IsModified(*r) && r->text68 == "local\\hash-15\\kuid2 4 17 3");
    assert(packages.Directory(parent) == local && r->text50 == "My Asset");
    assert(fs::exists(source / "config.txt") && fs::exists(local / "config.chump"));
    std::vector<KUID> edges;
    assert(db.Reverse(child, edges) && edges == std::vector<KUID>{parent});
    assert(HasMissingDependencies(index, *r) == true);
    Config(source, "Child", false, true);
    index.records[r - index.records.data()].flags[5] |= 6; // cached missing
    assert(packages.Install(source, installed) && installed == child);
    assert(HasMissingDependencies(index, *index.Find(parent)) == false);
    assert(packages.Remove(child) && !IsInstalled(*index.Find(child)));
    assert(HasMissingDependencies(index, *index.Find(parent)) == true);

    fs::path edit;
    assert(packages.Edit(parent, edit) && index.Find(parent)->text5c == "editing\\my asset");
    assert(edit == root / "editing/my asset");
    assert(fs::exists(edit / "config.txt") && !fs::exists(edit / "config.chump"));
    assert(!packages.Remove(parent) && !packages.Edit(parent, edit));
    Config(edit, "Wrong KUID", false, true);
    assert(!packages.Commit(parent) && !packages.Changed() && !packages.Diagnostics().errors.empty());
    assert(fs::exists(edit / "config.txt") && index.Find(parent)->text50 == "My Asset");
    assert(packages.Revert(parent) && !fs::exists(edit));
    assert(index.Find(parent)->text5c.empty() && index.Find(parent)->text50 == "My Asset");

    assert(packages.Edit(parent, edit));
    Config(edit, "Revised");
    std::ofstream(edit / "config.txt", std::ios::app) << "script \"Demo\"\n";
    std::ofstream(edit / "Demo.gs") << "class Demo {};";
    SetLocalScriptCompiler([](const fs::path&, std::span<const ScriptSource>, LocalConfig& config) {
        static unsigned calls = 0;
        if (++calls == 1) return true;
        config.errors.emplace_back("Final compilation failed");
        return false;
    });
    assert(!packages.Commit(parent) && !packages.Changed());
    SetLocalScriptCompiler(nullptr);
    assert(packages.Diagnostics().errors == std::vector<std::string>{"Final compilation failed"});
    assert(index.Find(parent)->text50 == "My Asset" && index.Find(parent)->text5c == "editing\\my asset");
    assert(db.Forward(parent, edges) && edges == std::vector<KUID>{child});
    LocalConfig recovered;
    assert(ReadLocalConfig(local, recovered) && recovered.record.text50 == "My Asset");
    assert(ReadLocalConfig(edit, recovered) && recovered.script == "Demo" && fs::remove(edit / "Demo.gs"));
    Config(edit, "Revised");
    std::ofstream(edit / "config.txt", std::ios::app) << "category-keyword \"default\"\n";
    fs::create_directory(edit / "nested");
    std::ofstream(edit / "nested/source.gse") << "data";
    assert(packages.Commit(parent) && !fs::exists(edit));
    assert(index.Find(parent)->text50 == "Revised" && index.Find(parent)->flags[13]);
    assert(db.Forward(parent, edges) && edges.empty());
    assert(packages.Scan() && !packages.Changed());
    assert(index.Find(parent)->text4c == "default");
    auto& revised = index.records[index.Find(parent) - index.records.data()];
    revised.text4c.clear();
    revised.BuildSearchText();
    assert(packages.Invalidate(parent) && packages.Scan(true));
    assert(index.Find(parent)->text4c.empty() && index.Find(parent)->text58 == "revised");
    fs::remove(local / "nested/source.gse");
    assert(packages.Scan() && packages.Changed() && !index.Find(parent)->flags[13]);
    Config(local, "Faulty");
    std::ofstream(local / "config.txt", std::ios::app) << "script \"missing\"\nclass \"Missing\"\n";
    assert(packages.Invalidate(parent) && packages.Changed());
    assert(IsFaulty(index, *index.Find(parent)) && !packages.Diagnostics().errors.empty());
    fs::remove(local / "config.txt");
    assert(packages.Invalidate(parent) && !IsFaulty(index, *index.Find(parent)));

    // Recover both an abandoned editing directory and a stale TDX editing pointer.
    Config(edit, "Uncommitted");
    assert(packages.Scan() && !index.Find(parent)->text5c.empty());
    fs::remove_all(edit);
    assert(packages.Scan() && index.Find(parent)->text5c.empty());
    assert(index.Find(parent)->text50 == "Revised");

    // A failed SQL update must not discard the only copy of a package.
    db.Close();
    assert(!packages.Remove(parent) && !packages.Changed());
    assert(fs::exists(local / "config.chump") && packages.Directory(parent) == local);
    assert(db.Open(":memory:"));
    assert(packages.Remove(parent) && !fs::exists(local));
    assert(packages.Directory(parent) == original && index.Find(parent)->text50 == "Original");
    fs::remove_all(original);
    assert(packages.Scan() && !IsInstalled(*index.Find(parent)));
    assert(packages.Scan() && !packages.Changed());
    // A builtin can be open for edit without a committed local override.
    const auto working = root / "editing/builtin edit";
    auto& installedBuiltin = index.records[index.Find(builtin.id) - index.records.data()];
    installedBuiltin.text5c = "editing\\builtin edit";
    installedBuiltin.text50 = "Installed";
    installedBuiltin.flags[4] = 0xc0;
    assert(db.Replace(builtin.id, std::span(&child, 1)));
    fs::create_directories(working);
    std::ofstream(working / "config.txt") << "kuid <kuid:7:42>\nusername \"Draft\"\n";
    assert(packages.Scan() && !packages.Changed() && packages.Directory(builtin.id) == working);
    assert(packages.Scan(true) && !packages.Changed() && installedBuiltin.text50 == "Installed");
    assert(db.Forward(builtin.id, edges) && edges == std::vector<KUID>{child});
    fs::remove(working / "config.txt");
    assert(packages.Scan() && packages.Directory(builtin.id) == working);
    assert(packages.Revert(builtin.id) && packages.Changed() && !fs::exists(working));
    assert(installedBuiltin.text5c.empty() && installedBuiltin.text60 == builtin.text60 &&
           installedBuiltin.text64 == builtin.text64 && !IsModified(installedBuiltin));
    assert(db.Forward(builtin.id, edges) && edges == std::vector<KUID>{child});
    installedBuiltin.text5c = "editing\\missing";
    assert(packages.Scan() && packages.Changed() && installedBuiltin.text5c.empty());
    assert(IsInstalled(installedBuiltin) && !packages.Remove(builtin.id));

    // The local path can override an existing builtin without taking ownership of its files.
    const auto overlay = root / "local/hash-15/kuid2 4 17 3";
    auto& base = index.records[index.Find(parent) - index.records.data()];
    base.text60 = "hash-15\\kuid2 4 17 3";
    base.text64 = "builtin\\ts12h";
    Config(overlay, "Overlay");
    assert(packages.Scan() && index.Find(parent)->text50 == "Overlay");
    assert(index.Find(parent)->text64 == "builtin\\ts12h" && packages.Directory(parent) == overlay);
    assert(IsInstalled(*index.Find(builtin.id)) && fs::exists(source / "config.txt"));

    const auto draft = root / "editing/draft";
    fs::create_directory(draft);
    constexpr KUID pending{4, 19, 0};
    assert(packages.AdoptEdit(pending, "editing\\draft"));
    std::ofstream(draft / "config.txt") << "kuid <kuid:4:";
    // IsFaulty only reports installed local versions, not an editing-only draft.
    assert(packages.Scan() && packages.Directory(pending) == draft && !packages.Diagnostics().errors.empty());
    assert((index.Find(pending)->flags[5] & 0x88) == 0x88 && !packages.Commit(pending));
    std::ofstream(draft / "config.txt") << "kuid <kuid:4:19>\nkind \"library\"\ncategory-class \"YL\"\n"
        << "trainz-build 3.3\nusername \"" << std::string(65535, 'x') << "\"\n";
    assert(packages.Scan() && !packages.Diagnostics().errors.empty() && index.Find(pending)->text50.empty());
    assert((index.Find(pending)->flags[5] & 0x88) == 0x88 && packages.Directory(pending) == draft);
    assert(!packages.Commit(pending) && fs::file_size(draft / "config.txt") > 65535);
    assert(packages.Revert(pending));

    // Hard links do not require the symlink privilege on NTFS.
    fs::create_hard_link(source / "config.txt", source / "another.txt");
    assert(!packages.Install(source, installed) && !packages.Changed());
    fs::remove(source / "another.txt");
    std::error_code ec;
    assert(fs::remove(root / "local/hash-16"));
    fs::create_directory_symlink(source, root / "local/hash-16", ec);
    if (!ec) {
        assert(!packages.Scan());
        assert(!packages.Install(source, installed));
        fs::remove(root / "local/hash-16");
    }
}

void Stock(const fs::path& root, const fs::path& sample)
{
    assert(sample.parent_path().filename().string().starts_with("hash-"));
    assert(sample.filename().string().starts_with("kuid"));
    const auto copy = root / "local" / sample.parent_path().filename() / sample.filename();
    fs::create_directories(copy.parent_path());
    fs::copy(sample, copy, fs::copy_options::recursive | fs::copy_options::skip_symlinks);
    AssetIndex index;
    DependencyDatabase db;
    assert(db.Open(":memory:"));
    LocalPackages packages(root, index, db);
    assert(packages.Scan() && packages.Changed() && index.records.size() == 1);
    const auto& r = index.records.front();
    assert(packages.Directory(r.id) == copy);
    std::printf("%s: %u bytes, directory stamp %08x\n", r.text68.c_str(), r.word0c, r.word10);
    LocalPackages warm(root, index, db);
    assert(warm.Scan() && !warm.Changed());
}
} // namespace

int main(int argc, char** argv)
{
    const auto lab = fs::temp_directory_path() / ("Trainz-packages-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(lab));
    assert(fs::create_directory(lab / "private"));
    Exercise(lab / "private", lab / "source");
    if (argc == 2) Stock(lab / "stock", fs::absolute(argv[1]));
    fs::remove_all(lab);
}
