#undef NDEBUG
#include "../Acs.h"
#include "../AssetState.h"
#include "../AssetStore.h"
#include "../IndexWriter.h"
#include "../PackageTasks.h"
#include "Stream.h"
#include "TestResources.h"
#include "../../jet/core/Kernel_7c/JetLzss.h"

#include <windows.h>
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
        const auto actual = tasks.Dispatch(command, number, store, in, out);
        if (actual != accepted) std::fprintf(stderr, "Unexpected dispatch result for %u\n", command);
        assert(actual == accepted);
        assert(!out.Failed());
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
    float Repair(bool active)
    {
        Send(4);
        float value;
        assert(Result() == uint8_t(active));
        assert(out.Read(&value, 4) == 4);
        assert(out.ReadString().empty() == !active && out.AtEnd());
        return value;
    }
    uint64_t Open(KUID id, bool editing, fs::path& path)
    {
        in.WriteKUID(id); Byte(editing); Send(30);
        uint64_t handle;
        assert(out.Read(&handle, 8) == 8 && out.ReadString().empty());
        path = out.ReadString();
        assert(out.AtEnd());
        return handle;
    }
    void Handle(unsigned cmd, uint64_t value, unsigned flags = 0)
    {
        in.Write(&value, 8);
        if (cmd >= 33) in.Write32(flags);
        Send(cmd);
    }
    fs::path Path(uint64_t value)
    {
        Handle(32, value);
        assert(out.ReadString().empty());
        fs::path path = out.ReadString();
        assert(out.AtEnd());
        return path;
    }
    void Import(unsigned command, std::string_view path, unsigned flags)
    {
        in.WriteString(path); in.Write32(flags); Byte(0); Send(command);
    }
};

void Config(const fs::path& dir, unsigned id)
{
    fs::create_directories(dir);
    std::ofstream(dir / "config.txt") << "kuid <kuid:123:" << id << ">\nkind \"scenery\"\nusername \"Example " << id
        << "\"\ntrainz-build 3.7\ncategory-class \"BR\"\nmesh-table { default { mesh \"house.im\" } }\n"
           "thumbnails { 0 { image \"house.bmp\" width 4 height 2 } }\n";
    WriteTestResources(dir, "house");
}

void Archive(const fs::path& path, std::string_view filename, unsigned expected)
{
    using namespace std::literals;
    const std::string content(512, 'a');
    auto compressed = Jet::JetLzss::Compress(reinterpret_cast<const uint8_t*>(content.data()), 512, 9);
    std::string packed(reinterpret_cast<const char*>(&expected), 4);
    packed.append(reinterpret_cast<const char*>(compressed.data()), compressed.size());
    std::string files, item, table, entries;
    constexpr auto id = "\x7b\0\0\0\x14\0\0\0"sv;
    assert(Acs::SetTag(files, {filename, packed, 4}));
    assert(Acs::SetTag(item, {"kuid", id, 13}) && Acs::SetTag(item, {"kind", "scenery\0"sv, 3}));
    assert(Acs::SetTag(item, {"compression", "LZSS\0"sv, 3}) && Acs::SetTag(item, {"files", files, 0}));
    assert(Acs::SetTag(table, {"0", id, 13}) && Acs::SetTag(entries, {"0", item, 0}));
    IndexTree tree;
    assert(Acs::SetTag(tree.data, {"kind", "archive\0"sv, 3}));
    assert(Acs::SetTag(tree.data, {"package-version", "\1\0\0\0"sv, 1}));
    assert(Acs::SetTag(tree.data, {"contents-table", table, 0}) && Acs::SetTag(tree.data, {"assets", entries, 0}));
    Jet::DynamicBuffer bytes;
    TBuffer out(bytes);
    assert(Acs::WriteTree(out, tree));
    std::ofstream(path, std::ios::binary).write(static_cast<const char*>(bytes.GetData()), bytes.GetSize());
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

fs::path InstallAndEdit(const fs::path& root)
{
    AssetStore store(root);
    assert(store.Open(root / "base"));
    PackageTasks tasks;
    Client a{tasks, store, 7}, b{tasks, store, 8};
    assert(a.Repair(false) == 0.f);
    fs::path path;
    assert(a.Open(missing, true, path) == UINT64_MAX && path.empty() && a.out.Size() == 17);
    a.Handle(34, 3);
    assert(!a.Result() && !a.Result());
    a.in.WriteKUID(missing); a.Send(37);
    assert(!a.Result());
    Config(root / "source", 10);
    for (auto unsafe : {"..\\source", "\\\\server\\share", "assets.tdx", "CON", "source:other"}) {
        a.Import(39, unsafe, 2);
        assert(a.out.ReadKUID() == invalid && !a.Result());
    }
    a.in.WriteString("source"); a.in.Write32(2); a.Byte(0); a.Byte(1); a.Send(39, false);
    assert(!store.Index().Find(asset));
    a.Import(39, "source", 2);
    assert(a.out.ReadKUID() == asset && !a.Result());
    const auto local = store.Directory(asset);
    assert(fs::exists(local / "config.chump"));
    const auto read = a.Open(asset, false, path);
    assert(read != UINT64_MAX && path == local);
    const auto edit = a.Open(asset, true, path);
    assert(edit != read && fs::exists(path / "config.txt") && (edit >> 32) == a.number);
    assert(b.Path(edit).empty() && a.Path(edit) == path);
    b.Handle(31, edit);
    b.Handle(33, edit, 3);
    assert(!b.Result() && a.Path(edit) == path);
    a.Handle(34, read);
    assert(!a.Result() && !a.Result());
    Config(path, 11);
    a.Handle(34, edit);
    assert(!a.Result() && !a.Result() && fs::exists(path / "config.txt"));
    Config(path, 10);
    std::ofstream(path / "data") << "test";
    a.Handle(33, edit, 9);
    assert(!a.Result() && fs::exists(path / "data"));
    a.Handle(34, edit);
    assert(a.Result() && !a.Result() && fs::exists(local / "data") && !fs::exists(path));
    assert(a.Path(edit) == local);
    a.Handle(31, edit);
    assert(a.Path(edit).empty());
    const auto abandoned = a.Open(asset, true, path);
    tasks.Disconnect(a.number);
    assert(a.Path(abandoned).empty() && a.Path(read).empty() && fs::exists(path));
    assert(store.Close());
    return path;
}

void Exercise(const fs::path& root)
{
    const auto abandoned = InstallAndEdit(root);
    AssetStore store(root);
    assert(store.Open(root / "base"));
    const auto local = store.Directory(asset);
    PackageTasks tasks;
    Client a{tasks, store, 7}, b{tasks, store, 8};
    fs::path path;
    const auto resumed = b.Open(asset, true, path);
    assert(resumed != UINT64_MAX && path == abandoned && fs::exists(path / "config.txt"));
    b.Handle(33, resumed, 1);
    assert(b.Result() && !fs::exists(path) && fs::exists(local / "data"));
    b.Handle(31, resumed);
    a.in.WriteKUID(missing); a.in.WriteString("New item"); a.in.Write32(0); a.Send(35);
    uint64_t created;
    assert(a.out.Read(&created, 8) == 8 && created != UINT64_MAX && a.out.ReadKUID() == missing);
    assert(a.out.ReadString().empty());
    const auto createdPath = a.out.ReadString();
    assert(fs::is_directory(createdPath));
    a.Handle(33, created, 2);
    assert(a.Result() && !fs::exists(createdPath));
    a.Handle(31, created);

    a.in.WriteString("desktop"); a.in.WriteString("export"); a.in.Write32(1); a.in.WriteKUID(asset); a.in.Write32(0); a.Send(61);
    assert(a.Result() && fs::exists(root / "export/content/kuid 123 10/data"));
    a.in.WriteString("export"); a.Send(63);
    assert(!a.Result()); // already built
    a.in.WriteString({}); a.in.WriteString("source"); a.Send(64);
    assert(a.Result());
    assert(store.Flush() && !store.Dirty());
    a.in.WriteKUID(asset); a.in.Write32(1); a.Send(41);
    assert(store.Index().Find(asset)->word0c != 1 && !store.Dirty());
    a.in.WriteKUID(asset); a.Send(62);
    assert(IsFaulty(store.Index(), *store.Index().Find(asset)));
    assert(store.Flush());
    a.in.WriteKUID(asset); a.Send(62);
    assert(!store.Dirty());
    a.in.WriteKUID(asset); a.Send(37);
    assert(a.Result() && !IsFaulty(store.Index(), *store.Index().Find(asset)));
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

    for (unsigned i = 100; i < 136; ++i) Config(root / "editing" / std::to_string(i), i);
    a.Queue(150); b.Queue(100);
    tasks.Disconnect(a.number);
    assert(b.Repair(true) == 0.f);
    tasks.Tick(store);
    const float progress = b.Repair(true);
    assert(progress > 0 && progress < 1);
    tasks.Disconnect(b.number);
    tasks.Tick(store);
    assert(b.Repair(false) == 0.f && !store.Index().Find({123, 135, 0}));
    Config(root / "editing" / "duplicate", 135);
    b.Queue(150); tasks.Tick(store);
    assert(b.Repair(false) == 0.f && store.Index().tables.state == 150);
    fs::remove_all(root / "editing" / "duplicate");
    b.Queue(150); tasks.Tick(store); tasks.Tick(store);
    assert(b.Repair(false) == 0.f && store.Index().Find({123, 135, 0}) && !store.Index().tables.state);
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
    else Exercise(root);
    fs::remove_all(root);
}
