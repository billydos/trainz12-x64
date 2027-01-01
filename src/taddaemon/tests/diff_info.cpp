#undef NDEBUG
#include "../AssetFilter.h"
#include "../AssetStore.h"
#include "../InfoQueries.h"
#include "../IndexTasks.h"
#include "../PackageTasks.h"
#include "Stream.h"

#include <windows.h>
#include <cassert>
#include <fstream>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;
using namespace std::string_literals;
constexpr KUID asset{1, 21, 0}, builtin{447264, 1022, 0}, missing{9, 127, 2};

std::string Word(unsigned value) { return {reinterpret_cast<const char*>(&value), 4}; }
std::string Text(std::string value) { return Word(unsigned(value.size() + 1)) + value + '\0'; }
std::string Tree(const std::string& data) { return "ACS$" + Word(1) + Word(0) + Word(unsigned(data.size())) + data; }
std::string Tag(const std::string& name, char type, const std::string& data)
{
    return Word(unsigned(name.size() + data.size() + 3)) + char(name.size() + 1) + name + '\0' + type + data;
}

// A v102 Jet archive with text config and one ordinary member, no external fixtures.
void Archive(const fs::path& path)
{
    std::string members, entries;
    auto add = [&](const char* name, const std::string& data) {
        std::string entry = "hash-08/kuid 447264 1022/"s + name;
        entry.resize(260);
        entry += Word(unsigned(data.size())) + Word(unsigned(data.size()));
        entry.resize(288);
        members += "FIL " + Word(unsigned(288 + data.size())) + entry;
        entries += Word(unsigned(44 + members.size())) + Word(unsigned(data.size())) + entry;
        members += data;
    };
    add("config.txt", "kuid <kuid:447264:1022>\ntrainz-build 3.4\ndescription \"Station\"\n"
                      "thumbnails { 0 { image \"station.jpg\" } }\n");
    add("a.dat", "one");
    std::ofstream out(path, std::ios::binary);
    out << "ARCHINFO" << Word(32) << "0CRA" << Word(0x102) << Word(2) << Word(unsigned(44 + members.size()))
        << Word(61388) << std::string(12, '\0') << members << "IDX " << Word(unsigned(entries.size())) << entries;
    assert(out);
}

void Exercise(const fs::path& dir)
{
    const auto root = dir / "UserData", package = root / "local/hash-14/kuid 1 21";
    fs::create_directories(package);
    fs::create_directories(dir / "Builtin");
    fs::create_directories(dir / "prebuilt");
    const auto text = Tag("description", 3, "House\0"s);
    const auto image = [](const char* name, unsigned pixels) {
        return Tag("image", 3, std::string(name) + '\0') + Tag("width", 1, Word(pixels));
    };
    const auto local = Tag("kuid", 13, Word(1) + Word(21)) + Tag("kind", 3, "scenery\0"s) +
        Tag("trainz-build", 2, Word(0x40400000)) + text + Tag("thumbnails", 0,
            Tag("0", 0, image("small.jpg", 60)) + Tag("1", 0, image("large.jpg", 150)));
    std::ofstream(package / "config.chump", std::ios::binary) << Tree(local);
    std::ofstream(package / "large.jpg", std::ios::binary) << "abc";
    Archive(dir / "Builtin/ts12a.ja");
    AssetStore store(root);
    assert(store.Open(dir / "prebuilt"));
    auto& index = store.MutableIndex();
    assert(index.records.size() == 1 && index.records.front().id == asset);
    // Put the child in a different snapshot block from its cached parent.
    for (int i = 1; i < 256; ++i) index.records.emplace_back().id = {2, i, 0};
    constexpr KUID remote{2, 1, 0}, negative{-2, 17, 127};
    index.records[2].id = negative;
    auto& b = index.records.emplace_back();
    b.id = builtin;
    b.text64 = "builtin\\ts12a";
    b.text60 = "hash-08\\kuid 447264 1022";
    b.flags[5] = 1;
    b.build = 3.4f;
    auto& a = index.records.front();
    a.text50 = "House";
    a.text54 = "Home";
    a.text6c = "TX;ENV;SY";
    a.text70 = "US";
    a.text74 = "2000s";
    a.text4c = "";
    a.word0c = 42;
    a.flags[4] = 0x15;
    a.flags[5] = 0xc5;
    a.flags[6] = 4;
    a.flags[12] = 0x1e;
    a.build = 3;
    a.rating = 3;
    a.value30 = 1;
    a.value38 = 2;
    a.value40 = 3;
    a.linked = missing;
    index.mappings[missing] = builtin;
    index.Rebuild();

    InfoQueries queries;
    auto rpc = [&](unsigned cmd, auto encode, bool valid = true) {
        Jet::DynamicBuffer message, result;
        TBuffer input(message), output(result);
        encode(input);
        input.Seek(0);
        assert(queries.Dispatch(cmd, 1, store, input, output) == valid);
        if (!valid) assert(!result.size);
        return result.size ? std::string(reinterpret_cast<const char*>(result.data), result.size) : std::string{};
    };
    auto call = [&](unsigned cmd, KUID id, unsigned options = 0) {
        return rpc(cmd, [=](TStream& s) {
            s.WriteKUID(id);
            if (cmd == 23) s.Write(&options, 1);
            if (cmd == 21 || cmd == 29 || cmd == 48) s.Write32(options);
        });
    };
    const auto noPath = Word(0) + Text("");
    const auto emptyPackage = Tag("compression", 3, "");
    const auto lzss = Tag("compression", 3, "LZSS\0"s);
    const auto localPath = Text("local") + Text("hash-14\\kuid 1 21/");
    assert(call(20, missing) == Tree(""));
    assert(call(23, missing) == noPath);
    assert(call(28, missing) == Text(""));
    assert(call(29, missing) == noPath + Word(0) + Word(0));
    assert(call(48, missing) == Tree(emptyPackage));
    assert(call(28, remote) == Text("<< Downloading description... >>"));
    assert(call(29, remote) == noPath + Word(0) + Word(UINT_MAX));
    assert(call(28, negative) == Text(""));
    assert(call(29, negative) == noPath + Word(0) + Word(0));
    fs::create_directories(root / "cache/thumbnails");
    const auto cached = "thumbnails/kuid2 9 127 2.jpg";
    std::ofstream(root / "cache" / cached) << "preview";
    assert(call(29, missing) == Text("cache") + Text(cached) + Word(0) + Word(1));
    assert(call(20, asset) == Tree(local));
    assert(call(23, asset) == localPath);
    a.flags[5] |= 8;
    assert(call(23, asset) == noPath && call(23, asset, 255) == localPath);
    a.flags[5] &= ~8;
    assert(call(28, asset) == Text("House"));
    a.text48 = "Edited";
    assert(call(28, asset) == Text("Edited"));
    const auto large = Text("local") + Text("hash-14\\kuid 1 21\\large.jpg") + Word(0) + Word(1);
    assert(call(29, asset, 100) == large);
    assert(call(29, asset, 0x40000096) == large); // A 2^30 deficit doubles to INT_MIN.
    std::ofstream(package / "small.jpg") << "small";
    assert(call(29, asset, 90) == Text("local") + Text("hash-14\\kuid 1 21\\small.jpg") + Word(0) + Word(1));
    assert(fs::remove(package / "small.jpg"));
    assert(call(48, asset, 1) == Tree(local + lzss + Tag("files", 0, Tag("large.jpg", 4, Word(3) + "\0abc"s))));
    assert(fs::remove(package / "large.jpg"));
    std::ofstream(package / "large.texture") << "compiled";
    std::ofstream(package / "large.texture.txt") << "source";
    assert(call(48, asset, 2) == Tree(local + emptyPackage + Tag("files", 0, Tag("large.texture.txt", 4, "source"))));
    std::ofstream(package / "bad.ext") << "unsupported";
    assert(call(48, asset, 1) == Tree(lzss));
    assert(fs::remove(package / "bad.ext"));
    // A bad chump falls through to text. The indexed build is still 3.0.
    std::ofstream(package / "config.chump", std::ios::binary) << "ACS$";
    assert(call(20, asset) == Tree("") && call(23, asset) == noPath && call(23, asset, 1) == localPath);
    assert(call(48, asset) == Tree(emptyPackage));
    std::ofstream(package / "config.txt") << "kuid <kuid:1:21>\ntrainz-build 2.4\n";
    const auto legacy = Tag("kuid", 13, Word(1) + Word(21)) + Tag("trainz-build", 2, Word(0x4019999a));
    assert(call(20, asset) == Tree(legacy));
    assert(call(48, asset, 2) == Tree(legacy + Tag("asset-filename", 3, "kuid 1 21\0"s) + emptyPackage +
                                      Tag("files", 0, Tag("large.texture.txt", 4, "source"))));
    std::ofstream(package / "config.chump", std::ios::binary) << Tree(local);
    assert(call(20, asset) == Tree(local));
    const auto archive = Tag("kuid", 13, Word(447264) + Word(1022)) + Tag("trainz-build", 2, Word(0x4059999a)) +
                         Tag("description", 3, "Station\0"s) +
                         Tag("thumbnails", 0, Tag("0", 0, Tag("image", 3, "station.jpg\0"s)));
    assert(call(20, builtin) == Tree(archive));
    assert(call(23, builtin, 1) == Text(b.text64) + Text(b.text60));
    assert(call(28, builtin) == Text("Station"));
    assert(call(48, builtin) == Tree(archive + emptyPackage + Tag("files", 0, Tag("a.dat", 4, "one"))));
    b.text5c = "editing\\Station";
    fs::create_directories(root / b.text5c);
    std::ofstream(root / b.text5c / "config.txt") << "description \"Draft\"\n";
    std::ofstream(root / b.text5c / "station.jpg") << "edit preview";
    assert(call(20, builtin) == Tree(archive) && call(28, builtin) == Text("Station"));
    assert(call(23, builtin) == Text(b.text64) + Text(b.text60));
    assert(call(29, builtin, 32) == Text("editing") + Text("Station\\station.jpg") + Word(0) + Word(1));
    assert(call(48, builtin, 1) == Tree(lzss));
    b.text5c.clear();
    b.text64 = "builtin\\missing";
    assert(call(23, builtin) == noPath);
    assert(call(23, builtin, 1) == Text(b.text64) + Text(b.text60));
    b.flags[5] &= ~1;
    assert(call(23, builtin, 1) == noPath);
    b.flags[5] |= 1;
    assert(call(20, builtin) == Tree(""));
    assert(call(48, builtin) == Tree(emptyPackage));
    a.text64 = b.text64;
    a.text60 = "hash-14\\kuid 1 21";
    a.flags[12] &= ~4;
    assert(call(20, asset) == Tree(local) && call(23, asset) == noPath);
    assert(call(23, asset, 1) == Text(a.text64) + Text(a.text60));
    a.text64 = "original";
    const auto original = root / a.text64 / a.text60;
    fs::create_directories(original);
    std::ofstream(original / "config.chump", std::ios::binary) << Tree(legacy);
    assert(call(23, asset) == Text("original") + Text(a.text60));
    a.text5c = "editing\\Station";
    a.text68.clear();
    assert(call(20, asset) == Tree(legacy));
    a.text5c.clear();
    a.text68 = "local\\" + a.text60;
    a.flags[12] |= 4;
    assert(call(23, asset) == localPath);
    a.text64.clear();
    a.text60.clear();

    const auto badId = Word(127) + Word(0x4000009);
    auto miss = badId + std::string(101, '\0');
    miss[20] = 1;
    miss.replace(53, 4, Word(UINT_MAX));
    miss[68] = '\xff';
    miss.replace(100, 8, std::string(8, '\xff'));
    assert(call(21, missing, UINT_MAX) == miss);
    const char flags[] = {1,0,1,1,0,1,0,0, 0,0,0,0,0,0,0,0, 1,1,1,1,0};
    const auto hit = Word(21) + Word(1) + Text("Home") + Text("US") + Text("") + std::string(flags, 21) +
        Word(1) + Word(0) + Text("2000s") + Word(42) + Text("textureenv") + Text("TX;ENV;SY") + "\1\0\1"s +
        Word(3) + Word(0x40400000) + Word(1) + Word(0) + Word(2) + Word(0) + Word(3) + Word(0) + Word(1022) + Word(447264) + '\1';
    assert(call(21, asset, 63) == hit);
    auto named = hit;
    named.replace(8 + Text("Home").size() + Text("US").size() + Text("").size() + 21 + 4, 4, Text("#1"));
    assert(call(21, asset, 127) == named);
    assert(rpc(70, [](TStream& s) {
        s.Write32(63); s.Write32(3); s.WriteKUID(asset); s.WriteKUID(missing); s.WriteKUID(asset);
    }) == hit + miss + hit);
    assert(rpc(70, [](TStream& s) { s.Write32(0); s.Write32(0); }).empty());
    rpc(70, [](TStream& s) { s.Write32(8); }, false);
    rpc(70, [](TStream& s) { s.Write32(0); s.Write32(0); s.WriteKUID(asset); }, false);
    rpc(70, [](TStream& s) { s.Write32(0); s.Write32(2); s.WriteKUID(asset); }, false);
    rpc(70, [](TStream& s) { s.Write32(0); s.Write32(UINT_MAX); }, false);
    rpc(23, [](TStream& s) { s.WriteKUID(asset); }, false);
    rpc(20, [](TStream& s) { s.WriteKUID(asset); s.Write32(1); }, false);
    rpc(28, [](TStream& s) { s.Write32(21); }, false);
    for (unsigned cmd : {21u, 29u, 48u})
        rpc(cmd, [](TStream& s) { s.WriteKUID(asset); s.Write("bad", 3); }, false);

    DependencyDatabase graph;
    constexpr KUID alias{42, 17, 0};
    assert(graph.Open(":memory:") && graph.Replace(asset, {&alias, 1}));
    const auto* attached = index.dependencies;
    index.dependencies = &graph;
    b.flags[4] = 0x81;
    b.flags[5] = 0x81;
    auto filter = [&](unsigned key, bool found) {
        Jet::DynamicBuffer request, reply;
        TBuffer in(request), out(reply);
        in.Write32(0x626f6f6c); in.Write32(key); in.Seek(0);
        assert(FilterAssets(index, in, out));
        out.Seek(0);
        assert(out.Read32() == unsigned(found));
        if (found) assert(out.ReadKUID() == asset);
        assert(out.AtEnd() && !out.Failed());
    };
    auto savedParent = [&] {
        AssetIndex saved;
        assert(store.Flush() && ReadIndex(root / "assets.tdx", saved));
        assert(saved.Find(asset) && !(saved.Find(asset)->flags[5] & 0x44));
    };
    a.flags[5] = 0xe7; // Both dependency checks cached positive.
    assert(store.MarkDirty(2) && store.Flush());
    filter(12, true);
    filter(13, true);
    const auto subset = call(21, asset, 128);
    assert(subset.size() == 109 && subset[32] == 1 && subset[33] == 0);
    assert(call(23, asset) == noPath);
    {
        IndexTasks tasks;
        Jet::DynamicBuffer request, reply;
        TBuffer in(request), out(reply);
        in.WriteKUID(alias); in.WriteKUID(builtin); in.Seek(0);
        assert(tasks.Dispatch(47, 1, store, in, out));
    }
    filter(12, false);
    filter(13, false);
    assert(call(23, asset) == localPath);
    savedParent();
    a.flags[5] = 0xc5; // Both dependency checks cached negative.
    assert(store.MarkRowDirty(a, 2) && store.Flush());
    {
        PackageTasks tasks;
        Jet::DynamicBuffer request, reply;
        TBuffer in(request), out(reply);
        in.WriteKUID(builtin); in.Seek(0);
        assert(tasks.Dispatch(62, 1, store, in, out));
    }
    filter(12, false);
    filter(13, true);
    assert(call(23, asset) == noPath);
    savedParent();

    graph.Close();
    rpc(23, [](TStream& s) { s.WriteKUID(asset); s.Write("", 1); }, false);
    assert(call(23, asset, 1) == localPath);
    rpc(21, [](TStream& s) { s.WriteKUID(asset); s.Write32(128); }, false);
    rpc(70, [](TStream& s) { s.Write32(8); s.Write32(1); s.WriteKUID(asset); }, false);
    b.flags[5] |= 0x44;
    rpc(21, [](TStream& s) { s.WriteKUID(builtin); s.Write32(8); }, false);
    index.dependencies = attached;
    assert(store.Close());
}

void Layers(const fs::path& dir)
{
    const auto root = dir / "UserData", prebuilt = dir / "prebuilt";
    const auto original = root / "original/hash-14/kuid 1 21", local = root / "local/hash-14/kuid 1 21";
    const auto overlay = root / "local/hash-08/kuid 447264 1022";
    fs::create_directories(prebuilt);
    fs::create_directories(dir / "Builtin");
    Archive(dir / "Builtin/ts12a.ja");
    AssetIndex seed;
    seed.tables.build = 61388;
    auto& mounted = seed.records.emplace_back();
    mounted.id = builtin;
    mounted.text64 = "builtin\\ts12a";
    mounted.text60 = "hash-08\\kuid 447264 1022";
    mounted.text54 = "Middle";
    mounted.flags[4] = 0xc1;
    mounted.flags[12] = 0x18; // edit, but serve the mounted path
    assert(WriteIndex(prebuilt / "assets.tdx", seed));
    const auto config = [](const fs::path& path, const char* id, const char* name, bool link = false) {
        fs::create_directories(path);
        std::ofstream out(path / "config.txt");
        out << "kuid " << id << "\nkind \"library\"\ncategory-class \"YL\"\ntrainz-build 3.3\n"
            << "username \"" << name << "\"\ndescription \"" << name << "\"\n";
        if (link) out << "kuid-table\n{\n  part <kuid:447264:1022>\n}\n";
        assert(out);
    };
    config(overlay, "<kuid:447264:1022>", "Overlay");
    config(original, "<kuid:1:21>", "Zulu", true);
    InfoQueries queries;
    std::vector<KUID> edges;
    const auto check = [&](AssetStore& store, KUID id, const char* name, bool modified, bool editing) {
        Jet::DynamicBuffer message, reply;
        TBuffer in(message), out(reply);
        in.WriteKUID(id); in.Write32(1); in.Seek(0);
        assert(queries.Dispatch(21, 1, store, in, out));
        out.Seek(0);
        assert(out.ReadKUID() == id && out.ReadString() == name && out.ReadString().empty() && out.ReadString().empty());
        uint8_t state[21];
        assert(out.Read(state, sizeof(state)) == sizeof(state));
        assert(state[2] == uint8_t(modified) && state[3] && state[4] == uint8_t(id == builtin) && state[5] && state[6]);
        assert(state[9] == uint8_t(editing) && state[17] && state[18] == uint8_t(id != builtin));
    };
    const auto checkOriginal = [&](AssetStore& store) {
        check(store, asset, "Zulu", false, false);
        const auto* row = store.Index().Find(asset);
        assert(row->text68.empty() && row->text64 == "original" && !row->value38 && row->value30);
        assert(store.Directory(asset) == original && fs::exists(original / "config.txt") && !fs::exists(local));
        assert(store.Index().displayOrder.back() == row);
        assert(store.Index().dependencies->Forward(asset, edges) && edges == std::vector<KUID>{builtin});
    };
    {
        AssetStore store(root);
        assert(store.Open(prebuilt));
        checkOriginal(store);
        check(store, builtin, "Middle", true, false);
        const auto* b = store.Index().Find(builtin);
        assert(b->text50 == "Overlay" && b->text58 == "middle" && store.Directory(builtin) == overlay);
        // 446C19 reads the overlay config; 4BDEE0 still serves the mounted path without commit permission.
        assert(queries.ReadConfig(store, *b).data.find("Overlay") != std::string::npos);
        Jet::DynamicBuffer message, reply;
        TBuffer in(message), out(reply);
        in.WriteKUID(builtin); in.Write("", 1); in.Seek(0);
        assert(queries.Dispatch(23, 1, store, in, out));
        out.Seek(0);
        assert(out.ReadString() == mounted.text64 && out.ReadString() == mounted.text60 && out.AtEnd());
        fs::path edit;
        assert(store.Edit(builtin, edit) && !store.Commit(builtin));
        check(store, builtin, "Middle", true, true);
        assert(store.Revert(builtin) && !fs::exists(edit) && fs::exists(overlay / "config.txt"));
        assert(store.Edit(asset, edit));
        config(edit, "<kuid:1:21>", "Alpha");
        check(store, asset, "Zulu", false, true);
        assert(store.Commit(asset) && !fs::exists(edit) && fs::exists(local / "config.chump"));
        check(store, asset, "Alpha", true, false);
        assert(store.Index().displayOrder.front()->id == asset && fs::exists(original / "config.txt"));
        assert(store.Index().dependencies->Forward(asset, edges) && edges.empty());
        assert(store.Remove(asset));
        checkOriginal(store);
        assert(store.Close());
    }
    AssetStore reopened(root);
    assert(reopened.Open(prebuilt) && reopened.Source() == IndexSource::Primary && !reopened.Dirty());
    checkOriginal(reopened);
    check(reopened, builtin, "Middle", true, false);
    const auto* saved = reopened.Index().Find(builtin);
    assert(saved->flags[12] == mounted.flags[12] && saved->text64 == mounted.text64 && saved->text60 == mounted.text60);
    assert(reopened.Directory(builtin) == overlay && reopened.Close());
}
} // namespace

int main()
{
    std::string body;
    constexpr auto listing = "\xef\xbb\xbf" "catg CMP;MESH;\n";
    assert(LocalAsset::ParseText(listing, body, true) && body == Tag("catg", 3, "CMP;MESH;\0"s));
    assert(LocalAsset::ParseText(listing, body) && body == Tag("catg", 3, "CMP\0"s));
    assert(!LocalAsset::ParseText("a 1\nb {", body) && body.empty());
    const auto dir = fs::temp_directory_path() / ("Trainz-info-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(dir));
    Exercise(dir);
    Layers(dir / "layers");
    fs::remove_all(dir);
}
