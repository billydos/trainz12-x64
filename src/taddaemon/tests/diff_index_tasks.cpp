#undef NDEBUG
#include "../IndexTasks.h"
#include "../AssetStore.h"
#include "../IndexWriter.h"
#include "../AssetState.h"
#include "../Acs.h"
#include "Stream.h"

#include <windows.h>
#include <cassert>
#include <cstdio>
#include <fstream>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;
constexpr KUID asset{17, 100001, 0}, old{17, 100002, 0}, missing{19, 3, 0};
constexpr auto empty = [](TStream&) {};

auto word(unsigned n) { return [=](TStream& s) { s.Write32(n); }; }
auto text(const char* value) { return [=](TStream& s) { s.WriteString(value); }; }
auto expectWord(unsigned n) { return [=](TStream& s) { assert(s.Read32() == n); }; }
auto expectFlag(bool on)
{
    return [=](TStream& s) { uint8_t flag; assert(s.Read(&flag, 1) == 1 && flag == uint8_t(on)); };
}

void Tree(TStream& s, std::string_view body)
{
    s.Write32(0x24534341); s.Write32(1); s.Write32(0); s.Write32(static_cast<unsigned>(body.size()));
    s.Write(body.data(), static_cast<unsigned>(body.size()));
}

void VersionLifecycle(AssetStore& store, bool reopen)
{
    constexpr KUID first{8, 42, 1}, newer{8, 42, 3};
    constexpr KUID prior{8, 41, 127}, other{8, 43, 7};
    const auto& index = store.Index();
    const auto source = store.Root() / "incoming";
    const auto config = [](const fs::path& path, KUID id, unsigned replaces, bool valid = true) {
        std::ofstream(path / "config.txt") << "kuid <kuid2:8:42:" << id.revision << ">\n"
            "obsolete-table { previous <kuid:8:" << replaces << "> }\n"
            "kind \"library\"\ncategory-class \"YL\"\ntrainz-build 3.3\nusername \"Library\"\n"
            "kuid-table { part <kuid:17:100001> }\n" << (valid ? "" : "mesh-table { default { mesh \"missing.im\" } }\n");
    };
    const auto install = [&](KUID id, unsigned replaces, bool valid = true) {
        config(source, id, replaces, valid);
        KUID installed;
        assert(store.Install(source, installed) == valid);
        if (valid) assert(installed == id);
    };
    const auto enable = [&](uint8_t enabled) {
        Jet::DynamicBuffer message, reply;
        TBuffer in(message), out(reply);
        in.WriteKUID(newer);
        in.Write(&enabled, 1);
        in.Seek(0);
        assert(store.Update(51, in, out) && (index.Find(newer)->flags[4] & 1) == enabled);
    };
    const auto state = [&](bool current, bool obsolete) {
        Jet::DynamicBuffer message, reply;
        TBuffer in(message), out(reply);
        in.WriteKUID(first);
        in.Write32(8);
        in.Seek(0);
        InfoQueries info;
        assert(info.Dispatch(21, 1, store, in, out));
        out.Seek(0);
        assert(out.ReadKUID() == first && !out.Read32() && !out.Read32() && !out.Read32());
        uint8_t flags[2];
        assert(out.Read(flags, 2) == 2 && flags[0] == uint8_t(current) && flags[1] == uint8_t(obsolete));
        assert(IsObsolete(index, *index.Find(first)) == obsolete);
    };
    if (!reopen) {
        assert(fs::create_directory(source));
        install(first, 41);
        assert(ResolveSecondary(index, prior) == first);
        state(true, false);
        // The second member fails after staging the first. Neither map may publish early.
        const auto stage = store.Root() / ".package-versions" / "new";
        const auto target = store.Root() / "packages" / "versions";
        const auto item = stage / "content" / PackageLeaf(newer);
        assert(fs::create_directories(item));
        config(item, newer, 43);
        const KUID ids[] = {newer, {8, 45, 0}};
        assert(!store.InstallPackage(stage, target, ids));
        assert(!index.Find(newer) && !fs::exists(target) && ResolvePrimary(index, other) == other);
        assert(ResolveSecondary(index, prior) == first && ResolveSecondary(index, other) == other);
        assert(store.InstallPackage(stage, target, {&newer, 1}));
        assert(ResolveSecondary(index, prior) == newer && ResolveSecondary(index, other) == newer);
        install(newer, 44, false);
        assert(ResolveSecondary(index, other) == newer && !index.mappings.contains({8, 44, 0}));
        enable(0); // 4B470A changes the bit; only a subsequent refresh rebuilds the maps.
        state(true, true);
        install(newer, 44);
        assert(ResolvePrimary(index, other) == other && ResolveSecondary(index, prior) == first);
        state(false, false);
        enable(1);
        install(newer, 43);
    }
    state(true, true);
    assert(ResolvePrimary(index, first) == newer && ResolveSecondary(index, first) == newer);
    assert(ResolveSecondary(index, other) == newer && index.tables.directMappings.at(prior) == first);
    const auto path = store.Directory(newer);
    std::vector<KUID> edges;
    assert(fs::exists(path / "config.chump") && index.dependencies->Forward(newer, edges));
    assert(edges == std::vector<KUID>{asset});
    if (reopen) {
        assert(store.Remove(newer) && !fs::exists(path) && !IsInstalled(*index.Find(newer)));
        assert(index.dependencies->Forward(newer, edges) && edges.empty());
        assert(ResolvePrimary(index, first) == newer && ResolveSecondary(index, first) == first);
        assert(ResolveSecondary(index, prior) == first && ResolvePrimary(index, prior) == newer);
        assert(ResolveSecondary(index, other) == other && ResolvePrimary(index, other) == other);
        state(false, false);
    }
}

void Exercise(AssetStore& store, bool reopen)
{
    IndexTasks tasks;
    auto call = [&](unsigned command, auto encode, auto check, bool success = true) {
        Jet::DynamicBuffer message, reply;
        TBuffer in(message), out(reply);
        encode(in);
        in.Seek(0);
        assert(!in.Failed() && tasks.Dispatch(command, 1, store, in, out) == success);
        if (success) {
            assert(in.AtEnd() && !in.Failed());
            out.Seek(0);
            check(out);
            assert(out.AtEnd() && !out.Failed());
        }
    };
    const auto& index = store.Index();
    const std::string label("\x0a\0\0\0\x05text\0\x03ok\0", 14);
    auto readLabel = [&](TStream& s) {
        IndexTree tree;
        assert(Acs::ReadTree(s, tree) && tree.data == label);
    };
    auto named = [](TStream& s) { s.WriteKUID(asset); s.WriteString("view"); s.Write32(35); };
    auto id = [](TStream& s) { s.WriteKUID(asset); };
    auto entry = [&](TStream& s) { id(s); s.WriteString("MiXeD"); };
    if (!reopen) {
        call(59, empty, expectWord(unsigned(-2)));
        call(95, word(100), empty);
        call(243, empty, expectWord(unsigned(-2)));
        call(244, word(17), empty);
        call(243, empty, expectWord(17));
        call(47, [&](TStream& s) { s.WriteKUID(old); id(s); }, empty);
        call(58, empty, [](TStream& s) { assert((s.ReadKUID() == KUID{17, 100003, 0})); });
        call(95, word(310000), empty);
        call(95, word(0), empty);
        call(244, word(unsigned(-2)), empty);
        call(74, [&](TStream& s) {
            s.Write32(2); s.WriteKUID({5, 5, 0}); s.WriteKUID(missing); s.Write32(31);
        }, empty, false);
        assert(!index.secondaryMappings.contains({5, 5, 0}) && index.Find(missing)->word0c == UINT32_MAX);
        call(47, [](TStream& s) { s.WriteKUID({5, 6, 0}); s.WriteKUID(missing); }, empty);
        call(74, [&](TStream& s) {
            s.Write32(3);
            s.WriteKUID({5, 5, 0}); id(s); s.Write32(31);
            // The first size is sent through a redirect, the second directly.
            s.WriteKUID({5, 7, 0}); s.WriteKUID({5, 6, 0}); s.Write32(32);
            s.WriteKUID({5, 10, 0}); s.WriteKUID(missing); s.Write32(99);
        }, [](TStream& s) { assert(s.Read32() == 2 && s.Read32() == 1 && s.Read32() == 2); });
        call(74, word(0), expectWord(0));
        {
            // Resolve the target's missing dependency within the same batch.
            constexpr KUID alias{5, 9, 0};
            DependencyDatabase db;
            assert(db.Open(":memory:") && db.Replace(asset, {&alias, 1}));
            auto& mutableIndex = store.MutableIndex();
            const auto* attached = index.dependencies;
            mutableIndex.dependencies = &db;
            auto& target = mutableIndex.records[index.Find(asset) - index.records.data()];
            target.flags[5] |= 6;
            call(74, [&](TStream& s) {
                s.Write32(1); id(s); id(s); s.Write32(UINT32_MAX);
            }, [](TStream& s) { assert(s.Read32() == 1 && s.Read32() == 0); });
            call(74, [&](TStream& s) {
                s.Write32(1); s.WriteKUID(alias); id(s); s.Write32(42);
            }, expectWord(0));
            assert(HasMissingDependencies(index, target) == false);
            db.Close();
            call(74, [&](TStream& s) {
                s.Write32(1); id(s); id(s); s.Write32(42);
            }, empty, false);
            mutableIndex.dependencies = attached;
        }
        call(47, [&](TStream& s) { id(s); s.WriteKUID(old); }, empty);
        assert(ResolvePrimary(index, asset) == asset);
        call(47, [&](TStream& s) { s.WriteKUID({5, 8, 0}); s.WriteKUID(old); }, empty);
        call(101, [&](TStream& s) { s.WriteString("prefs"); Tree(s, label); }, empty);
        call(101, [&](TStream& s) { s.WriteString("prefs"); Tree(s, {}); s.Write32(8); }, empty, false);
        call(25, [&](TStream& s) { named(s); Tree(s, label); }, empty);
        call(25, [&](TStream& s) { named(s); Tree(s, "broken"); }, empty, false);
        call(120, id, expectFlag(false));
        auto readEmpty = [](TStream& s) {
            IndexTree tree;
            assert(Acs::ReadTree(s, tree) && tree.data.empty());
        };
        call(121, [&](TStream& s) { id(s); s.WriteString(""); }, readEmpty);
        call(120, id, expectFlag(false));
        call(121, entry, readEmpty);
        call(120, id, expectFlag(true));
        call(122, [&](TStream& s) { entry(s); Tree(s, label); }, empty);
        call(122, [&](TStream& s) { entry(s); Tree(s, {}); s.Write32(1); }, empty, false);
        call(123, [&](TStream& s) { id(s); s.Write32(1); }, empty, false);
        call(6, text("../outside.bin"), expectFlag(false));
        call(6, text("assets.tdx"), expectFlag(false));
        call(6, text("keywords.bin"), expectFlag(true));
        call(6, text("keywords.bin"), expectFlag(true));
        assert(fs::copy_file(store.Root() / "keywords.bin", store.Root() / "bad.bin"));
        std::ofstream(store.Root() / "bad.bin", std::ios::binary | std::ios::app).put('x');
        auto* r = const_cast<AssetRecord*>(index.Find(asset));
        r->text4c.clear(); r->BuildSearchText();
        call(7, text("absent.bin"), expectFlag(false));
        call(7, text("bad.bin"), expectFlag(false));
        assert(r->text4c.empty());
        call(7, text("keywords.bin"), expectFlag(true));
        std::string language;
        assert(Acs::SetTag(language, {"language", std::string_view("RU\0", 3), 3}));
        call(101, [&](TStream& s) { s.WriteString("internet"); Tree(s, language); }, empty);
        call(73, empty, empty);
        call(130, word(0), empty, false);
        assert(index.tables.marker == -2);
        call(130, empty, empty);
    }
    call(59, empty, expectWord(17));
    assert((index.tables.ReadKUID("kuid-generator", "base-kuid") == KUID{17, 310000, 0}));
    assert(index.Find(missing)->word0c == 32 && index.Find(asset)->word0c == UINT32_MAX);
    assert(ResolvePrimary(index, old) == asset && ResolveSecondary(index, old) == asset);
    assert(ResolvePrimary(index, {5, 8, 0}) == asset && index.tables.directSecondaryMappings.at({5, 8, 0}) == old);
    assert(index.Find(asset)->text4c == "blue;freight;car");
    assert(index.Find({22, 1, 0})->text50 == "Local name");
    if (reopen) {
        auto refresh = [&](std::string_view name, std::string_view expected) {
            std::ofstream(store.Root() / "editing/test/config.txt", std::ios::binary)
                << "kuid <kuid:22:1>\nkind \"scenery\"\ntrainz-build 3.5\nusername \"" << name << "\"\n";
            call(73, empty, empty);
            assert(index.Find({22, 1, 0})->text50 == expected);
        };
        refresh("\x93Local title\x94", "Local title");
        refresh("\xd0\x94", "\xd0\x94"); // A trailing 0x94 can be part of a UTF-8 character.
        refresh("", "\xd0\x94"); // No localized untitled resource in the offline store.
    }
    assert(index.tables.marker == -1 && index.settings.at({"prefs", "text"}) == "ok");
    call(24, named, readLabel);
    call(24, [&](TStream& s) { id(s); s.WriteString("view"); s.Write32(36); }, [](TStream& s) {
        IndexTree tree; assert(Acs::ReadTree(s, tree) && tree.data.empty());
    });
    call(120, id, expectFlag(true));
    call(121, [&](TStream& s) { id(s); s.WriteString("mixed"); }, readLabel);
    call(90, word(99), [](TStream& s) { assert(s.Read32() == 12 && s.ReadString() == "example"); });
    call(90, word(12345), [](TStream& s) { assert(s.Read32() == UINT32_MAX && s.ReadString() == "#12345"); });
    call(90, word(unsigned(-2)), [](TStream& s) { assert(s.Read32() == UINT32_MAX && s.ReadString() == "unknown"); });
    for (auto name : {"EXAMPLE", "#99"})
        call(91, text(name), [](TStream& s) { assert(s.Read32() == 12 && s.Read32() == 99 && s.ReadString() == "example"); });
    call(91, text("unknown person"), [](TStream& s) { assert(s.Read32() == UINT32_MAX && !s.Read32() && !s.Read32()); });
    call(94, [](TStream& s) { s.Write32(99); s.Write("", 1); }, expectFlag(false));
    call(94, [](TStream& s) { s.Write32(99); s.Write("\1", 1); }, expectFlag(true));
    call(94, word(99), empty, false);
    call(131, empty, empty, false);
    call(132, empty, empty, false);
    call(133, empty, empty, false);
    call(134, empty, expectWord(0));
    call(182, empty, [](TStream& s) { assert(s.ReadString() == "7f000000000000ac"); });
    call(183, empty, expectFlag(true));
    call(182, word(0), empty, false);
    call(183, word(0), empty, false);
    if (reopen) {
        call(58, empty, [](TStream& s) { assert((s.ReadKUID() == KUID{17, 310001, 0})); });
        call(123, id, empty);
        call(120, id, expectFlag(false));
        call(101, [&](TStream& s) { s.WriteString("prefs"); Tree(s, {}); }, empty);
        assert(!index.settings.contains({"prefs", "text"}) && !index.tables.sections.contains("prefs"));
    }
}
} // namespace

int main()
{
    const auto root = fs::temp_directory_path() / ("Trainz-index-tasks-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(root) && fs::create_directories(root / "editing/test"));
    std::ofstream(root / "editing/test/config.txt") << "kuid <kuid:22:1>\nkind \"scenery\"\ntrainz-build 3.5\n"
        "username \"Default\"\nusername-ru \"Local name\"\n";
    AssetIndex seed;
    auto& r = seed.records.emplace_back();
    r.id = asset; r.text50 = "Freight Car"; r.text4c = "blue";
    r.text60 = "hash-00\\kuid 17 100001"; r.text64 = "builtin\\ts12a";
    r.flags[4] = 0x81; r.flags[5] = 1;
    seed.records.emplace_back().id = missing;
    seed.tables.authors.push_back({"example", 12, 99});
    seed.tables.identifier[0] = 0x7f; seed.tables.identifier[7] = 0xac;
    seed.tables.marker = -2; seed.tables.build = 61388;
    assert(WriteIndex(root / "assets.tdx", seed));
    for (bool reopen : {false, true}) {
        AssetStore store(root);
        assert(store.Open(root / "base"));
        Exercise(store, reopen);
        VersionLifecycle(store, reopen);
        assert(store.Close());
    }
    AssetIndex restored;
    assert(ReadIndex(root / "assets.tdx", restored));
    assert((ResolveSecondary(restored, {8, 42, 1}) == KUID{8, 42, 1}));
    assert((ResolvePrimary(restored, {8, 42, 1}) == KUID{8, 42, 3}));
    assert(restored.tables.kuidData.empty() && !restored.tables.sections.contains("prefs"));
    fs::remove_all(root);
    std::puts("Index tasks: private backups, named data, aliases, generator, settings, authors and reload passed");
}
