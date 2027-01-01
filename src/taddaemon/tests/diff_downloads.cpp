#undef NDEBUG
#include "../Acs.h"
#include "../AssetState.h"
#include "../AssetStore.h"
#include "../DownloadQueue.h"
#include "../IndexWriter.h"
#include "../InfoQueries.h"
#include "../PackageTasks.h"
#include "Stream.h"

#include <windows.h>
#include <zlib.h>
#include <bit>
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <fstream>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;
constexpr KUID asset{4, 17, 3}, listed{4, 18, 0};
constexpr auto empty = [](TStream&) {};

void Call(auto& queue, AssetStore& store, unsigned cmd, auto encode, auto check, bool expected = true, unsigned owner = 7)
{
    Jet::DynamicBuffer message, reply;
    TBuffer input(message), output(reply);
    encode(input);
    input.Seek(0);
    assert(queue.Dispatch(cmd, owner, store, input, output) == expected);
    output.Seek(0);
    check(output);
    assert(output.AtEnd() && !output.Failed());
}

uint8_t Byte(TStream& s)
{
    uint8_t result;
    assert(s.Read(&result, 1) == 1);
    return result;
}

void Status(TStream& s, bool done, unsigned error, std::string_view path)
{
    assert(Byte(s) == uint8_t(done) && !s.Read32() && s.Read32() == error && !s.Read32());
    assert(s.Read32() == path.size() + 1);
    s.Seek(-4, TStream::Origin::Current);
    assert(s.ReadString() == path && !s.Read32());
}

void Request(TStream& s, std::string_view url, unsigned flags = 0)
{
    s.Write("", 1);
    s.WriteString(url);
    s.Write32(flags);
    s.Write32(UINT32_MAX);
    assert(Acs::WriteTree(s, {}));
}

uint64_t Start(DownloadQueue& queue, AssetStore& store, std::string_view url, bool done, unsigned error,
               std::string_view path = {}, unsigned flags = 0)
{
    uint64_t handle;
    Call(queue, store, 230, [&](TStream& s) { Request(s, url, flags); }, [&](TStream& s) {
        assert(s.Read(&handle, 8) == 8 && (handle >> 32) == 7 && unsigned(handle));
        Status(s, done, error, path);
    });
    return handle;
}

void Package(const fs::path& path)
{
    IndexTree archive;
    std::string config, files, assets;
    assert(LocalAsset::ParseText("kind \"archive\"\npackage-version 1\ncontents-table { 0 <kuid2:4:17:3> }", archive.data));
    assert(LocalAsset::ParseText("kuid <kuid2:4:17:3>\nkind \"library\"\ncategory-class \"YL\"\n"
        "trainz-build 3.3\nusername \"Local package\"\ncompression \"\"", config));
    assert(Acs::SetTag(files, {"sample.bin", "real file", 4}) && Acs::SetTag(config, {"files", files, 0}));
    assert(Acs::SetTag(assets, {"0", config, 0}) && Acs::SetTag(archive.data, {"assets", assets, 0}));
    Jet::DynamicBuffer bytes;
    TBuffer stream(bytes);
    assert(Acs::WriteTree(stream, archive));
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data), bytes.size);
    out.close();
    assert(out.good());
}

void Transfers(DownloadQueue& queue, AssetStore& store)
{
    const auto cache = store.Root() / "cache";
    assert(fs::create_directory(cache / "internet"));
    const auto cdp = cache / "internet/asset.cdp";
    Package(cdp);
    const auto local = "file://trainz/cache/internet/asset.cdp";
    const auto relative = "cache/internet/asset.cdp";
    auto id = Start(queue, store, local, true, 0, relative);
    auto handle = [&](TStream& s) { s.Write(&id, 8); };
    auto cancel = [&](TStream& s) { handle(s); s.Write("\1", 1); };
    Call(queue, store, 232, handle, empty, false, 8);
    Call(queue, store, 231, cancel, empty, true, 8);
    Call(queue, store, 231, handle, empty, false);
    std::string result;
    Call(queue, store, 232, handle, [&](TStream& s) {
        assert(Byte(s) == 1 && !s.Read32() && !s.Read32() && !s.Read32());
        result = s.ReadString();
        assert(result == relative && !s.Read32());
    });
    PackageTasks installer;
    Call(installer, store, 40, [&](TStream& s) { s.WriteString(result); s.Write32(2); s.Write("", 1); },
         [](TStream& s) { assert(s.Read32() == 1 && Byte(s) == 0); });
    const auto* row = store.Index().Find(asset);
    std::string bytes;
    assert(row && IsInstalled(*row) && row->text50 == "Local package");
    assert(LocalAsset::ReadFileBytes(store.Directory(asset) / "sample.bin", bytes) && bytes == "real file");
    Call(queue, store, 231, cancel, empty);
    Call(queue, store, 232, handle, empty, false);
    assert(fs::exists(cdp));
    Call(queue, store, 230, [](TStream& s) { Request(s, "file://trainz/asset/<kuid2:4:17:3>/sample.bin"); },
         [&](TStream& s) {
             assert(s.Read(&id, 8) == 8);
             assert(Byte(s) == 1 && !s.Read32() && !s.Read32() && !s.Read32());
             assert(s.ReadString() == row->text68.substr(6) + "/sample.bin" && s.ReadString() == "local");
         });
    Call(queue, store, 231, cancel, empty);
    Start(queue, store, "file://trainz/asset/<kuid2:4:17:3>/../sample.bin", true, 4);
    Start(queue, store, "file://trainz/data/../../config.txt", true, 4);

    Call(queue, store, 230, [&](TStream& s) { Request(s, local); s.Write("x", 1); }, empty, false);
    Call(queue, store, 230, [&](TStream& s) { s.Write("", 1); s.WriteString(local); s.Write32(0); }, empty, false);
    Start(queue, store, "file://trainz/cache/missing", true, 4);
    std::ofstream(cache / "empty");
    Start(queue, store, "file://trainz/cache/empty", true, 4);
    std::ofstream(store.Root() / "outside") << "not cache";
    Start(queue, store, "file://trainz/cache/../outside", true, 4);
    fs::create_hard_link(store.Root() / "outside", cache / "link");
    Start(queue, store, "file://trainz/cache/link", true, 4);
    Start(queue, store, "file://other/cache/internet/asset.cdp", true, 2);
    const auto remote = "http://example.invalid/asset.cdp";
    std::ofstream(cache / "internet/cachefile.txt") << remote << "\n{\ncachefilename \"asset.cdp\"\n"
        "cachefilesize " << fs::file_size(cdp) << "\ncachestate 3\ndatedownloaded " << Jet::Time::TimeStamp() << "\n}\n";
    Start(queue, store, remote, true, 0, relative);
    id = Start(queue, store, remote, false, 0, {}, 2);
    Call(queue, store, 231, cancel, empty);
    queue.Tick(store);
    Call(queue, store, 232, handle, empty, false);
    id = Start(queue, store, "http://example.invalid/missing", false, 0);
    queue.Tick(store);
    Call(queue, store, 232, handle, [](TStream& s) { Status(s, true, 2, {}); });
    queue.Disconnect(7);
    Call(queue, store, 232, handle, empty, false);
}

void Resources(DownloadQueue& queue, AssetStore& store)
{
    auto check = [&](const char* url, const char* base, const char* path) {
        uint64_t id;
        auto status = [&](TStream& s) {
            assert(Byte(s) == 1 && !s.Read32() && !s.Read32() && !s.Read32());
            assert(s.ReadString() == path && s.ReadString() == base);
            assert(fs::is_regular_file(store.Root() / base / path));
        };
        Call(queue, store, 230, [&](TStream& s) { Request(s, url); }, [&](TStream& s) {
            assert(s.Read(&id, 8) == 8);
            status(s);
        });
        Call(queue, store, 232, [&](TStream& s) { s.Write(&id, 8); }, status);
    };
    check("file://trainz/asset/<kuid:9:1>/draft.bin", "editing", "draft/draft.bin");
    check("file://trainz/asset/<kuid:9:2>/edit.bin", "editing", "overlay/edit.bin");
    check("file://trainz/asset/<kuid:9:3>/source.bin", "original", "hash-0a\\kuid 9 3/source.bin");
}

void Uploads(DownloadQueue& queue, AssetStore& store)
{
    unsigned id;
    auto start = [&](std::initializer_list<KUID> targets) {
        Call(queue, store, 57, [&](TStream& s) {
            s.Write("\1", 1);
            s.Write32(static_cast<unsigned>(targets.size()));
            for (auto target : targets) s.WriteKUID(target);
            s.Write("", 1);
        }, [&](TStream& s) { id = s.Read32(); assert(id); });
    };
    auto status = [&](TStream& s) { s.Write("\3", 1); s.Write32(id); };
    auto log = [&](TStream& s) { s.Write("\4", 1); s.Write32(id); };
    auto cancel = [&](TStream& s) { s.Write("\2", 1); s.Write32(id); };
    Call(queue, store, 57, [](TStream& s) { s.Write("\1", 1); s.Write32(UINT32_MAX); }, empty, false);
    start({{8, 91, 1}});
    Call(queue, store, 57, status, [](TStream& s) { assert(!s.Read32() && !s.Read32()); });
    queue.Tick(store);
    Call(queue, store, 57, status, [](TStream& s) { assert(s.Read32() == std::bit_cast<unsigned>(1.0f) && !s.Read32()); });
    Call(queue, store, 57, log, [](TStream& s) {
        assert(!s.Read32() && s.Read32() == 1 && s.Read32() == 3 && s.ReadString() == "$tad_asset_not_local");
        assert(s.Read32() == 8 && s.ReadString().empty() && s.ReadString() == "<kuid2:8:91:1>");
    });
    Call(queue, store, 57, cancel, empty);
    Call(queue, store, 57, log, empty, false);
    assert(store.SetKUID("kuid-generator", "base-kuid", {8, 1, 0}));
    start({{8, 91, 1}, asset});
    queue.Tick(store);
    Call(queue, store, 57, log, [](TStream& s) {
        assert(!s.Read32() && s.Read32() == 2);
        assert(s.Read32() == 3 && s.ReadString() == "$tad_upload_asset_not_local");
        assert(s.Read32() == 8 && s.ReadString().empty() && s.ReadString() == "<kuid2:4:17:3>");
        assert(s.Read32() == 3 && s.ReadString() == "$tad_asset_not_local");
        assert(s.Read32() == 8 && s.ReadString().empty() && s.ReadString() == "<kuid2:8:91:1>");
    });
    Call(queue, store, 57, cancel, empty);
    assert(store.SetKUID("kuid-generator", "base-kuid", asset));
    start({asset});
    queue.Tick(store);
    Call(queue, store, 57, log, [](TStream& s) {
        assert(!s.Read32() && s.Read32() == 1 && s.Read32() == 3 && s.ReadString() == "$tad_upload_failed_network");
        assert(!s.Read32());
    });
    start({asset});
    Call(queue, store, 57, cancel, empty);
    queue.Tick(store);
    Call(queue, store, 57, status, empty, false);
}

void Services(DownloadQueue& queue, AssetStore& store)
{
    Call(queue, store, 135, [](TStream& s) { s.WriteString(""); s.WriteString(""); s.Write("", 1); },
        [](TStream& s) { assert(!Byte(s) && !s.Read32()); });
    Call(queue, store, 136, [](TStream& s) { s.Write32(2); }, empty);
    Call(queue, store, 150, [](TStream& s) { s.Write32(55); s.Write32(0); }, empty);
    Call(queue, store, 150, [](TStream& s) { s.Write32(55); }, empty, false);
    Call(queue, store, 160, empty, [](TStream& s) { assert(s.Read32() == 7); });
    Call(queue, store, 161, empty, [](TStream& s) { assert(s.Read32() == std::bit_cast<unsigned>(2.5f)); });
    Call(queue, store, 160, [](TStream& s) { s.Write32(9); }, [](TStream& s) { assert(s.Read32() == 7); });
    Call(queue, store, 161, [](TStream& s) { s.Write32(9); },
         [](TStream& s) { assert(s.Read32() == std::bit_cast<unsigned>(2.5f)); });
    Call(queue, store, 245, [](TStream& s) { s.Write32(8); s.Write("bad", 3); }, empty, false);
    Call(queue, store, 245, [](TStream& s) { s.WriteString(""); }, empty);
    Call(queue, store, 240, empty, [](TStream& s) {
        for (unsigned i = 0; i < 3; ++i) assert(s.Read32() == 1 && !Byte(s));
        for (unsigned i = 0; i < 3; ++i) assert(!s.Read32());
    });
    Call(queue, store, 241, [](TStream& s) { s.Write32(1); }, empty, false);
    assert(store.Index().tables.status == 7);
    Call(queue, store, 241, empty, empty);
    Call(queue, store, 160, empty, [](TStream& s) { assert(!s.Read32()); });
    Call(queue, store, 161, empty, [](TStream& s) { assert(!s.Read32()); });
    Call(queue, store, 235, empty, empty);
    Call(queue, store, 236, empty, [](TStream& s) { assert(!Byte(s)); });
    queue.Tick(store);
    Call(queue, store, 236, empty, [](TStream& s) { assert(Byte(s)); });
}

void Listing(const fs::path& path)
{
    constexpr char data[] = "1 { kuid <KUID2:4:17:3> name \"Remote name\" time 42 }\n"
        "2 { kuid <KUID:4:18> catg CMP;MESH; time 55 name \"Listing name\" size 999 vers 3.4 }\n";
    auto gz = gzopen(path.string().c_str(), "wb");
    assert(gz && gzwrite(gz, data, sizeof(data) - 1) == int(sizeof(data) - 1) && gzclose(gz) == Z_OK);
}
} // namespace

int main()
{
    const auto root = fs::temp_directory_path() / ("Trainz-downloads-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(root) && fs::create_directory(root / "base"));
    AssetIndex seed;
    seed.records.emplace_back().id = {9, 1, 0};
    seed.tables.status = 7;
    seed.tables.statusValue = 2.5f;
    seed.tables.downloadName = "cursor";
    seed.tables.downloadTime = Jet::Time::TimeStamp();
    seed.tables.downloadEntries = {"file://trainz/cache/list.gz"};
    assert(WriteIndex(root / "assets.tdx", seed));
    {
        AssetStore store(root);
        assert(store.Open(root / "base"));
        InfoQueries info;
        DownloadQueue queue(info);
        Call(queue, store, 236, empty, [](TStream& s) {
            uint8_t idle;
            assert(s.Read(&idle, 1) == 1 && !idle);
        });
        std::ofstream(root / "cache/list.gz") << "not gzip";
        Transfers(queue, store);
        Uploads(queue, store);
        assert(!store.Index().Find(listed) && store.Index().tables.downloadEntries == seed.tables.downloadEntries);
        assert(store.Close());
    }
    Listing(root / "cache/list.gz");
    auto package = [&](const char* directory, int number, const char* file) {
        const auto path = root / directory;
        assert(fs::create_directories(path));
        std::ofstream(path / "config.txt") << "kuid <kuid:9:" << number << ">\nkind \"library\"\ntrainz-build 3.3\n";
        std::ofstream(path / file) << "resource";
    };
    package("editing/draft", 1, "draft.bin");
    package("editing/overlay", 2, "edit.bin");
    package("original/hash-0b/kuid 9 2", 2, "source.bin");
    package("original/hash-0a/kuid 9 3", 3, "source.bin");
    {
        AssetStore store(root);
        assert(store.Open(root / "base"));
        assert(store.Repair(100)); // The four directories above were copied outside the service.
        InfoQueries info;
        DownloadQueue queue(info);
        queue.Tick(store);
        const auto* row = store.Index().Find(listed);
        assert(row && !IsInstalled(*row) && row->text50 == "Listing name" && row->text6c == "CMP;MESH;");
        assert(row->word0c == 999 && row->value40 == 55 && row->build == 3.4f && (row->flags[4] & 0x20));
        assert(store.Index().Find(asset)->text50 == "Local package" && store.Index().Find(asset)->value40 == 42);
        Resources(queue, store);
        Services(queue, store);
        assert(store.Close());
    }
    AssetIndex saved;
    assert(ReadIndex(root / "assets.tdx", saved) && saved.Find(listed) && saved.tables.downloadEntries.empty());
    assert(saved.tables.downloadName == "cursor" && saved.tables.downloadTime == seed.tables.downloadTime && !saved.tables.status);
    fs::remove_all(root);
    std::puts("Downloads: cache, CDP install, cancellation, offline failures and persisted listing passed");
}
