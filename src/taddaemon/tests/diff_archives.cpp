#undef NDEBUG
#include "../ArchiveTasks.h"
#include "../AssetStore.h"
#include "../IndexWriter.h"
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

    bool Request(unsigned command, auto... args)
    {
        assert(result.AtEnd() && !result.Failed());
        result.Clean();
        Jet::DynamicBuffer message;
        TBuffer input(message);
        (Put(input, args), ...);
        input.Seek(0);
        const bool ok = tasks.Dispatch(command, connection, store, input, result);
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
    assert(one.Request(196, 17));
    const unsigned handle = one.Word(192);
    assert(handle && one.Byte(208, handle) && !two.Byte(208, handle));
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
    assert(two.Word(205, handle) == 1);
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
    File(root / "bad.cmpa", 1, imported + 1, true);
    File(base / "outside.cmpa", 1, imported + 2);
    assert(!one.Word(193, "bad.cmpa") && !one.Word(193, (base / "outside.cmpa").string()));
    assert(rows.size() == 1 && !store.Index().Find(c));
    assert(one.Word(193, "legacy.cmpa") == imported);
    assert(one.Word(193, "archive.cmpa") == imported);
    assert(rows.size() == 2 && rows[1].label == "archive" && rows[1].word08 == 1);
    assert(store.Index().Find(c) && store.Index().Find(c)->text50 == "New Asset");
    assert(one.Byte(210, imported, "archive.cmpa") && one.Byte(210, imported, "legacy.cmpa"));
    assert(!one.Byte(210, handle, "archive.cmpa") && !one.Byte(210, imported, "..\\base\\outside.cmpa"));
    assert(one.Word(194, 4, a, c, b, c) == 2);
    assert(one.result.Read32() == imported && one.result.Read32() == handle);
    assert(one.Word(194, 2, a, huge) == 1 && one.result.Read32() == handle);
    assert(one.Word(195, imported, 1, c) == 1 && one.result.ReadKUID() == c);
    assert(!one.Byte(211, handle, "failed.cmpa"));
    assert(!one.Byte(211, handle, "assets.tdx") && !one.Byte(211, handle, "..\\outside.cmpa"));

    // Exercise both directions of the host protocol and reopen the delegated file on disk.
    tasks.host = [&](unsigned conn, Jet::DynamicBuffer& request, Jet::DynamicBuffer& response) {
        TBuffer in(request), out(response);
        assert(conn == 1);
        const auto op = in.Read32();
        assert(in.Read32() == imported);
        const fs::path path(in.ReadString());
        assert(in.Read32() == 2 && in.ReadKUID() == a && in.ReadKUID() == c && in.AtEnd() && !in.Failed());
        if (op == 3) {
            assert(path == root / "archive.cmpa");
            out.Write32(1);
            out.WriteKUID(c);
        } else {
            assert(op == 2 && path == root / "written.cmpa");
            File(path, 1, imported);
            const uint8_t saved = fs::is_regular_file(path);
            out.Write(&saved, 1);
        }
        return !out.Failed();
    };
    assert(!one.Byte(211, handle, "archive.cmpa"));
    assert(one.Word(195, imported, 2, a, c) == 1 && one.result.ReadKUID() == c);
    assert(one.Byte(211, imported, "written.cmpa") && one.Byte(210, imported, "written.cmpa"));
    assert(one.Request(196, imported) && !one.Word(205, imported));
    assert(one.Word(193, "written.cmpa") == imported && one.Word(205, imported) == 2);
    assert(one.Request(203, handle, b) && !(store.Index().Find(b)->flags[4] & 0x10));
    assert(one.Request(196, handle));
    assert(!one.Word(204, handle) && !one.Word(205, handle) && !one.Bytes(207, handle));
    assert(!one.Byte(202, handle, a) && !one.Request(195, handle, 0));
    for (unsigned cmd : {196, 208, 209}) assert(one.Request(cmd, handle) && one.result.AtEnd());
    for (unsigned cmd : {210, 211}) assert(one.Request(cmd, handle, "gone.cmpa") && one.result.AtEnd());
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

int main()
{
    const auto dir = fs::temp_directory_path() / ("Trainz-archives-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(dir) && fs::create_directory(dir / "private") && fs::create_directory(dir / "base"));
    const auto imported = Exercise(dir / "private", dir / "base");
    Restart(dir / "private", dir / "base", imported);
    fs::remove_all(dir);
    std::puts("Archives: edit lifetime, coverage, CMPA v0/v1, host and restart passed");
}
