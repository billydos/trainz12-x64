#undef NDEBUG
#include "../AssetIndex.h"
#include "../IndexReader.h"
#include "../IndexWriter.h"
#include "Stream.h"

#include <windows.h>
#include <bit>
#include <cassert>
#include <chrono>
#include <cstring>
#include <fstream>
#include <future>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;
constexpr KUID a{1, 23, 0}, b{-2, 5, 127}, c{3, -17, 7}, invalid{-1, -1, 127};

void Compare(const AssetIndex& before, const AssetIndex& after)
{
    assert(before.records.size() == after.records.size());
    for (size_t i = 0; i < before.records.size(); ++i) {
        const auto& x = before.records[i];
        const auto& y = after.records[i];
        assert(x.id == y.id && x.linked == y.linked && x.word0c == y.word0c && x.word10 == y.word10);
        assert(std::bit_cast<unsigned>(x.build) == std::bit_cast<unsigned>(y.build));
        assert(x.flags == y.flags && x.rating == y.rating);
        assert(x.value30 == y.value30 && x.value38 == y.value38 && x.value40 == y.value40);
        assert(x.text48 == y.text48 && x.text4c == y.text4c && x.text50 == y.text50 && x.text54 == y.text54);
        assert(x.text58 == y.text58 && x.text5c == y.text5c && x.text60 == y.text60 && x.text64 == y.text64);
        assert(x.text68 == y.text68 && x.text6c == y.text6c && x.text70 == y.text70 && x.text74 == y.text74);
    }
    const auto& x = before.tables;
    const auto& y = after.tables;
    assert(before.mappings == after.mappings && before.secondaryMappings == after.secondaryMappings);
    assert(x.directMappings == y.directMappings && x.directSecondaryMappings == y.directSecondaryMappings);
    assert(x.mappingOrder == y.mappingOrder && x.secondaryMappingOrder == y.secondaryMappingOrder);
    assert(x.authors.size() == y.authors.size());
    for (size_t i = 0; i < x.authors.size(); ++i) {
        const auto& u = x.authors[i]; const auto& v = y.authors[i];
        assert(u.id == v.id && u.secondaryId == v.secondaryId && u.name == v.name);
    }
    auto tree = [](const IndexTree& u, const IndexTree& v) {
        assert(u.version == v.version && u.reserved == v.reserved && u.data == v.data);
    };
    assert(x.kuidData.size() == y.kuidData.size());
    for (size_t i = 0; i < x.kuidData.size(); ++i) {
        assert(x.kuidData[i].first == y.kuidData[i].first);
        tree(x.kuidData[i].second, y.kuidData[i].second);
    }
    assert(x.messageSerial == y.messageSerial && x.messages.size() == y.messages.size());
    for (size_t i = 0; i < x.messages.size(); ++i) {
        const auto& u = x.messages[i]; const auto& v = y.messages[i];
        assert(u.type == v.type && u.id == v.id && u.text == v.text && u.flag == v.flag && u.value == v.value);
    }
    assert(x.flagC4 == y.flagC4 && x.reservedByte == y.reservedByte && x.reservedTime == y.reservedTime);
    tree(x.tree84, y.tree84); tree(x.tree88, y.tree88); tree(x.treeC8, y.treeC8); tree(x.globalData, y.globalData);
    tree(x.settingsRoot, y.settingsRoot);
    assert(x.sections == y.sections && before.settings == after.settings && before.generatorAuthor == after.generatorAuthor);
    assert(x.archives.size() == y.archives.size());
    for (size_t i = 0; i < x.archives.size(); ++i) {
        const auto& u = x.archives[i]; const auto& v = y.archives[i];
        assert(u.flag == v.flag && u.word08 == v.word08 && u.path == v.path && u.label == v.label);
        assert(u.word120 == v.word120 && u.assets == v.assets && u.emptySlots == v.emptySlots);
    }
    assert(x.marker == y.marker && x.downloadVersion == y.downloadVersion && x.downloadName == y.downloadName);
    assert(x.downloadTime == y.downloadTime && x.downloadEntries == y.downloadEntries);
    assert(x.status == y.status && x.reservedWord == y.reservedWord);
    assert(std::bit_cast<unsigned>(x.statusValue) == std::bit_cast<unsigned>(y.statusValue));
    assert(!std::memcmp(x.identifier, y.identifier, 8) && x.state == y.state && x.build == y.build);
    assert(before.listed == after.listed);
}

std::string Tag(std::string name, uint8_t type, const std::string& value)
{
    unsigned n = unsigned(name.size() + 3 + value.size());
    std::string result(reinterpret_cast<const char*>(&n), 4);
    result += char(name.size() + 1);
    result += name;
    result += '\0';
    result += char(type);
    return result + value;
}

AssetIndex Fixture()
{
    AssetIndex index;
    auto& r = index.records.emplace_back();
    r.id = a; r.linked = b; r.word0c = 17; r.word10 = 23; r.rating = 3; r.build = 3.7f;
    r.flags[4] = 0xdb; r.flags[5] = 0xa5; r.flags[6] = 10; r.flags[8] = 1; r.flags[12] = 0x19; r.flags[13] = 1;
    r.value30 = 1; r.value38 = 2; r.value40 = 0xfedcba9876543210ULL;
    r.text48 = "kind"; r.text4c = "keyword"; r.text50 = "Name"; r.text54 = "Title";
    r.text5c = "local"; r.text60 = "builtin"; r.text64 = "package"; r.text68 = "edit";
    r.text6c = "ACTV"; r.text70 = "second"; r.text74.assign(0xfffe, 'x');
    auto& other = index.records.emplace_back();
    other.id = b; other.flags[12] = 12;
    index.mappings = {{a, c}, {b, c}};
    index.secondaryMappings = {{c, b}};
    index.listed = {a, b};
    auto& t = index.tables;
    t.mappingOrder = {b, a}; t.secondaryMappingOrder = {c};
    t.directMappings.emplace(a, b); t.directSecondaryMappings.emplace(c, a);
    t.authors = {{"AuThor", 123, 0}, {"", 42, 17}};
    const auto opaque = Tag("unknown", 99, std::string("x\0y", 3));
    t.kuidData.emplace_back(b, IndexTree{0, 7, opaque});
    t.messages = {{1, b, "message", 3, 5}, {2, invalid, "", 0, 6}};
    t.messageSerial = 30; t.flagC4 = 1; t.reservedByte = 5; t.reservedTime = 0xf001234567ULL;
    t.tree84 = {0, 8, opaque}; t.tree88 = {1, 9, Tag("container", 0, opaque)};
    t.treeC8.reserved = 10; t.globalData = {1, 11, opaque};
    const auto values = opaque + Tag("key", 3, std::string("one\0", 4));
    t.sections = {{"z", values}, {"a", ""}};
    t.settingsRoot = {1, 15, Tag("z", 0, values) + opaque + Tag("a", 0, "") + Tag("z", 0, opaque)};
    index.settings = {{{"z", "unknown"}, ""}, {{"z", "key"}, "one"}};
    t.archives.push_back({1, 19, "archive", "label", 29, {b, c}, {0, 2, 4}});
    t.marker = -2; t.downloadVersion = 2; t.downloadName = "metadata"; t.downloadTime = 0x200000003ULL;
    t.downloadEntries = {"one", "two"}; t.status = 14; t.statusValue = 2.25f; t.reservedWord = 8;
    std::memcpy(t.identifier, "12345678", 8); t.state = 27; t.build = 61388;
    index.Rebuild();
    return index;
}

// A physical short write need not set the underlying stream's error flag.
class Limited final : public TStream {
public:
    Limited(std::string& data, unsigned limit, unsigned ignoreSeek = 0)
        : bytes(data), remaining(limit), blocked(ignoreSeek) {}
    unsigned Position() const override { return offset; }
    unsigned Size() override { return unsigned(bytes.size()); }
    bool IsOpen() const override { return true; }
    bool AtEnd() const override { return offset == bytes.size(); }
private:
    std::string& bytes;
    unsigned offset = 0;
    unsigned remaining, blocked;
    unsigned ReadRaw(void*, unsigned) override { Fail(2); return 0; }
    void SeekRaw(int delta, Origin from) override
    {
        assert(from == Origin::Start && unsigned(delta) <= bytes.size());
        if (unsigned(delta) != blocked) offset = unsigned(delta);
    }
    unsigned WriteRaw(const void* src, unsigned count) override
    {
        if (count > remaining) count = remaining;
        remaining -= count;
        bytes.replace(offset, count, static_cast<const char*>(src), count);
        offset += count;
        return count;
    }
};

void Selection(const fs::path& root, const std::string& image)
{
    const auto cache = root / "cache", prebuilt = root / "prebuilt";
    assert(fs::create_directory(cache) && fs::create_directory(prebuilt));
    const std::pair<fs::path, IndexSource> candidates[] = {
        {prebuilt / "assets.tdx", IndexSource::Prebuilt}, {cache / "assets.bku", IndexSource::Backup},
        {cache / "assets.tdx", IndexSource::Temporary}, {root / "assets.tdx", IndexSource::Primary}
    };
    auto truncated = image.substr(0, image.size() - 1);
    const auto size = static_cast<unsigned>(truncated.size());
    std::memcpy(truncated.data() + 8, &size, 4); // Valid physical length, incomplete final KUID.
    auto incompatible = image;
    AssetIndex live;
    auto fallback = IndexSource::None;
    for (const auto& [path, source] : candidates) {
        auto save = [&](const std::string& bytes) {
            std::ofstream out(path, std::ios::binary);
            assert(out.write(bytes.data(), bytes.size()));
        };
        assert(CanReplaceIndex(path));
        save(truncated);
        assert(CanReplaceIndex(path) && LoadIndex(root, prebuilt, live) == fallback);
        for (unsigned version : {19u, 37u, UINT_MAX}) {
            std::memcpy(incompatible.data() + 4, &version, 4);
            save(incompatible);
            assert(CanReplaceIndex(path) && LoadIndex(root, prebuilt, live) == fallback);
        }
        live.tables.state = 123;
        auto blocked = [&] {
            assert(!CanReplaceIndex(path) && !ReadIndex(path, live));
            assert(LoadIndex(root, prebuilt, live) == IndexSource::Unavailable && live.tables.state == 123);
        };
        const unsigned newer = 51;
        std::memcpy(incompatible.data() + 4, &newer, 4);
        save(incompatible);
        blocked();
        save(image);
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        assert(file != INVALID_HANDLE_VALUE);
        blocked();
        assert(CloseHandle(file));
        assert(CanReplaceIndex(path) && LoadIndex(root, prebuilt, live) == source && live.tables.state == 27);
        fallback = source;
    }
}

void GateHandoff(const fs::path& path, IndexSnapshot& snapshot, AssetIndex& index, std::recursive_mutex& mutex)
{
    // The editor owns the gate before capture starts but still needs the index.
    std::promise<void> gated, capturing;
    auto ready = gated.get_future(), started = capturing.get_future();
    auto editor = std::async(std::launch::async, [&] {
        std::lock_guard gate(snapshot.EditGate());
        gated.set_value();
        started.wait();
        std::lock_guard lock(mutex);
        index.records.front().word10 = index.records.back().word10 = index.tables.state = 150;
        index.mappings.emplace(KUID{42, 17, 0}, c);
        snapshot.Invalidate(0);
        snapshot.Invalidate(index.records.size() - 1);
    });
    ready.wait();
    auto writer = std::async(std::launch::async, [&] {
        capturing.set_value();
        return snapshot.Capture(index, mutex);
    });
    assert(editor.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    editor.get();
    AssetIndex read;
    assert(writer.get() && snapshot.Write(path) && ReadIndex(path, read));
    assert(read.records.front().word10 == 150 && read.records.back().word10 == 150);
    assert(read.tables.state == 150 && read.mappings == index.mappings);
}

void Check(const fs::path& root)
{
    auto index = Fixture();
    const auto path = root / "new.tdx";
    assert(WriteIndex(path, index));
    AssetIndex read;
    assert(ReadIndex(path, read));
    Compare(index, read);
    assert(read.displayOrder.size() == 2 && read.displayOrder.front()->id == b);
    const auto size = unsigned(fs::file_size(path));
    std::string data;
    data.reserve(size);
    for (unsigned budget : {0u, 15u, 501u, size - 1, size, size + 3, size + 4}) {
        data.clear();
        Limited sink(data, budget);
        assert(WriteIndex(sink, index) == (budget == size + 4));
        if (budget >= size) assert(data.size() == size);
    }
    std::string file(size, '\0');
    assert(std::ifstream(path, std::ios::binary).read(file.data(), size) && file == data);
    Selection(root, file);
    Limited occupied(data, size + 4);
    assert(!WriteIndex(occupied, index) && data == file);
    data.clear();
    Limited rewrite(data, size + 4);
    assert(WriteIndex(rewrite, read) && data == file);
    // Seed zero. Check the physical count independently of the two searchable members.
    for (unsigned i = 16; i < size; ++i) data[i] = char(std::rotl(uint8_t(data[i] ^ i), int(i)));
    const auto end = data.rfind("eNIA");
    assert(end != data.npos && end >= 44);
    unsigned slots;
    std::memcpy(&slots, data.data() + end - 44, 4);
    assert(slots == 5);
    for (unsigned blocked : {8u, size}) {
        data.clear();
        Limited sink(data, size + 4, blocked);
        assert(!WriteIndex(sink, index)); // A silent seek failure before or after size backfill.
        assert((data == file) == (blocked == size));
    }
    // A same-size edit and a variable-length edit in separate batches must
    // survive invalidation, without changing an already captured generation.
    IndexSnapshot snapshot;
    std::recursive_mutex mutex;
    const auto frozen = root / "frozen.tdx";
    assert(snapshot.Capture(index, mutex));
    const auto oldRating = index.records[0].rating;
    index.records[0].rating = oldRating == 4 ? 2 : 4;
    snapshot.Invalidate(0);
    assert(snapshot.Write(frozen) && ReadIndex(frozen, read));
    assert(read.records[0].rating == oldRating);
    assert(snapshot.Capture(index, mutex) && snapshot.Write(root / "rating.tdx"));
    assert(ReadIndex(root / "rating.tdx", read) && read.records[0].rating == index.records[0].rating);
    index.records[0].rating = oldRating;
    auto wide = Fixture();
    wide.records.resize(600);
    for (unsigned i = 2; i < 600; ++i) wide.records[i].id = {12345, int(i), 0};
    assert(snapshot.Capture(wide, mutex));
    wide.records[257].text50 = "new variable-length name";
    wide.records[599].rating = 3;
    snapshot.Invalidate(257);
    snapshot.Invalidate(599);
    assert(snapshot.Capture(wide, mutex) && snapshot.Write(root / "wide.tdx"));
    assert(ReadIndex(root / "wide.tdx", read) && read.records.size() == 600);
    assert(read.records[257].text50 == wide.records[257].text50 && read.records[599].rating == 3);
    wide.records.erase(wide.records.begin());
    assert(snapshot.Capture(wide, mutex) && snapshot.Write(root / "short.tdx"));
    assert(ReadIndex(root / "short.tdx", read) && read.records.size() == 599 && read.records[598].rating == 3);
    wide.records[0].text50.assign(65535, 'x');
    snapshot.Invalidate(0);
    assert(!snapshot.Capture(wide, mutex));
    assert(!snapshot.Write(root / "partial.tdx") && !fs::exists(root / "partial.tdx"));
    wide.records[0].text50 = "repaired";
    assert(snapshot.Capture(wide, mutex) && snapshot.Write(root / "retry.tdx"));
    assert(ReadIndex(root / "retry.tdx", read) && read.records[0].text50 == "repaired");
    // Keep invalidating the first block while capture runs. The writer must
    // eventually settle the image, with both ends from the same generation.
    wide.records.back().word10 = wide.records.front().word10;
    snapshot.Invalidate();
    auto capturing = std::async(std::launch::async, [&] { return snapshot.Capture(wide, mutex); });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (capturing.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        assert(std::chrono::steady_clock::now() < deadline);
        std::lock_guard lock(mutex);
        if (std::unique_lock gate(snapshot.EditGate(), std::try_to_lock); gate) {
            wide.records.back().word10 = ++wide.records.front().word10;
            snapshot.Invalidate();
        }
    }
    assert(capturing.get() && snapshot.Write(root / "continuous.tdx"));
    assert(ReadIndex(root / "continuous.tdx", read) && read.records.front().word10 == read.records.back().word10);
    GateHandoff(root / "handoff.tdx", snapshot, wide, mutex);
    index.tables.sections["z"] += Tag("extra", 1, std::string("\x2a\0\0\0", 4));
    index.tables.sections["new"] = Tag("nest", 0, Tag("opaque", 89, "body"));
    assert(!WriteIndex(path, index) && ReadIndex(path, read) && !read.settings.contains({"z", "extra"}));
    assert(!WriteIndex(root / "missing" / "new.tdx", index));
    index.records[0].text5c = "C:/Data//./SUB\\../Local/";
    index.records[0].text60 = "AbC/Def/";
    index.records[0].text68 = "//../EdIt/";
    const auto edited = root / "edited.tdx";
    assert(WriteIndex(edited, index) && ReadIndex(edited, read));
    assert(read.records[0].text5c == "c:\\data\\local" && read.records[0].text60 == "abc\\def");
    assert(read.records[0].text68 == "\\..\\edit");
    assert(read.tables.sections == index.tables.sections && read.settings.at({"z", "extra"}) == "42");
    assert(read.tables.settingsRoot.data.find(Tag("z", 0, Tag("unknown", 99, std::string("x\0y", 3)))) != std::string::npos);
    index.tables.sections.erase("z");
    assert(WriteIndex(root / "removed.tdx", index) && ReadIndex(root / "removed.tdx", read));
    assert(!read.tables.sections.contains("z") && read.tables.sections.contains("a"));
    const auto bad = root / "failed.tdx";
    auto reject = [&](auto damage) {
        auto input = Fixture();
        damage(input);
        assert(!WriteIndex(bad, input) && !fs::exists(bad));
        snapshot.Invalidate();
        assert(!snapshot.Capture(input, mutex) && !snapshot.Write(bad) && !fs::exists(bad));
    };
    reject([](auto& i) { i.records.clear(); });
    reject([](auto& i) { i.records[0].text74 += 'x'; });
    reject([](auto& i) { i.records[0].text50[1] = 0; });
    reject([](auto& i) { i.records[0].text60.assign(259, 'x'); });
    reject([](auto& i) { i.records[0].text60.assign(260, 'x'); });
    reject([](auto& i) { i.records[0].linked.author = 0x1000000; });
    reject([](auto& i) { i.tables.messages[0].id.revision = 128; });
    reject([](auto& i) { i.mappings[a] = invalid; });
    reject([](auto& i) { i.mappings[c] = a; });
    reject([](auto& i) { i.tables.marker = 0x100000000LL; });
    reject([](auto& i) { i.tables.archives[0].emptySlots[1] = 0; });
    reject([](auto& i) { i.tables.sections[std::string(255, 'x')] = ""; });
    reject([](auto& i) { i.tables.sections["z"].pop_back(); });
    reject([](auto& i) { i.tables.globalData.data.pop_back(); });
    // Unlike 46FFBA / 46F674, retain the stored time and download format on a metadata-only update.
    auto repaired = Fixture();
    snapshot.Invalidate();
    for (unsigned version : {1u, 3u}) {
        repaired.tables.downloadVersion = version;
        repaired.tables.downloadTime = UINT64_MAX;
        const auto output = root / ("metadata" + std::to_string(version) + ".tdx");
        assert(snapshot.Capture(repaired, mutex) && !snapshot.Write(path) && snapshot.Write(output));
        assert(ReadIndex(output, read));
        Compare(repaired, read);
    }
}
} // namespace

int main(int argc, char** argv)
{
    assert(argc == 1 || argc == 3);
    const auto serial = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = fs::temp_directory_path() / ("diff_writer_" + std::to_string(serial));
    assert(fs::create_directory(root));
    Check(root);
    fs::remove_all(root);
    if (argc == 3) {
        AssetIndex input, output;
        if (std::string_view(argv[1]) == "--write") input = Fixture();
        else assert(ReadIndex(argv[1], input));
        assert(WriteIndex(argv[2], input));
        assert(ReadIndex(argv[2], output));
        Compare(input, output);
    }
}
