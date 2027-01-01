#undef NDEBUG
#include "../Acs.h"
#include "../ArchiveTasks.h"
#include "../AssetStore.h"
#include "../IndexWriter.h"
#include "../PackageTasks.h"
#include "Stream.h"

#include <windows.h>
#include <cassert>
#include <cstdio>
#include <fstream>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;
constexpr KUID a{123, 1, 0}, b{123, 2, 1}, c{-7, 3, 127}, huge{1, 9, 0}, invalid{-1, -1, 127};

void Put(TStream& s, unsigned word) { assert(s.Write32(word) == 4); }
void Put(TStream& s, KUID id) { assert(s.WriteKUID(id) == 4); }
void Put(TStream& s, std::string_view text) { assert(s.WriteString(text)); }

struct Client {
    ArchiveTasks& tasks;
    AssetStore& store;
    unsigned connection;
    Jet::DynamicBuffer response;
    TBuffer result{response};
    unsigned transaction = 0;

    bool Request(unsigned command, auto... args)
    {
        assert(result.AtEnd() && !result.Failed());
        result.Clean();
        Jet::DynamicBuffer message;
        TBuffer input(message);
        (Put(input, args), ...);
        input.Seek(0);
        const bool ok = tasks.Dispatch(command, connection, store, input, result, ++transaction);
        result.Seek(0);
        return ok;
    }

    unsigned Word(unsigned command, auto... args)
    {
        assert(Request(command, args...));
        return result.Read32();
    }
    bool Byte(unsigned command, auto... args)
    {
        uint8_t byte;
        assert(Request(command, args...));
        assert(result.Read(&byte, 1) == 1 && byte <= 1);
        return byte != 0;
    }
    uint64_t Bytes(unsigned command, auto key)
    {
        uint64_t bytes;
        assert(Request(command, key));
        assert(result.Read(&bytes, 8) == 8);
        return bytes;
    }
};

// A CMPA stores absolute end offsets, not lengths. The daemon skips opaque member data.
void File(const fs::path& path, unsigned version, unsigned id, bool backwards = false)
{
    const unsigned start = 16 + 4 * version;
    Jet::DynamicBuffer data;
    TBuffer out(data);
    out.Write32(0x6b617263);
    out.Write32(version);
    if (version) out.Write32(0x406ccccd); // 3.7f
    out.Write32(start + 40);
    out.Write32(id);
    for (const auto key : {a, c}) {
        out.WriteKUID(key);
        out.Write32(backwards ? start : out.Position() + 8);
        out.Write32(0x11223344);
    }
    out.WriteKUID(invalid);
    std::ofstream file(path, std::ios::binary);
    assert(file.write(reinterpret_cast<const char*>(data.data), data.size));
}

void Seed(const fs::path& root)
{
    AssetIndex index;
    index.tables.build = 61388;
    index.tables.archives.push_back({0, 1, "old.cmpa", "Old", 17, {b, a, b}, {}});
    for (const auto id : {a, b, huge}) {
        auto& row = index.records.emplace_back();
        row.id = id;
        row.word0c = id == a ? 100 : id == huge ? 0x7d000000 : UINT32_MAX;
        row.text50 = "Installed";
        row.text60 = "hash-01\\sample";
        row.text64 = "builtin\\ts12a";
    }
    assert(WriteIndex(root / "assets.tdx", index));
    DependencyDatabase db;
    assert(db.Open((root / "assets.sql").string().c_str()));
    db.Close();
}

void Replay(const fs::path& root, const fs::path& base, const fs::path& cmpa, const fs::path& source)
{
    LocalConfig expected;
    assert(ReadLocalConfig(source, expected) && expected.script.empty());
    const auto id = expected.record.id;
    assert(fs::copy_file(cmpa, root / "stock.cmpa"));
    Seed(root);
    unsigned handle;
    {
        AssetStore store(root);
        assert(store.Open(base));
        ArchiveTasks tasks;
        Client client{tasks, store, 1};
        assert(client.Request(196, 17));
        handle = client.Word(193, "stock.cmpa");
        assert(handle && client.Byte(210, handle, "stock.cmpa"));
        assert(client.Word(205, handle) == 1 && client.Word(204, handle) == 1 && client.result.ReadKUID() == id);
        assert(client.Word(194, 1, id) == 1 && client.result.Read32() == handle);
        fs::path edit;
        assert(store.Edit(id, edit) && fs::is_empty(edit));
        assert(store.Revert(id) && !fs::exists(edit) && store.Directory(id).empty());
        // Indexing a CMPA must not install a member without the command host.
        assert(client.Word(195, handle, 1, id) == 1 && client.result.ReadKUID() == id && store.Directory(id).empty());
        tasks.host = [&](unsigned connection, unsigned tx, Jet::DynamicBuffer& request, Jet::DynamicBuffer& response) {
            TBuffer in(request), out(response);
            assert(connection == 1 && tx == client.transaction && in.Read32() == 3 && in.Read32() == handle);
            const fs::path path(in.ReadString());
            assert(path == root / "stock.cmpa" && in.Read32() == 1 && in.ReadKUID() == id && in.AtEnd());
            std::string bytes;
            assert(LocalAsset::ReadFileBytes(path, bytes));
            Jet::DynamicBuffer data(bytes.data(), static_cast<unsigned>(bytes.size()), true);
            TBuffer archive(data);
            assert(archive.Read32() == 0x6b617263 && archive.Read32() == 1 && archive.Read32() == 0x406ccccd);
            assert(archive.Read32() == bytes.size() && archive.Read32() == handle && archive.ReadKUID() == id);
            const auto next = archive.Read32();
            IndexTree member;
            assert(Acs::ReadTree(archive, member) && archive.Position() == next);
            assert(archive.ReadKUID() == invalid && archive.AtEnd() && !archive.Failed());
            unsigned budget = 256 * 1024 * 1024;
            const auto folder = root / "member";
            assert(!PackageTasks::UnpackMember(store, folder, member.data, invalid, budget) && !fs::exists(folder));
            assert(PackageTasks::UnpackMember(store, folder, member.data, id, budget));
            KUID installed;
            assert(store.Install(folder, installed) && installed == id);
            return out.Write32(0) == 4 && out.Write32(0) == 4 && out.Write32(0) == 4;
        };
        assert(client.Word(195, handle, 1, id) == 0);
        assert(store.Close());
    }
    AssetStore reopened(root);
    assert(reopened.Open(base));
    const auto& rows = reopened.Index().tables.archives;
    assert(rows.size() == 1 && rows[0].word120 == handle && rows[0].path == "stock.cmpa" && rows[0].label == "stock");
    assert(rows[0].assets == std::vector<KUID>{id});
    const auto* row = reopened.Index().Find(id);
    assert(row && (row->flags[4] & 0x10) && row->text50 == expected.record.text50);
    assert(row->build == expected.record.build && row->text6c == expected.record.text6c);
    const auto installed = reopened.Directory(id);
    assert(fs::is_regular_file(installed / "config.chump"));
    bool payload = false;
    for (const auto& file : fs::recursive_directory_iterator(source)) {
        const auto leaf = file.path().lexically_relative(source);
        if (file.is_directory() || leaf == "config.txt" || leaf == "config.chump") continue;
        std::string original, imported;
        assert(LocalAsset::ReadFileBytes(file.path(), original) && LocalAsset::ReadFileBytes(installed / leaf, imported));
        assert(original == imported);
        payload = true;
    }
    assert(payload);
    ArchiveTasks tasks;
    Client again{tasks, reopened, 2};
    assert(again.Request(196, handle) && !again.Word(205, handle));
    assert(again.Word(193, "stock.cmpa") == handle && again.Word(204, handle) == 1 && again.result.ReadKUID() == id);
    assert(reopened.Close());
    std::puts("CMPA: registration, coverage, host install, metadata, payload, restart and reimport passed");
}

void HostReentry(ArchiveTasks& tasks, AssetStore& store, unsigned handle)
{
    Client editor{tasks, store, 3}, other{tasks, store, 4}, writer{tasks, store, 5};
    const auto& rows = store.Index().tables.archives;

    // Disconnect while 195 is outstanding. Another editor can immediately take the restored row.
    assert(editor.Byte(208, handle) && editor.Request(199, handle, 1, "legacy.cmpa"));
    tasks.host = [&](unsigned conn, unsigned tx, Jet::DynamicBuffer& request, Jet::DynamicBuffer&) {
        assert(conn == editor.connection && tx == editor.transaction);
        assert(!other.Byte(211, handle, "blocked.cmpa"));
        tasks.Disconnect(conn);
        assert(rows.at(0).path == "written.cmpa" && other.Byte(208, handle));
        assert(other.Request(197, handle, "Updated"));
        TBuffer in(request);
        assert(in.Read32() == 3 && in.Read32() == handle && fs::path(in.ReadString()) == store.Root() / "legacy.cmpa");
        assert(in.Read32() == 2 && in.ReadKUID() == c && in.ReadKUID() == a && in.AtEnd());
        return false;
    };
    assert(editor.Word(195, handle, 2, c, a) == 2 && editor.result.ReadKUID() == c && editor.result.ReadKUID() == a);
    assert(!writer.Byte(208, handle) && other.Request(209, handle) && rows.at(0).label == "Updated");

    // A delayed 211 completion belongs to the exported image, not a new row with the same ID.
    tasks.host = [&](unsigned conn, unsigned tx, Jet::DynamicBuffer& request, Jet::DynamicBuffer& response) {
        assert(conn == writer.connection && tx == writer.transaction && rows.at(0).path == "late.cmpa");
        assert(other.Request(196, handle) && other.Word(193, "written.cmpa") == handle);
        assert(other.Byte(208, handle) && other.Request(203, handle, c));
        TBuffer in(request), out(response);
        assert(in.Read32() == 2 && in.Read32() == handle);
        const fs::path path(in.ReadString());
        assert(path == store.Root() / "late.cmpa" && in.Read32() == 2);
        assert(in.ReadKUID() == a && in.ReadKUID() == c && in.AtEnd());
        File(path, 1, handle);
        const uint8_t saved = other.Byte(210, handle, "late.cmpa");
        return out.Write(&saved, 1) == 1;
    };
    assert(writer.Byte(211, handle, "late.cmpa"));
    assert(rows.at(0).path == "written.cmpa" && !writer.Byte(208, handle) && writer.Word(205, handle) == 1);
    tasks.Disconnect(other.connection);
    assert(writer.Word(205, handle) == 2 && rows.at(0).path == "written.cmpa");
    tasks.host = {};
}

unsigned Exercise(const fs::path& root, const fs::path& base)
{
    Seed(root);
    AssetStore store(root);
    assert(store.Open(base));
    ArchiveTasks tasks;
    Client one{tasks, store, 1}, two{tasks, store, 2};
    const auto& rows = store.Index().tables.archives;
    assert(one.Word(205, 17) == 3 && one.Word(204, 17) == 2);
    assert(one.result.ReadKUID() == b && one.result.ReadKUID() == a);
    assert(one.Bytes(207, 17) == 100 + 2 * 0x100000);
    const unsigned other = one.Word(192), handle = one.Word(192);
    assert(other && handle && other != handle);
    assert(one.Byte(202, other, c) && one.Byte(202, handle, c) && !store.Index().Find(c));
    assert(one.Request(196, 17));
    // Removing the first row moves the last row ahead of the other candidate.
    assert(one.Word(194, 1, c) == 1 && one.result.Read32() == handle);
    assert(one.Request(203, other, c) && one.Request(203, handle, c));
    assert(one.Byte(202, other, huge) && one.Bytes(207, other) == 0x7d000000);
    assert(!one.Byte(202, other, a) && one.Request(196, other));
    assert(one.Byte(208, handle) && !two.Byte(208, handle));
    assert(!two.Byte(202, handle, b));
    assert(one.Request(197, handle, "Local"));
    assert(one.Request(199, handle, 1, "local.cmpa"));
    assert(one.Byte(202, handle, a) && !one.Byte(202, handle, a));
    assert(!one.Byte(202, handle, huge) && !one.Byte(202, handle, invalid));
    assert(one.Byte(202, handle, b));
    assert(one.Word(205, handle) == 2 && one.Bytes(207, handle) == 100 + 0x100000);
    assert(one.Bytes(206, a) == 100 && one.Bytes(206, c) == 0x100000);
    assert(one.Request(209, handle));
    assert((store.Index().Find(a)->flags[4] & 0x18) == 0x18);
    assert(rows.at(0).label == "Local" && rows[0].word08 == 1 && rows[0].path == "local.cmpa");
    assert(two.Byte(208, handle));
    assert(two.Request(197, handle, "Abandoned") && two.Request(203, handle, a));
    assert(two.Word(205, handle) == 1 && one.Word(205, handle) == 1);
    assert(!one.Request(209, handle) && !one.Request(196, handle));
    tasks.Disconnect(1);
    assert(store.Flush());
    AssetIndex checkpoint;
    assert(ReadIndex(root / "assets.tdx", checkpoint));
    const auto& saved = checkpoint.tables.archives.at(0);
    assert(!saved.flag && saved.label == "Local" && (saved.assets == std::vector<KUID>{a, b}));
    assert(rows[0].flag && rows[0].label == "Abandoned");
    tasks.Disconnect(2);
    assert(rows[0].label == "Local" && !rows[0].flag);
    assert(one.Word(204, handle) == 2 && one.result.ReadKUID() == a && one.result.ReadKUID() == b);
    assert(!one.Request(197, handle, 25, 0) && !one.Request(203, handle, a, 0));
    assert(!one.Request(209, handle, 1) && !one.Request(194, UINT32_MAX));
    assert(!one.Request(199, handle, 1, "..\\escape.cmpa"));
    assert(rows[0].path == "local.cmpa" && rows[0].label == "Local" && rows[0].assets.size() == 2);

    const unsigned imported = handle == 23 ? 24 : 23;
    File(root / "archive.cmpa", 1, imported);
    File(root / "legacy.cmpa", 0, imported);
    File(root / "bad.cmpa", 1, imported, true);
    File(base / "outside.cmpa", 1, imported + 2);
    assert(!one.Word(193, "bad.cmpa") && !one.Word(193, (base / "outside.cmpa").string()));
    assert(rows.size() == 1 && !store.Index().Find(c));
    assert(one.Word(193, "legacy.cmpa") == imported);
    assert(one.Word(193, "archive.cmpa") == imported);
    assert(rows.size() == 2 && rows[1].label == "archive" && rows[1].word08 == 1);
    assert(store.Index().Find(c) && store.Index().Find(c)->text50 == "New Asset");
    assert(one.Byte(210, imported, "archive.cmpa") && one.Byte(210, imported, "legacy.cmpa"));
    assert(one.Byte(210, imported, "bad.cmpa")); // 210 checks the header, not the member chain.
    assert(!one.Byte(210, handle, "archive.cmpa") && !one.Byte(210, imported, "..\\base\\outside.cmpa"));
    assert(one.Word(194, 4, a, c, b, c) == 2);
    assert(one.result.Read32() == imported && one.result.Read32() == handle);
    assert(one.Word(194, 2, a, huge) == 1 && one.result.Read32() == handle);
    assert(one.Word(195, imported, 1, c) == 1 && one.result.ReadKUID() == c);
    assert(!one.Byte(211, handle, "failed.cmpa"));
    assert(rows[0].path == "failed.cmpa" && !fs::exists(root / "failed.cmpa"));
    assert(!one.Byte(211, handle, "assets.tdx") && !one.Byte(211, handle, "..\\outside.cmpa"));

    // Exercise both directions of the host protocol and reopen the delegated file on disk.
    tasks.host = [&](unsigned conn, unsigned tx, Jet::DynamicBuffer& request, Jet::DynamicBuffer& response) {
        TBuffer in(request), out(response);
        assert(conn == 1 && tx == one.transaction);
        const auto op = in.Read32();
        assert(in.Read32() == imported);
        const fs::path path(in.ReadString());
        const unsigned count = in.Read32();
        if (op == 3 && count == 1) {
            assert(path == root / "archive.cmpa" && in.ReadKUID() == c && in.AtEnd());
            return true;
        }
        assert(count == 2 && in.ReadKUID() == a && in.ReadKUID() == c && in.AtEnd() && !in.Failed());
        if (op == 3) {
            assert(path == root / "archive.cmpa");
            out.Write32(1);
            out.WriteKUID(c);
        } else {
            assert(op == 2);
            assert(rows[1].path == path.filename().string());
            File(path, 1, imported);
            if (path == root / "unconfirmed.cmpa") return true; // diagnostics only
            if (path == root / "stock-result.cmpa")
                return out.Write32(0) == 4 && out.Write32(0) == 4 && out.Write32(1) == 4;
            assert(path == root / "written.cmpa");
            const uint8_t saved = fs::is_regular_file(path);
            out.Write(&saved, 1);
        }
        return !out.Failed();
    };
    assert(!one.Byte(211, handle, "archive.cmpa"));
    assert(one.Word(195, imported, 1, c) == 0);
    assert(one.Word(195, imported, 2, a, c) == 1 && one.result.ReadKUID() == c);
    assert(!one.Byte(211, imported, "unconfirmed.cmpa") && one.Byte(210, imported, "unconfirmed.cmpa"));
    assert(!one.Byte(211, imported, "stock-result.cmpa") && one.Byte(210, imported, "stock-result.cmpa"));
    assert(one.Byte(211, imported, "written.cmpa") && one.Byte(210, imported, "written.cmpa"));
    assert(one.Request(196, imported) && !one.Word(205, imported));
    assert(one.Word(193, "written.cmpa") == imported && one.Word(205, imported) == 2);
    assert(one.Request(203, handle, b) && !(store.Index().Find(b)->flags[4] & 0x10));
    assert(one.Request(196, handle));
    assert(!one.Word(204, handle) && !one.Word(205, handle) && !one.Bytes(207, handle));
    assert(!one.Byte(202, handle, a) && !one.Request(195, handle, 0));
    for (unsigned cmd : {196, 208, 209, 210, 211}) assert(one.Request(cmd, handle) && one.result.AtEnd());
    for (unsigned cmd : {210, 211}) assert(one.Request(cmd, handle, "gone.cmpa") && one.result.AtEnd());
    HostReentry(tasks, store, imported);
    assert(store.Close());
    return imported;
}

void Restart(const fs::path& root, const fs::path& base, unsigned imported)
{
    AssetStore reopened(root);
    assert(reopened.Open(base));
    const auto& saved = reopened.Index().tables.archives;
    assert(saved.size() == 1 && saved[0].word120 == imported && saved[0].path == "written.cmpa");
    assert((saved[0].assets == std::vector<KUID>{a, c}) && !saved[0].flag);
    assert(reopened.Close());
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 1 && argc != 3) {
        std::fputs("Usage: diff_archives [stock.cmpa source-directory]\n", stderr);
        return 2;
    }
    const auto dir = fs::temp_directory_path() / ("Trainz-archives-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(dir) && fs::create_directory(dir / "private") && fs::create_directory(dir / "base"));
    if (argc == 3) Replay(dir / "private", dir / "base", argv[1], argv[2]);
    else {
        const auto imported = Exercise(dir / "private", dir / "base");
        Restart(dir / "private", dir / "base", imported);
        std::puts("Archives: edit lifetime, coverage, CMPA v0/v1, host and restart passed");
    }
    fs::remove_all(dir);
}
