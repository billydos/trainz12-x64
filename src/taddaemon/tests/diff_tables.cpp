#undef NDEBUG
#include "../AssetIndex.h"
#include "../IndexTables.h"
#include "../IndexReader.h"
#include "Stream.h"

#include <bit>
#include <chrono>
#include <cstring>
#include <cassert>
#include <cstdio>
#include <fstream>

namespace {
using namespace Trainz;
using namespace std::string_view_literals;

constexpr KUID invalid{-1, -1, 127}, a{1, 2, 0}, b{2, 3, 1}, c{3, 4, 2}, d{-3, 5, 127};

void Tag(TStream& out, std::string_view name, uint8_t type, std::string_view data)
{
    const auto length = static_cast<uint8_t>(name.size() + 1);
    out.Write32(static_cast<unsigned>(data.size()) + 2 + length);
    out.Write(&length, 1);
    out.Write(name.data(), length - 1);
    out.Write("", 1);
    out.Write(&type, 1);
    out.Write(data.data(), static_cast<unsigned>(data.size()));
}

std::string Encode(auto write)
{
    Jet::DynamicBuffer bytes;
    TBuffer out(bytes);
    write(out);
    assert(!out.Failed());
    return {reinterpret_cast<const char*>(bytes.data), bytes.size};
}

void Tree(TStream& out, std::string_view body = {})
{
    out.Write32(0x24534341);
    out.Write32(1);
    out.Write32(0);
    out.Write32(static_cast<unsigned>(body.size()));
    out.Write(body.data(), static_cast<unsigned>(body.size()));
}

std::string Values()
{
    return Encode([](TStream& out) {
        Tag(out, "menu-music", 1, "\1\0\0\0"sv);
        Tag(out, "language", 3, "EN\0"sv);
        Tag(out, "id", 13, "\xfd\xff\xff\xff\5\0\0\0"sv);
        Tag(out, "text-id", 3, "<kuid2:3:4:2>\0"sv);
        Tag(out, "decimal", 3, "-12.5\0"sv);
        Tag(out, "weights", 2, "\0\0\xc0\x3f\0\0\0\x40"sv);
        Tag(out, "nested", 0, "\x08\0\0\0\2x\0\1\1\0\0\0"sv);
    });
}

std::string Tail(unsigned v)
{
    return Encode([&](TStream& out) {
        out.Write32(0); // Legacy map without explicit direct replacement.
        out.WriteKUID(b); out.WriteKUID(a);
        out.WriteKUID(c); out.WriteKUID(b);
        out.WriteKUID(d); out.WriteKUID(b);
        out.WriteKUID(invalid);
        if (v >= 26) {
            out.Write32(1);
            out.WriteKUID(d); out.WriteKUID(a); out.WriteKUID(c);
            out.WriteKUID(invalid);
        }
        out.Write("\1\0", 2); // Embedded dependencies, one nonempty list.
        out.Write32(1); out.WriteKUID(a); out.Write32(1); out.WriteKUID(b); out.Write32(0);
        out.Write32(0); out.Write32(1); out.WriteString("Author"); out.Write32(17); out.Write32(19);
        if (v == 39 || v >= 43) {
            out.Write("", 1); out.Write32(1); out.WriteKUID(c); Tree(out);
        }
        if (v >= 35) {
            out.Write("\0", 2); out.Write32(42); out.Write32(1);
            out.Write("\x17\1", 2); out.WriteKUID(d); out.WriteString("message");
            out.Write("\3", 1); out.Write32(9);
        }
        if (v >= 24 && v <= 37) out.WriteString("one");
        if (v == 36) out.WriteString("two");
        if (v >= 36) out.Write("\7", 1);
        if (v >= 38) Tree(out);
        if (v >= 40) Tree(out);
        if (v >= 25) out.Write("", 1);
        if (v >= 41) Tree(out);
        else if (v >= 30) { out.Write32(0); out.Write32(1); }
        if (v >= 31) { out.Write32(2); out.Write32(3); }
        if (v >= 27) Tree(out, Encode([](TStream& root) { Tag(root, "internet", 0, Values()); }));
        Tree(out);
        out.Write32(0); out.Write32(1); out.Write32(1); out.Write("\1", 1);
        out.Write32(18); out.WriteString("archive"); out.WriteString("label"); out.Write32(23);
        out.Write32(3); out.WriteKUID(a); out.WriteKUID(invalid); out.WriteKUID(d); out.Write32(0x41494e65);
        out.Write32(0xfffffffe);
        out.Write32(3); out.WriteString("metadata"); out.Write32(13); out.Write32(2);
        out.Write32(1); out.WriteString("entry"); out.Write32(0); out.Write32(7); out.Write32(0x3f800000);
        out.Write32(0xdeadd00d); out.Write("12345678", 8);
        if (v <= 41) out.Write("\1", 1);
        else out.Write32(35);
        if (v >= 47) out.Write32(61388);
        if (v >= 49) { out.Write32(2); out.WriteKUID(c); out.WriteKUID(d); }
    });
}

bool Read(std::string_view data, unsigned version, AssetIndex& index)
{
    Jet::DynamicBuffer bytes;
    TBuffer in(bytes);
    assert(in.Write(data.data(), static_cast<unsigned>(data.size())) == data.size());
    in.Seek(0);
    return ReadIndexTables(in, version, index);
}

void CheckVersions()
{
    for (unsigned v = 20; v <= 50; ++v) {
        AssetIndex index;
        if (v == 37) { assert(!Read(Tail(v), v, index)); continue; }
        assert(Read(Tail(v), v, index));
        const auto& t = index.tables;
        assert(index.mappings.at(a) == c && index.mappings.at(b) == d && t.directMappings.at(a) == b);
        if (v >= 26) assert(index.secondaryMappings.at(a) == d && t.directSecondaryMappings.at(a) == c);
        else assert(index.secondaryMappings.empty());
        assert(t.authors.size() == 1 && t.authors[0].name == "Author" && t.authors[0].id == 17);
        assert(t.kuidData.size() == (v == 39 || v >= 43 ? 1u : 0u));
        if (v >= 35) assert(t.messageSerial == 42 && t.messages.at(0).id == d && t.messages[0].text == "message");
        assert(t.flagC4 == (v >= 36));
        assert(index.settings.at({"internet", "language"}) == (v <= 42 ? "US" : "EN"));
        if (v >= 27) {
            assert(index.settings.at({"internet", "menu-music"}) == "1");
            assert(index.settings.at({"internet", "weights"}) == "1.5,2");
            assert(index.settings.at({"internet", "id"}) == "<kuid:-3:5>");
            assert(t.ReadWord("internet", "menu-music", 70) == 1);
            assert(t.ReadWord("internet", "decimal", 70) == static_cast<unsigned>(-12));
            assert(t.ReadKUID("internet", "id") == d && t.ReadKUID("internet", "text-id") == c);
        }
        assert(t.ReadWord("absent", "key", 70) == 70 && t.ReadKUID("absent", "key") == invalid);
        const auto& archive = t.archives.at(0);
        assert(archive.path == "archive" && archive.label == "label" && archive.assets == std::vector<KUID>({a, d}));
        assert(archive.emptySlots == std::vector<unsigned>{1});
        assert(t.InArchive(d) && !t.InArchive(invalid) && !t.InArchive(b));
        assert(t.marker == (v >= 32 ? -2 : 0) && t.downloadTime == 0x20000000dULL);
        assert(t.downloadVersion == 3 && t.downloadName == "metadata");
        assert(t.downloadEntries.at(0) == "entry" && t.status == 7 && t.statusValue == 1.0f);
        assert(t.state == (v <= 41 ? 100u : 35u) && t.build == (v >= 47 ? 61388u : 0u));
        assert(index.listed.contains(d) == (v >= 49));
        if (v == 50) {
            auto section = [&](const char* name) {
                return Encode([&](TStream& out) { assert(t.WriteSection(out, name)); });
            };
            assert(section("absent") == Encode([](TStream& out) { Tree(out); }));
            assert(section("internet") == Encode([](TStream& out) { Tree(out, Values()); }));
        }
    }
}

void CheckMalformed()
{
    const std::string good = Tail(50);
    AssetIndex index;
    index.mappings.emplace(a, b);
    for (size_t i = 0; i < good.size(); ++i) assert(!Read(std::string_view(good).substr(0, i), 50, index));
    assert(!Read(good + "!", 50, index));
    assert(!Read(good, 51, index));
    auto bad = good;
    bad.replace(20, 8, good, 12, 8); // b -> a closes a cycle.
    assert(!Read(bad, 50, index));
    bad = good;
    bad[bad.find("menu-music") - 5] = '\xff'; // Child overruns its parent.
    assert(!Read(bad, 50, index));
    bad = good;
    bad[bad.find("eNIA")] = 0;
    assert(!Read(bad, 50, index));
    bad = good;
    bad.replace(bad.size() - 20, 4, 4, '\xff');
    assert(!Read(bad, 50, index));
    assert(index.mappings.at(a) == b && index.settings.empty() && index.tables.archives.empty());
}

void Recovery()
{
    namespace fs = std::filesystem;
    const auto serial = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = fs::temp_directory_path() / ("diff_tables_" + std::to_string(serial));
    const auto cache = root / "cache", prebuilt = root / "prebuilt";
    assert(fs::create_directory(root) && fs::create_directory(cache) && fs::create_directory(prebuilt));
    const auto primary = root / "assets.tdx", temp = cache / "assets.tdx", backup = cache / "assets.bku";
    const auto save = [](const fs::path& path, const std::string& data) {
        std::ofstream out(path, std::ios::binary);
        assert(out.write(data.data(), data.size()));
    };
    AssetIndex index;
    for (unsigned v : {20u, 50u}) {
        std::string file = Encode([&](TStream& out) {
            out.Write32(0xceeba2db); out.Write32(v); out.Write32(0);
            if (v == 50) out.Write32(0x71);
            out.Write32(1); out.WriteKUID(a);
            for (int i = 0; i < 9; ++i) out.Write32(0);
            out.WriteKUID(b);
            std::string rest(v == 20 ? 17 + 25 + 8 : 26 + 33 + 8 + 5, 0);
            out.Write(rest.data(), static_cast<unsigned>(rest.size()));
        });
        file += Tail(v);
        const auto size = static_cast<unsigned>(file.size());
        std::memcpy(file.data() + 8, &size, 4);
        if (v == 50) {
            for (unsigned i = 16; i < size; ++i)
                file[i] = char(std::rotr(uint8_t(file[i]), int(i + 0x71)) ^ i ^ std::rotr(uint8_t(0x71), int(i / 3)));
        }
        save(primary, file);
        assert(LoadIndex(root, prebuilt, index) == IndexSource::Primary && index.Find(a)->linked == b);
        fs::rename(primary, backup);
        assert(LoadIndex(root, prebuilt, index) == IndexSource::Backup);
        assert(!fs::exists(primary) && fs::file_size(backup) == size);
        save(temp, file);
        save(primary, file.substr(0, size - 1));
        assert(!ReadIndex(primary, index) && index.Find(a)->linked == b);
        assert(LoadIndex(root, prebuilt, index) == IndexSource::Temporary);
        fs::rename(backup, prebuilt / "assets.tdx");
        fs::remove(temp);
        assert(LoadIndex(root, prebuilt, index) == IndexSource::Prebuilt);
        fs::remove(prebuilt / "assets.tdx");
        for (auto offset : {0, 4, 8, 12}) {
            auto bad = file;
            if (offset == 12 && v == 50) continue;
            bad.replace(offset, 4, 4, '\xff');
            save(primary, bad);
            assert(LoadIndex(root, prebuilt, index) == IndexSource::None && index.Find(a)->linked == b);
        }
    }
    fs::remove_all(root);
}

// Optional private fixture: logical bytes after the 286473rd record of the 61388 prebuilt index.
void Prebuilt(const char* path)
{
    std::ifstream file(path, std::ios::binary);
    std::string data(14684961, 0);
    assert(file.read(data.data(), static_cast<std::streamsize>(data.size())) && file.peek() == EOF);
    AssetIndex index;
    assert(Read(data, 50, index));
    assert(index.mappings.size() == 130081 && index.secondaryMappings.size() == 319357);
    assert(index.tables.directMappings.empty() && index.tables.directSecondaryMappings.size() == 82896);
    assert(index.tables.kuidData.size() == 2 && index.tables.messages.size() == 1000);
    assert(index.tables.globalData.data.size() == 3840211 && index.tables.archives.empty());
    assert(index.settings.at({"general", "menu-music"}) == "1" && index.tables.build == 61388);
}
} // namespace

int main(int argc, char** argv)
{
    CheckVersions();
    CheckMalformed();
    Recovery();
    if (argc > 1) Prebuilt(argv[1]);
}
