#undef NDEBUG
#include "../AssetStore.h"
#include "../IndexWriter.h"
#include "../PackageTasks.h"
#include "Stream.h"
#include "TestRepair.h"

#include <windows.h>
#include <cassert>
#include <fstream>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;
constexpr KUID base{1, 21, 0}, builtin{1, 22, 0}, unflagged{1, 23, 0}, local{1, 24, 0}, original{1, 25, 0};

void Config(const fs::path& dir, KUID id, const char* name, KUID dependency)
{
    fs::create_directories(dir);
    std::ofstream out(dir / "config.txt", std::ios::binary);
    out << "kuid <kuid:1:" << id.asset << ">\nkind \"library\"\ncategory-class \"YL\"\ntrainz-build 3.3\n"
        << "username \"" << name << "\"\nkuid-table\n{\n part <kuid:1:" << dependency.asset << ">\n}\n";
    out.close();
    assert(out);
}

void Seed(const fs::path& root, AssetIndex& index)
{
    assert(fs::create_directories(root));
    index.tables.build = 61388;
    index.tables.state = 50;
    assert(WriteIndex(root / "assets.tdx", index));
    DependencyDatabase db;
    const auto sql = (root / "assets.sql").u8string();
    const KUID edge[]{base};
    assert(db.Open(reinterpret_cast<const char*>(sql.c_str())) && db.Replace(builtin, edge));
}

AssetRecord& MountedRow(AssetIndex& index, KUID id, const char* mount, const char* folder)
{
    auto& row = index.records.emplace_back();
    row.id = id;
    row.text50 = "Mounted";
    row.text64 = mount;
    row.text60 = folder;
    row.text5c = "editing\\missing " + std::to_string(id.asset);
    row.flags[4] = 0xc0;
    row.flags[5] = 0x81;
    row.rating = 3;
    return row;
}

void Edge(const AssetStore& store, KUID parent, KUID expected)
{
    std::vector<KUID> edges;
    assert(store.Index().dependencies->Forward(parent, edges) && edges == std::vector<KUID>{expected});
}

void State(AssetStore& store, unsigned expected)
{
    Jet::DynamicBuffer message, result;
    TBuffer input(message), output(result);
    assert(store.Update(5, input, output));
    output.Seek(0);
    assert(output.Read32() == expected && !output.Failed() && output.AtEnd() && store.Index().tables.state == expected);
}

void Info(AssetStore& store, KUID id, const char* name, bool editing)
{
    Jet::DynamicBuffer message, result;
    TBuffer input(message), output(result);
    input.WriteKUID(id);
    input.Write32(1);
    input.Seek(0);
    InfoQueries info;
    assert(info.Dispatch(21, 2, store, input, output));
    output.Seek(0);
    assert(output.ReadKUID() == id && output.ReadString() == name && !output.Read32() && !output.Read32());
    uint8_t flags[21];
    assert(output.Read(flags, sizeof(flags)) == sizeof(flags));
    assert(flags[3] && flags[5] && flags[9] == uint8_t(editing));
    const auto* row = store.Index().Find(id);
    assert(row && row->text50 == name && !row->text5c.empty() == editing);
}

void Queue(PackageTasks& tasks, AssetStore& store, unsigned level)
{
    Jet::DynamicBuffer message, result;
    TBuffer input(message), output(result);
    input.Write32(level);
    input.Write("\1", 1);
    input.Seek(0);
    assert(tasks.Dispatch(3, 7, store, input, output) && !output.Size());
}

float Progress(PackageTasks& tasks, AssetStore& store, std::string_view phase)
{
    Jet::DynamicBuffer message, result;
    TBuffer input(message), output(result);
    assert(tasks.Dispatch(4, 8, store, input, output));
    output.Seek(0);
    uint8_t active;
    float fraction = -1;
    assert(output.Read(&active, 1) == 1 && active == !phase.empty() && output.Read(&fraction, 4) == 4);
    if (active) assert(output.ReadString() == phase);
    else assert(!output.Read32());
    assert(output.AtEnd() && !output.Failed());
    return fraction;
}

void Levels(const fs::path& dir)
{
    const auto root = dir / "UserData", prebuilt = dir / "prebuilt";
    const auto overlay = root / "local/hash-19/kuid 1 24", installed = root / "original/hash-18/kuid 1 25";
    const auto archive = dir / "builtin/ts12a.ja";
    AssetIndex index;
    MountedRow(index, base, "base", "hash-14\\kuid 1 21");
    MountedRow(index, builtin, "builtin\\ts12a", "hash-17\\kuid 1 22");
    MountedRow(index, unflagged, "builtin\\ts12b", "hash-16\\kuid 1 23").flags[4] = 0;
    Seed(root, index);
    WriteRepairArchive(dir / "base.ja", index.records[0].text60, base);
    WriteRepairArchive(archive, index.records[1].text60, builtin);
    Config(overlay, local, "First", base);
    Config(installed, original, "Original", local);
    {
        AssetStore store(root);
        assert(store.Open(prebuilt) && !store.Dirty());
        Info(store, base, "Mounted", true);
        Info(store, builtin, "Mounted", true);
        PackageTasks tasks;
        Queue(tasks, store, 20);
        assert(Progress(tasks, store, "$tadtask_repair_start") == 0.f);
        tasks.Tick(store);
        assert(Progress(tasks, store, {}) == 0.f && store.TakeChanges() == 1);
        State(store, 50);
        Info(store, base, "Mounted", false);
        Info(store, builtin, "Mounted", true);
        Queue(tasks, store, 50);
        tasks.Tick(store);
        assert(Progress(tasks, store, {}) == 0.f && store.TakeChanges() == 0x11);
        State(store, 0);
        Info(store, builtin, "Mounted", false);
        Info(store, unflagged, "Mounted", true);
        assert(!store.Index().Find(local) && !store.Index().Find(original));
        assert(store.Dirty() == 0x11 && store.Close());
    }
    assert(fs::remove(archive));
    {
        AssetStore store(root);
        assert(store.Open(prebuilt) && !store.Dirty());
        State(store, 0);
        Info(store, base, "Mounted", false);
        Info(store, builtin, "Mounted", false);
        assert(!store.Repair(50) && store.TakeChanges() == 0x10);
        State(store, 50);
        assert(store.Repair(20) && !store.TakeChanges());
        State(store, 50);
        const auto* row = store.Index().Find(builtin);
        assert(row && row->rating == 3 && row->text60 == index.records[1].text60 && row->flags[4] == 0xc0);
        Edge(store, builtin, base);
        assert(!fs::exists(archive) && store.Close());
    }
    WriteRepairArchive(archive, index.records[1].text60, base); // Wrong ID, not a substitute for the missing member.
    {
        AssetStore store(root);
        assert(store.Open(prebuilt) && !store.Dirty());
        State(store, 50);
        assert(!store.Repair(50));
        WriteRepairArchive(archive, index.records[1].text60, builtin);
        WriteRepairArchive(dir / "builtin/8.ja", "hash-1b\\kuid 1 26", {1, 26, 0});
        assert(!store.Repair(50) && !store.Index().Find({1, 26, 0}));
        State(store, 50);
        assert(fs::remove(dir / "builtin/8.ja") && store.Repair(50));
        State(store, 0);
        // 100 includes the unflagged row, but an unavailable JA must not suppress the private pass.
        assert(!store.Repair(100));
        State(store, 100);
        Info(store, local, "First", false);
        Info(store, original, "Original", false);
        Edge(store, local, base);
        Edge(store, original, local);
        WriteRepairArchive(dir / "builtin/ts12b.ja", index.records[2].text60, unflagged);
        assert(store.Repair(100));
        State(store, 0);
        const auto file = overlay / "config.txt";
        const auto stamp = fs::last_write_time(file);
        Config(overlay, local, "Other", builtin);
        fs::last_write_time(file, stamp); // Same byte count and stamp: only the forced pass rereads it.
        assert(store.Repair(100));
        Info(store, local, "First", false);
        Edge(store, local, base);
        assert(store.Repair(150));
        Info(store, local, "Other", false);
        Edge(store, local, builtin);
        assert(fs::exists(file) && fs::remove_all(installed));
        assert(store.Repair(100));
        const auto* removed = store.Index().Find(original);
        assert(removed && removed->text60.empty() && removed->text64.empty());
        std::vector<KUID> edges;
        assert(store.Index().dependencies->Forward(original, edges) && edges.empty());
        assert(store.Close());
    }
    AssetStore reopened(root);
    assert(reopened.Open(prebuilt) && !reopened.Dirty());
    State(reopened, 0);
    Info(reopened, local, "Other", false);
    Info(reopened, builtin, "Mounted", false);
    Edge(reopened, local, builtin);
    Edge(reopened, builtin, base);
    assert(reopened.Directory(local) == overlay && !fs::exists(installed) && fs::exists(archive));
    assert(fs::remove(dir / "base.ja") && !reopened.Repair(20));
    State(reopened, 20);
    Info(reopened, base, "Mounted", false);
    WriteRepairArchive(dir / "base.ja", index.records[0].text60, base);
    assert(reopened.Repair(20));
    State(reopened, 0);
    assert(reopened.Close());
}

void MissingOverlay(const fs::path& dir)
{
    const auto root = dir / "UserData", prebuilt = dir / "prebuilt";
    AssetIndex index;
    auto& row = MountedRow(index, builtin, "builtin\\ts12a", "hash-17\\kuid 1 22");
    row.text5c.clear();
    row.text68 = "local\\" + row.text60;
    row.text50 = "Overlay";
    Seed(root, index);
    WriteRepairArchive(dir / "builtin/ts12a.ja", row.text60, builtin);
    {
        AssetStore store(root);
        assert(store.Open(prebuilt) && !store.Repair(100));
        State(store, 100);
        Info(store, builtin, "Overlay", false);
        Edge(store, builtin, base);
        assert(store.Index().Find(builtin)->text68 == row.text68 && store.Directory(builtin).empty());
        assert(store.Close());
    }
    AssetStore store(root);
    assert(store.Open(prebuilt));
    State(store, 100);
    Edge(store, builtin, base);
    Config(root / row.text68, builtin, "Restored", local);
    assert(store.Repair(150));
    State(store, 0);
    Info(store, builtin, "Restored", false);
    Edge(store, builtin, local);
    assert(store.Close());
}

void ForcedDependencies(const fs::path& dir)
{
    const auto root = dir / "UserData", prebuilt = dir / "prebuilt";
    AssetIndex index;
    auto& row = MountedRow(index, builtin, "builtin\\ts12a", "hash-17\\kuid 1 22");
    row.text5c.clear();
    row.flags[5] = 0xc5; // Cached negatives despite an absent SQL target.
    WriteRepairArchive(dir / "builtin/ts12a.ja", row.text60, builtin);
    auto& remote = index.records.emplace_back();
    remote.id = unflagged;
    remote.flags[5] = 0xe7;
    Seed(root, index);
    auto check = [](AssetStore& store, bool missing) {
        Jet::DynamicBuffer message, result;
        TBuffer input(message), output(result);
        input.WriteKUID(builtin);
        input.Write32(8);
        input.Seek(0);
        InfoQueries info;
        assert(info.Dispatch(21, 2, store, input, output));
        output.Seek(20); // KUID and three null strings.
        uint8_t flags[21];
        assert(output.Read(flags, sizeof(flags)) == sizeof(flags));
        assert(flags[12] == uint8_t(missing) && flags[13] == uint8_t(missing));
        assert(store.Index().Find(builtin)->flags[5] == (missing ? 0x81 : 0xc5));
        assert(store.Index().Find(unflagged)->flags[5] == (missing ? 0x81 : 0xe7));
        Edge(store, builtin, base);
    };
    {
        AssetStore store(root);
        assert(store.Open(prebuilt) && store.Repair(100) && store.Flush());
        check(store, false);
        assert(store.Repair(150) && store.Dirty() == 0x11);
        check(store, true);
        assert(store.Close());
    }
    AssetStore store(root);
    assert(store.Open(prebuilt) && !store.Dirty());
    check(store, true);
    assert(store.Close());
}

void CancelMounted(const fs::path& dir)
{
    const auto root = dir / "UserData", prebuilt = dir / "prebuilt";
    AssetIndex index;
    MountedRow(index, builtin, "builtin\\ts12a", "hash-17\\kuid 1 22");
    for (int i = 100; i < 135; ++i) MountedRow(index, {1, i, 0}, "builtin\\ts12a", "missing");
    Seed(root, index);
    const auto archive = dir / "builtin/ts12a.ja";
    WriteRepairArchive(archive, index.records[0].text60, builtin);
    {
        AssetStore store(root);
        assert(store.Open(prebuilt));
        PackageTasks tasks;
        Queue(tasks, store, 50);
        tasks.Tick(store);
        const auto partial = Progress(tasks, store, "$tadtask_repair_deletes");
        assert(partial > 0 && partial < 1);
        Info(store, builtin, "Mounted", false);
        State(store, 50);
        tasks.Disconnect(7);
        assert(Progress(tasks, store, "$tadtask_repair_deletes") == partial);
        Queue(tasks, store, 20);
        tasks.Tick(store);
        assert(Progress(tasks, store, {}) == 0.f && store.TakeChanges() == 1);
        State(store, 50);
        assert(fs::remove(archive) && store.Close());
    }
    AssetStore reopened(root);
    assert(reopened.Open(prebuilt) && !reopened.Dirty());
    State(reopened, 50);
    Info(reopened, builtin, "Mounted", false);
    Info(reopened, {1, 134, 0}, "Mounted", true);
    Edge(reopened, builtin, base);
    assert(reopened.Close());
}
} // namespace

int main()
{
    const auto dir = fs::temp_directory_path() / ("Trainz-repair-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(dir));
    Levels(dir / "levels");
    MissingOverlay(dir / "overlay");
    ForcedDependencies(dir / "dependencies");
    CancelMounted(dir / "cancel");
    fs::remove_all(dir);
}
