#undef NDEBUG
#include "../AssetIndex.h"
#include "../IndexReader.h"
#include "../IndexWriter.h"
#include "Stream.h"

#include <bit>
#include <cassert>
#include <chrono>
#include <cstring>
#include <fstream>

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
    t.authors = {{"author", 123, 0}, {"", 42, 17}};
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
class Limited final : public TBuffer {
public:
    Limited(Jet::DynamicBuffer& data, unsigned limit) : TBuffer(data), bytes(data), remaining(limit) {}
private:
    Jet::DynamicBuffer& bytes;
    unsigned remaining;
    unsigned WriteRaw(const void* src, unsigned count) override
    {
        if (count > remaining) count = remaining;
        remaining -= count;
        return count ? bytes.Write(src, count, 1) : 0;
    }
};

void Check(const fs::path& root)
{
    auto index = Fixture();
    const auto path = root / "new.tdx";
    assert(WriteIndex(path, index));
    AssetIndex read;
    assert(ReadIndex(path, read));
    Compare(index, read);
    const auto size = unsigned(fs::file_size(path));
    for (unsigned budget : {0u, 15u, 501u, size - 1, size, size + 3, size + 4}) {
        Jet::DynamicBuffer data;
        Limited sink(data, budget);
        assert(WriteIndex(sink, index) == (budget == size + 4));
        if (budget >= size) assert(data.size == size);
    }
    index.tables.sections["z"] += Tag("extra", 1, std::string("\x2a\0\0\0", 4));
    index.tables.sections["new"] = Tag("nest", 0, Tag("opaque", 89, "body"));
    assert(!WriteIndex(path, index) && ReadIndex(path, read) && !read.settings.contains({"z", "extra"}));
    assert(!WriteIndex(root / "missing" / "new.tdx", index));
    const auto edited = root / "edited.tdx";
    assert(WriteIndex(edited, index) && ReadIndex(edited, read));
    assert(read.tables.sections == index.tables.sections && read.settings.at({"z", "extra"}) == "42");
    assert(read.tables.settingsRoot.data.find(Tag("z", 0, Tag("unknown", 99, std::string("x\0y", 3)))) != std::string::npos);
    const auto bad = root / "failed.tdx";
    auto reject = [&](auto damage) {
        auto input = Fixture();
        damage(input);
        assert(!WriteIndex(bad, input) && !fs::exists(bad));
    };
    reject([](auto& i) { i.records.clear(); });
    reject([](auto& i) { i.records[0].text74 += 'x'; });
    reject([](auto& i) { i.records[0].text50[1] = 0; });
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
        assert(ReadIndex(argv[1], input));
        assert(WriteIndex(argv[2], input));
        assert(ReadIndex(argv[2], output));
        Compare(input, output);
    }
}
