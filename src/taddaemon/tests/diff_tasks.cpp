#undef NDEBUG
#include "../Acs.h"
#include "../AssetState.h"
#include "../AssetStore.h"
#include "../IndexWriter.h"
#include "../InfoQueries.h"
#include "../PackageTasks.h"
#include "Stream.h"
#include "TestResources.h"
#include "../../jet/core/Kernel_7c/JetLzss.h"

#include <windows.h>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>

namespace fs = std::filesystem;
using namespace Trainz;
namespace {
constexpr KUID asset{123, 10, 0}, missing{123, 99, 0}, invalid{-1, -1, 127};

struct Client {
    PackageTasks& tasks;
    AssetStore& store;
    unsigned number;
    Jet::DynamicBuffer request, reply;
    TBuffer in{request}, out{reply};

    void Send(unsigned command, bool accepted = true)
    {
        request.Rewind();
        out.Clean();
        TBuffer input(request); // A stream error is sticky, but belongs to just this transaction.
        const auto actual = tasks.Dispatch(command, number, store, input, out);
        if (actual != accepted) std::fprintf(stderr, "Unexpected dispatch result for %u\n", command);
        assert(actual == accepted);
        assert(!out.Failed() && (accepted || !out.Size()));
        if (command == 31 || command == 41 || command == 62) assert(!out.Size());
        reply.Rewind();
        in.Clean();
    }
    void Byte(uint8_t b) { assert(in.Write(&b, 1) == 1); }
    uint8_t Result()
    {
        uint8_t b;
        assert(out.Read(&b, 1) == 1);
        return b;
    }
    void Queue(unsigned level)
    {
        in.Write32(level); Byte(1); Send(3);
        assert(out.AtEnd());
    }
    float Repair(std::string_view phase = {})
    {
        Send(4);
        float value;
        assert(Result() == uint8_t(!phase.empty()));
        assert(out.Read(&value, 4) == 4);
        if (phase.empty()) assert(out.Read32() == 0);
        else assert(out.ReadString() == phase);
        assert(!out.Failed() && out.AtEnd());
        return value;
    }
    uint64_t Open(KUID id, bool editing, fs::path& path, std::string_view mount = {})
    {
        in.WriteKUID(id); Byte(editing); Send(30);
        uint64_t handle;
        assert(out.Read(&handle, 8) == 8 && out.ReadString() == mount);
        path = out.ReadString();
        assert(!out.Failed() && out.AtEnd());
        return handle;
    }
    void Handle(unsigned cmd, uint64_t value, unsigned flags = 0)
    {
        in.Write(&value, 8);
        if (cmd >= 33) in.Write32(flags);
        Send(cmd);
        if (cmd == 33) assert(out.Size() == 1);
        if (cmd == 34) assert(out.Size() == 2);
    }
    fs::path Path(uint64_t value, std::string_view mount = {})
    {
        Handle(32, value);
        assert(out.ReadString() == mount);
        fs::path path = out.ReadString();
        assert(!out.Failed() && out.AtEnd());
        return path;
    }
    void Import(unsigned command, std::string_view path, unsigned flags)
    {
        in.WriteString(path); in.Write32(flags); Byte(0); Send(command);
        assert(out.Size() == (command == 39 ? 9 : 5));
    }
};

void Config(const fs::path& dir, unsigned id, const char* prefix = "Example ")
{
    fs::create_directories(dir);
    std::ofstream(dir / "config.txt") << "kuid <kuid:123:" << id << ">\nkind \"scenery\"\nusername \"" << prefix << id
        << "\"\ntrainz-build 3.7\ncategory-class \"BR\"\nmesh-table { default { mesh \"house.im\" } }\n"
           "thumbnails { 0 { image \"house.bmp\" width 4 height 2 } }\n";
    WriteTestResources(dir, "house");
}

void WriteArchive(const fs::path& path, std::string_view table, std::string_view entries, bool package = false)
{
    using namespace std::literals;
    IndexTree tree;
    assert(Acs::SetTag(tree.data, {"kind", "archive\0"sv, 3}));
    assert(Acs::SetTag(tree.data, {"package-version", "\1\0\0\0"sv, 1}));
    if (package) assert(Acs::SetTag(tree.data, {"package-identifier", "batch\0"sv, 3}));
    assert(Acs::SetTag(tree.data, {"contents-table", table, 0}) && Acs::SetTag(tree.data, {"assets", entries, 0}));
    Jet::DynamicBuffer bytes;
    TBuffer out(bytes);
    assert(Acs::WriteTree(out, tree));
    std::ofstream(path, std::ios::binary).write(static_cast<const char*>(bytes.GetData()), bytes.GetSize());
}

void Archive(const fs::path& path, std::string_view filename, unsigned expected, unsigned count = 1)
{
    using namespace std::literals;
    const std::string content(512, 'a');
    auto compressed = Jet::JetLzss::Compress(reinterpret_cast<const uint8_t*>(content.data()), 512, 9);
    std::string packed(reinterpret_cast<const char*>(&expected), 4);
    packed.append(reinterpret_cast<const char*>(compressed.data()), compressed.size());
    std::string files, item, table, entries;
    std::string id("\x7b\0\0\0\x14\0\0\0", 8);
    assert(Acs::SetTag(files, {filename, packed, 4}));
    assert(Acs::SetTag(item, {"kind", "scenery\0"sv, 3}));
    assert(Acs::SetTag(item, {"compression", "LZSS\0"sv, 3}) && Acs::SetTag(item, {"files", files, 0}));
    for (unsigned i = 0; i < count; ++i, ++id[4]) {
        const auto key = std::to_string(i);
        assert(Acs::SetTag(item, {"kuid", id, 13}));
        assert(Acs::SetTag(table, {key, id, 13}) && Acs::SetTag(entries, {key, item, 0}));
    }
    WriteArchive(path, table, entries);
}

void ContentPackage(const fs::path& path, KUID first, KUID second)
{
    std::string manifest = "kind \"content-package\"\ntarget-platform \"desktop\"\n"
                           "target-build-versions { 61388 1 }\nassets\n{\n";
    std::string content, files, item, table, entries;
    for (auto id : {first, second}) {
        const auto number = std::to_string(id.asset);
        const auto kuid = "kuid <kuid:123:" + number + ">";
        manifest += number + " { " + kuid + " }\n";
        const auto config = kuid + "\nkind \"library\"\ncategory-class \"YL\"\ntrainz-build 3.3\n"
                            "username \"Example " + number + "\"\nkuid-table { part <kuid:123:1> }\n";
        std::string member;
        assert(Acs::SetTag(member, {"config.txt", config, 4}));
        assert(Acs::SetTag(content, {PackageLeaf(id), member, 0}));
    }
    manifest += "}\n";
    assert(Acs::SetTag(files, {"config.txt", manifest, 4}) && Acs::SetTag(files, {"content", content, 0}));
    assert(Acs::SetTag(item, {"files", files, 0}));
    assert(Acs::SetTag(table, {"0", {}, 0}) && Acs::SetTag(entries, {"0", item, 0}));
    WriteArchive(path, table, entries, true);
}

void PackageBatch(const fs::path& root)
{
    constexpr KUID prior{123, 21, 0}, fresh{123, 22, 0}, second{123, 23, 0}, other{123, 1, 0};
    assert(fs::create_directory(root));
    AssetIndex seed;
    seed.tables.build = 61388;
    for (auto id : {prior, other}) {
        auto& row = seed.records.emplace_back();
        row.id = id;
        row.text50 = id == prior ? "Previous" : "Other";
        row.flags[6] = 4;
        row.text4c = "keywords";
        row.flags[5] = 0xc6;
        row.rating = 3;
    }
    assert(WriteIndex(root / "assets.tdx", seed));
    DependencyDatabase db;
    const auto sql = (root / "assets.sql").u8string();
    const KUID original[]{missing};
    assert(db.Open(reinterpret_cast<const char*>(sql.c_str())) && db.Replace(prior, original) && db.Replace(other, original));
    db.Close();
    AssetStore store(root);
    assert(store.Open(root / "base"));
    const auto& index = store.Index();
    const auto before = *index.Find(prior);
    const auto unrelated = index.Find(other)->flags;
    PackageTasks tasks;
    Client client{tasks, store, 1};
    const auto conflict = root / "local/hash-6c/kuid 123 23";
    fs::create_directories(conflict);
    std::ofstream(conflict / "keep") << "unrelated";
    const auto install = [&](KUID first) {
        ContentPackage(root / "batch.cdp", first, second);
        client.in.WriteString("batch.cdp");
        client.Send(65);
        assert(client.out.Size() == 1);
        return client.Result();
    };
    std::vector<KUID> edges;
    for (auto first : {prior, fresh}) {
        assert(!install(first) && !store.Diagnostics().errors.empty());
        const auto* row = index.Find(prior);
        assert(row && !IsInstalled(*row) && row->text50 == before.text50 && row->text58 == before.text58 &&
               row->rating == before.rating && row->flags == before.flags && index.Find(other)->flags == unrelated);
        assert(!index.Find(fresh) && !index.Find(second) && !store.Dirty());
        assert(index.dependencies->Forward(prior, edges) && edges == std::vector<KUID>{missing});
        assert(index.dependencies->Reverse(missing, edges, true) && edges == std::vector<KUID>{prior});
        assert(index.dependencies->Forward(fresh, edges) && edges.empty());
        assert(InstalledPackageDirectory(root, first).empty() && !fs::exists(root / "packages/batch"));
        assert(fs::file_size(conflict / "keep") == 9);
    }
    fs::remove_all(conflict);
    assert(install(prior) && store.Dirty() && fs::exists(root / "packages/batch/config.txt"));
    assert(index.displayOrder.size() == 3 && index.displayOrder[0] == index.Find(prior) &&
           index.displayOrder[1] == index.Find(second) && index.displayOrder[2] == index.Find(other));
    for (auto id : {prior, second}) {
        assert(fs::exists(store.Directory(id) / "config.chump"));
        assert(index.dependencies->Forward(id, edges) && edges == std::vector<KUID>{other});
    }
    assert(index.dependencies->Reverse(missing, edges) && edges == std::vector<KUID>{other});
    assert(store.Close());
    AssetIndex reopened;
    assert(ReadIndex(root / "assets.tdx", reopened) && !reopened.Find(fresh));
    assert(reopened.Find(prior)->text50 == "Example 21" && IsInstalled(*reopened.Find(second)));
    assert(!(reopened.Find(other)->flags[6] & 4));
}

void Seed(const fs::path& root)
{
    AssetIndex seed;
    seed.tables.build = 61388;
    auto& row = seed.records.emplace_back();
    row.id = {123, 1, 0}; row.text50 = "Seed"; row.text64 = "builtin"; row.text60 = "seed";
    assert(WriteIndex(root / "assets.tdx", seed));
}

void Replay(const fs::path& root, const fs::path& cdp, const fs::path& source)
{
    LocalConfig expected;
    assert(ReadLocalConfig(source, expected) && expected.script.empty());
    const auto& expectedRow = expected.record;
    assert(fs::copy_file(cdp, root / "stock.cdp"));
    const auto check = [&](const AssetStore& store) {
        const auto* row = store.Index().Find(expectedRow.id);
        assert(row && IsInstalled(*row) && row->text5c.empty() && !IsFaulty(store.Index(), *row));
        assert(row->text50 == expectedRow.text50 && row->build == expectedRow.build && row->text6c == expectedRow.text6c);
        const auto folder = store.Directory(expectedRow.id);
        assert(fs::is_regular_file(folder / "config.chump") && !fs::exists(folder / "config.txt"));
        LocalConfig actual;
        assert(ReadLocalConfig(folder, actual) && actual.record.id == expectedRow.id && actual.dependencies == expected.dependencies);
        bool payload = false;
        for (const auto& file : fs::recursive_directory_iterator(source)) {
            const auto leaf = file.path().lexically_relative(source);
            if (file.is_directory() || leaf == "config.txt" || leaf == "config.chump") continue;
            std::string original, imported;
            assert(LocalAsset::ReadFileBytes(file.path(), original) && LocalAsset::ReadFileBytes(folder / leaf, imported));
            assert(original == imported);
            payload = true;
        }
        assert(payload);
    };
    {
        AssetStore store(root);
        assert(store.Open(root / "base") && !store.Index().Find(expectedRow.id));
        PackageTasks tasks;
        Client client{tasks, store, 1};
        client.Import(40, "stock.cdp", 2);
        assert(client.out.Read32() == 1 && !client.Result() && client.out.AtEnd());
        check(store);
        fs::path edit;
        const auto handle = client.Open(expectedRow.id, true, edit);
        assert(handle != UINT64_MAX && fs::is_regular_file(edit / "config.txt"));
        client.Handle(34, handle);
        assert(client.Result() && !client.Result() && !fs::exists(edit));
        client.Handle(31, handle);
        assert(store.Close());
    }
    AssetStore reopened(root);
    assert(reopened.Open(root / "base"));
    check(reopened);
    assert(reopened.Close());
    std::puts("CDP: import, metadata, payload, edit, commit and restart passed");
}

void CheckKeywords(AssetStore& store)
{
    Jet::DynamicBuffer message, reply;
    TBuffer in(message), out(reply);
    in.WriteKUID(asset); in.Write32(4); message.Rewind();
    assert(InfoQueries{}.Dispatch(21, 7, store, in, out));
    reply.Rewind();
    assert(out.ReadKUID() == asset && out.ReadString().empty() && out.ReadString().empty());
    assert(out.ReadString() == "custom" && !out.Failed());
    assert(HasToken(store.Index().Find(asset)->text58, "custom"));
}

void TextureEdit(Client& client, const fs::path& local)
{
    const auto maps = local / "maps";
    assert(fs::create_directory(maps));
    WriteTestResources(maps, "detail");
    // One mip level in a JIRF MMTF envelope.
    const unsigned info[15]{0x108, 0, 1, 1, 0, 4, 2};
    using namespace std::literals;
    const auto texture = "JIRF\x54\0\0\0MMTFINFO\x3c\0\0\0"s +
        std::string(reinterpret_cast<const char*>(info), sizeof(info)) + "MMAP\4\0\0\0abcd"s;
    std::ofstream(maps / "face.texture", std::ios::binary) << texture;
    std::ofstream(maps / "standalone.texture", std::ios::binary) << texture;
    fs::path edit;
    auto handle = client.Open(asset, true, edit);
    assert(handle != UINT64_MAX && !fs::exists(edit / "maps/face.texture") && fs::exists(edit / "maps/standalone.texture"));
    std::string mount, path;
    assert(PackageTasks::ValidationPath(client.store, *client.store.Index().Find(asset), mount, path));
    assert(mount == "editing" && client.store.Root() / mount / path == edit);
    client.Handle(33, handle, 9);
    assert(client.Result() && !fs::exists(edit));
    client.Handle(31, handle);
    handle = client.Open(asset, true, edit);
    assert(handle != UINT64_MAX && fs::copy_file(maps / "face.texture", edit / "maps/face.texture"));
    client.Handle(34, handle);
    assert(!client.Result() && !client.Result() && fs::remove(edit / "maps/face.texture"));
    client.Handle(34, handle);
    assert(client.Result() && !client.Result() && !fs::exists(edit));
    client.Handle(31, handle);
    std::string restored;
    assert(LocalAsset::ReadFileBytes(maps / "face.texture", restored) && restored == texture);
    std::ofstream(maps / "face.texture.txt") << "Primary=missing.bmp";
    handle = client.Open(asset, true, edit);
    assert(handle != UINT64_MAX && fs::exists(edit / "maps/face.texture"));
    client.Handle(33, handle, 1);
    assert(client.Result());
    client.Handle(31, handle);
    WriteTestResources(maps, "detail");
    handle = client.Open(asset, true, edit);
    assert(handle != UINT64_MAX);
    std::ofstream(edit / "maps/detail.bmp", std::ios::binary | std::ios::in).seekp(54).put('x');
    client.Handle(33, handle, 9);
    assert(!client.Result() && fs::exists(edit));
    client.Handle(34, handle);
    assert(client.Result() && !client.Result() && !fs::exists(maps / "face.texture"));
    client.Handle(31, handle);
}

void BuiltinEdit(Client& a, Client& b)
{
    auto& store = a.store;
    auto& row = store.MutableIndex().records.front();
    row.flags[4] = 0xc0;
    row.flags[12] = 0x0c;
    row.text64 = "builtin\\ts12a";
    row.text5c = "editing\\builtin edit";
    const auto draft = store.Root() / row.text5c;
    Config(draft, 1, "Draft ");
    fs::path path;
    const auto edit = a.Open(row.id, true, path);
    assert(edit != UINT64_MAX && path == draft);
    const auto read = b.Open(row.id, false, path, "builtin\\ts12a");
    assert(read != UINT64_MAX && path == "seed");
    a.Queue(100);
    a.tasks.Tick(store);
    assert(b.Repair() == 0 && a.Path(edit) == draft && row.text50 == "Seed");
    assert(b.Path(read, "builtin\\ts12a") == "seed");
    a.Handle(33, edit, 1);
    assert(a.Result() && !fs::exists(draft) && row.text5c.empty() && IsInstalled(row));
    assert(b.Path(read, "builtin\\ts12a") == "seed");
    a.Handle(31, edit);
    b.Handle(31, read);
}

fs::path InstallAndEdit(const fs::path& root)
{
    AssetStore store(root);
    assert(store.Open(root / "base"));
    PackageTasks tasks;
    Client a{tasks, store, 7}, b{tasks, store, 8};
    assert(a.Repair() == 0.f);
    BuiltinEdit(a, b);
    fs::path path;
    assert(a.Open(missing, true, path) == UINT64_MAX && path.empty() && a.out.Size() == 17);
    a.in.WriteKUID(missing); a.Send(30, false);
    a.in.WriteKUID(missing); a.in.Write32(9); a.Byte('x'); a.Send(35, false);
    assert(!store.Index().Find(missing));
    a.Handle(34, 3);
    assert(!a.Result() && !a.Result());
    assert(!store.Invalidate(missing));
    Config(root / "source", 10);
    for (auto unsafe : {"..\\source", "\\\\server\\share", "assets.tdx", "CON", "source:other"}) {
        a.Import(39, unsafe, 2);
        assert(a.out.ReadKUID() == invalid && !a.Result());
    }
    a.in.WriteString("source"); a.in.Write32(2); a.Byte(0); a.Byte(1); a.Send(39, false);
    assert(!store.Index().Find(asset));
    a.Import(39, "source", 2);
    assert(a.out.ReadKUID() == asset && !a.Result() && store.Index().Find(asset)->rating == 5);
    a.in.WriteString("source"); a.in.Write32(2); a.Byte(1); a.Send(39);
    assert(a.out.ReadKUID() == invalid && !a.Result() && a.out.AtEnd());
    const auto local = store.Directory(asset);
    assert(fs::exists(local / "config.chump"));
    auto& index = store.MutableIndex();
    auto& installed = index.records[index.Find(asset) - index.records.data()];
    installed.flags[12] |= 0x20;
    assert(a.Open(asset, false, path) == UINT64_MAX && path.empty());
    a.in.WriteKUID(asset); a.in.Write32(0); a.Send(49);
    assert(a.out.ReadKUID() == invalid && a.out.AtEnd());
    installed.flags[12] &= 0xdf;
    const auto read = a.Open(asset, false, path);
    assert(read != UINT64_MAX && path == local);
    const auto edit = a.Open(asset, true, path);
    assert(edit != read && fs::exists(path / "config.txt") && (edit >> 32) == a.number);
    assert(b.Path(edit).empty() && a.Path(edit) == path);
    a.in.Write(&edit, 8); a.Byte(0); a.Send(31, false);
    a.in.Write(&edit, 7); a.Send(32, false);
    a.in.Write(&edit, 8); a.Send(34, false);
    assert(a.Path(edit) == path);
    b.Handle(31, edit);
    b.Handle(33, edit, 3);
    assert(!b.Result() && a.Path(edit) == path);
    b.Handle(34, edit);
    assert(!b.Result() && !b.Result() && a.Path(edit) == path);
    b.in.WriteKUID(asset); b.Byte(1); b.Send(36);
    assert(!b.Result() && fs::exists(path) && fs::exists(local));
    a.Handle(34, read);
    assert(!a.Result() && !a.Result());
    Config(path, 11);
    a.Handle(34, edit);
    assert(!a.Result() && !a.Result() && fs::exists(path / "config.txt"));
    Config(path, 10);
    std::ofstream(path / "data") << "test";
    a.Handle(33, edit, 9);
    assert(!a.Result() && fs::exists(path / "data"));
    fs::path shared;
    const auto second = b.Open(asset, true, shared);
    assert(second != UINT64_MAX && shared == path);
    b.Handle(34, second, 1);
    assert(b.Result() && !b.Result() && b.Path(second) == local && a.Path(edit) == path);
    b.Handle(31, second);
    a.Handle(34, edit);
    assert(a.Result() && !a.Result() && fs::exists(local / "data") && !fs::exists(path));
    assert(a.Path(edit) == local);
    a.Handle(31, edit);
    assert(a.Path(edit).empty());
    TextureEdit(a, local);
    a.in.WriteKUID(asset); a.in.WriteString("custom"); a.request.Rewind();
    assert(store.Update(54, a.in, a.out));
    a.in.Clean();
    assert(store.Invalidate(asset) && store.Diagnostics().errors.empty());
    CheckKeywords(store);
    const auto abandoned = a.Open(asset, true, path);
    const auto peer = b.Open(asset, false, shared);
    assert(peer != UINT64_MAX && shared == local);
    tasks.Disconnect(a.number);
    assert(a.Path(abandoned).empty() && a.Path(read).empty() && fs::exists(path));
    assert(b.Path(peer) == local);
    b.Handle(31, peer);
    assert(store.Close());
    return path;
}

void Exercise(const fs::path& root)
{
    const auto abandoned = InstallAndEdit(root);
    AssetStore store(root);
    assert(store.Open(root / "base"));
    CheckKeywords(store);
    const auto local = store.Directory(asset);
    PackageTasks tasks;
    Client a{tasks, store, 7}, b{tasks, store, 8};
    fs::path path;
    const auto resumed = b.Open(asset, true, path);
    assert(resumed != UINT64_MAX && path == abandoned && fs::exists(path / "config.txt"));
    b.Handle(33, resumed, 1);
    assert(b.Result() && !fs::exists(path) && fs::exists(local / "data"));
    b.Handle(31, resumed);
    a.in.WriteKUID(missing); a.in.WriteString("New item"); a.in.Write32(1); a.Send(35);
    uint64_t created;
    assert(a.out.Read(&created, 8) == 8 && created != UINT64_MAX && a.out.ReadKUID() == missing);
    assert(a.out.ReadString().empty());
    const auto createdPath = a.out.ReadString();
    assert(a.out.AtEnd() && fs::is_regular_file(fs::path(createdPath) / "config.txt"));
    assert(store.Index().Find(missing)->rating == 5);
    a.in.WriteKUID(missing); a.in.WriteString("Duplicate"); a.in.Write32(0); a.Send(35);
    uint64_t duplicate;
    assert(a.out.Read(&duplicate, 8) == 8 && duplicate == UINT64_MAX && a.out.ReadKUID() == missing);
    assert(a.out.Read32() == 0 && a.out.Read32() == 1 && !a.Result() && a.out.AtEnd());
    assert(a.Path(created) == createdPath);
    a.Handle(33, created, 2);
    assert(a.Result() && !fs::exists(createdPath));
    a.Handle(31, created);

    a.in.WriteString("desktop"); a.in.WriteString("export"); a.in.Write32(UINT32_MAX); a.Send(61, false);
    a.in.WriteString("desktop"); a.in.WriteString("export"); a.in.Write32(1); a.in.WriteKUID(asset);
    a.in.Write32(1); a.in.WriteString("missing-package"); a.Send(61);
    assert(!a.Result() && a.out.AtEnd() && !fs::exists(root / "export"));
    a.in.WriteString("desktop"); a.in.WriteString("export"); a.in.Write32(1); a.in.WriteKUID(asset); a.in.Write32(0); a.Send(61);
    assert(a.Result() && fs::exists(root / "export/content/kuid 123 10/data"));
    a.in.WriteString("export"); a.Send(63);
    assert(a.Result() && a.out.AtEnd()); // already built
    const auto libraries = root / "export/asset-libraries-61388";
    assert(fs::remove(libraries));
    std::ofstream(root / "export/config.txt") << "kind \"content-package\"\ntarget-platform \"desktop\"\n"
                                               "assets { 0 { kuid <kuid:123:10> } }\n";
    a.in.WriteString("export"); a.Send(63);
    assert(a.Result() && a.out.AtEnd() && fs::is_directory(libraries));
    assert(fs::remove(libraries));
    fs::rename(root / "export/content", root / "moved-content");
    a.in.WriteString("export"); a.Send(63);
    assert(a.Result() && !fs::exists(libraries)); // a build marker skips the member pass
    a.in.WriteString("source"); a.Send(63);
    assert(!a.Result() && a.out.AtEnd());
    a.in.WriteString("local"); a.in.WriteString("..\\source"); a.Send(64);
    assert(!a.Result() && a.out.AtEnd());
    a.in.WriteString({}); a.in.WriteString("source"); a.Send(64);
    assert(a.Result() && a.out.AtEnd());
    constexpr KUID parent{123, 1, 0};
    DependencyDatabase graph;
    assert(graph.Open(":memory:") && graph.Replace(parent, {&asset, 1}));
    auto& indexForCheck = store.MutableIndex();
    const auto* attached = indexForCheck.dependencies;
    indexForCheck.dependencies = &graph;
    auto& cached = indexForCheck.records[indexForCheck.Find(parent) - indexForCheck.records.data()];
    cached.flags[5] = 0x40; // Previously checked, no faulty dependencies.
    assert(HasFaultyDependencies(indexForCheck, cached) == false && store.MarkRowDirty(cached, 2));
    assert(store.Flush() && !store.Dirty());
    store.TakeChanges();
    a.in.WriteKUID(invalid); a.in.Write32(10); a.Send(41);
    assert(!store.Dirty() && !store.TakeChanges());
    const auto size = store.Index().Find(asset)->word0c;
    a.in.WriteKUID(asset); a.in.Write32(1); a.Send(41);
    assert(store.Index().Find(asset)->word0c == size && store.TakeChanges() == 2);
    assert(cached.word0c == UINT32_MAX);
    a.in.WriteKUID(parent); a.in.Write32(321); a.Send(41);
    assert(cached.word0c == 321 && store.TakeChanges() == 2 && store.Flush());
    a.in.WriteKUID(asset); a.Byte(0); a.Send(62, false);
    assert(!store.Dirty() && !IsFaulty(store.Index(), *store.Index().Find(asset)));
    a.in.WriteKUID(asset); a.Send(62);
    assert(IsFaulty(store.Index(), *store.Index().Find(asset)));
    assert(HasFaultyDependencies(indexForCheck, cached) == true);
    assert(store.Flush());
    AssetIndex checkpoint;
    assert(ReadIndex(root / "assets.tdx", checkpoint));
    checkpoint.dependencies = &graph;
    assert(HasFaultyDependencies(checkpoint, *checkpoint.Find(parent)) == true);
    indexForCheck.dependencies = attached;
    a.in.WriteKUID(asset); a.Send(62);
    assert(!store.Dirty());
    assert(store.Invalidate(asset) && !IsFaulty(store.Index(), *store.Index().Find(asset)));
    a.in.WriteKUID(asset); a.in.Write32(0); a.Send(49);
    const auto clone = a.out.ReadKUID();
    assert(clone != invalid && clone != asset && fs::exists(store.Directory(clone) / "config.txt"));
    a.in.WriteKUID(clone); a.Byte(1); a.Send(36);
    assert(a.Result() && !store.Index().Find(clone));

    constexpr KUID archived{123, 20, 0};
    const auto archive = root / "example.cdp";
    Archive(archive, "..\\unexpected", 512);
    a.Import(40, "example.cdp", 2);
    assert(!a.out.Read32() && !a.Result() && !store.Index().Find(archived));
    Archive(archive, "bytes", 511);
    a.Import(40, "example.cdp", 2);
    assert(!a.out.Read32() && !a.Result() && !store.Index().Find(archived));
    Archive(archive, "bytes", 512);
    a.in.WriteString("example.cdp"); a.Send(65);
    assert(!a.Result()); // ordinary CDP is not a content package
    a.Import(40, "example.cdp", 2);
    assert(a.out.Read32() == 1 && !a.Result() && fs::file_size(store.Directory(archived) / "bytes") == 512);
    assert(store.Index().Find(archived)->rating == 5);
    Archive(archive, "bytes", 512, 3);
    a.Import(40, "example.cdp", 2);
    assert(a.out.Read32() == 3 && !a.Result());
    const auto& index = store.Index();
    const auto checkDisplay = [&] {
        assert(index.displayOrder.size() == index.records.size());
        for (const auto& row : index.records) {
            assert(index.Find(row.id) == &row);
            assert(std::count(index.displayOrder.begin(), index.displayOrder.end(), &row) == 1);
        }
    };
    checkDisplay();
    assert(index.Find({123, 21, 0}) && index.Find({123, 22, 0}));
    auto& archives = store.MutableIndex().tables.archives;
    archives.emplace_back().assets.push_back(archived);
    a.in.WriteKUID(archived); a.Byte(1); a.Send(36);
    assert(a.Result() && a.out.AtEnd() && index.Find(archived) && !IsInstalled(*index.Find(archived)));
    archives.pop_back();

    for (unsigned i = 100; i < 136; ++i) Config(root / "editing" / std::to_string(i), i);
    store.MutableIndex().tables.state = 50;
    store.TakeChanges();
    a.Queue(UINT32_MAX); tasks.Tick(store); // signed -1 is below every scan threshold
    a.Queue(20); tasks.Tick(store);
    assert(index.tables.state == 50 && !store.TakeChanges() && !index.Find({123, 100, 0}));
    a.Queue(50); tasks.Tick(store);
    assert(!index.tables.state && store.TakeChanges() == 0x10 && !index.Find({123, 100, 0}));
    a.Queue(51); tasks.Tick(store);
    assert(b.Repair("$tadtask_repair_changes") > 0 && index.Find({123, 100, 0}));
    b.in.Write32(100); b.Byte(0); b.Send(3);
    assert(b.out.AtEnd() && a.Repair("$tadtask_repair_start") == 0.f);
    tasks.Tick(store);
    const float progress = b.Repair("$tadtask_repair_changes");
    assert(progress > 0 && progress < 1);
    checkDisplay();
    a.in.Write32(50); a.Send(3, false);
    a.in.Write32(50); a.Byte(1); a.Byte(1); a.Send(3, false);
    a.Byte(0); a.Send(4, false);
    tasks.Disconnect(b.number);
    assert(a.Repair("$tadtask_repair_changes") == progress);
    a.Queue(20); // replacement, not the initiating client's disconnect, cancels remaining work
    tasks.Tick(store);
    assert(a.Repair() == 0.f && !store.Index().Find({123, 135, 0}));
    Config(root / "editing" / "duplicate", 135);
    b.Queue(150); tasks.Tick(store);
    assert(b.Repair() == 0.f && store.Index().tables.state == 150);
    fs::remove_all(root / "editing" / "duplicate");
    Config(root / "editing" / "100", 100, "Zulu ");
    b.Queue(150); tasks.Tick(store);
    checkDisplay();
    const auto position = [&](int id) {
        return std::find(index.displayOrder.begin(), index.displayOrder.end(), index.Find({123, id, 0}));
    };
    assert(index.Find({123, 100, 0})->text50 == "Zulu 100" && position(101) < position(100));
    tasks.Tick(store);
    assert(b.Repair() == 0.f && store.Index().Find({123, 135, 0}) && !store.Index().tables.state);
    checkDisplay();
    assert(position(135) < position(100));
    assert(store.Close());
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 1 && argc != 3) {
        std::fputs("Usage: diff_tasks [stock.cdp source-directory]\n", stderr);
        return 2;
    }
    const auto root = fs::temp_directory_path() / ("Trainz-tasks-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(root));
    Seed(root);
    if (argc == 3) Replay(root, argv[1], argv[2]);
    else {
        Exercise(root);
        PackageBatch(root / "batch");
    }
    fs::remove_all(root);
}
