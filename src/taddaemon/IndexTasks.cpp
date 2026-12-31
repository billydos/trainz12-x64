#include "IndexTasks.h"
#include "Acs.h"
#include "AssetState.h"
#include "AssetStore.h"
#include "Stream.h"

#include <windows.h>
#include <algorithm>
#include <charconv>
#include <climits>
#include <cstdio>
#include <random>
#include <stdexcept>

namespace Trainz {
namespace {
using View = std::string_view;
using Path = std::filesystem::path;
constexpr KUID invalid{-1, -1, 127};
constexpr View generator = "kuid-generator", base = "base-kuid";

bool Done(TStream& s) { return !s.Failed() && s.AtEnd(); }

bool Flag(TStream& s, bool value)
{
    const uint8_t byte = value;
    return s.Write(&byte, 1) == 1 && !s.Failed();
}

// A keyword file can contain every record in a full profile. Stream the rows rather than
// requiring a second contiguous copy of the file in the Win32 address space.
class KeywordFile final : public TStream {
public:
    KeywordFile(const Path& path, bool write)
    {
        if (_wfopen_s(&file, path.c_str(), write ? L"wbx" : L"rb") || write) return;
        if (std::fseek(file, 0, SEEK_END) || (length = std::ftell(file)) < 0 || std::fseek(file, 0, SEEK_SET)) Fail(2);
    }
    ~KeywordFile() override { if (file) std::fclose(file); }
    bool IsOpen() const override { return file != nullptr; }
    bool Close() { return std::fclose(std::exchange(file, nullptr)) == 0 && !Failed(); }
    unsigned Position() const override { return offset - unread; }
    unsigned Size() override { return static_cast<unsigned>(length); }
    bool AtEnd() const override { return Position() == static_cast<unsigned>(length); }

private:
    FILE* file = nullptr;
    unsigned offset = 0;
    long length = 0;
    unsigned ReadRaw(void* data, unsigned n) override
    {
        const auto count = static_cast<unsigned>(std::fread(data, 1, n, file));
        if (std::ferror(file)) Fail(2);
        offset += count;
        return count;
    }
    unsigned WriteRaw(const void* data, unsigned n) override
    {
        if (n > LONG_MAX - offset || std::fwrite(data, 1, n, file) != n) { Fail(2); return 0; }
        offset += n;
        length = static_cast<long>(offset);
        return n;
    }
    void SeekRaw(int delta, Origin origin) override
    {
        const int64_t start = origin == Origin::Start ? 0 : origin == Origin::Current ? Position() : Size();
        const auto target = start + delta;
        if (target < 0 || target > length || std::fseek(file, static_cast<long>(target), SEEK_SET)) Fail(2);
        else offset = static_cast<unsigned>(target);
    }
};

// 4B7680 / 459030: read the complete file before assigning any explicit keywords.
bool Restore(const Path& path, AssetStore* store)
{
    KeywordFile file(path, false);
    if (!file.IsOpen() || file.Failed()) return false;
    const unsigned count = file.Read32();
    if (file.Failed() || count > (file.Size() - 4) / 12) return false;
    std::vector<std::pair<AssetRecord*, std::string>> changes;
    for (unsigned i = 0; i < count; ++i) {
        const auto id = file.ReadKUID();
        std::string text;
        if (file.Failed() || !Acs::ReadText(file, text)) return false;
        if (store) {
            auto* record = const_cast<AssetRecord*>(store->Index().Find(id));
            if (record) changes.emplace_back(record, std::move(text));
        }
    }
    if (!Done(file) || !file.Close()) return false;
    if (changes.empty()) return true;
    if (!store->MarkDirty(2)) return false;
    for (auto& [record, text] : changes) {
        record->text4c = std::move(text);
        record->BuildSearchText();
    }
    return true;
}

// 4BB9C0 writes the expanded +58 search text, not the +4C field that restore assigns.
bool Backup(const Path& path, const AssetIndex& index)
{
    const bool exists = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (exists && !Restore(path, nullptr)) return false; // Never replace an unrelated profile file.
    Path temp = path;
    temp += L".temp";
    KeywordFile file(temp, true);
    if (!file.IsOpen()) return false;
    bool ok = file.Write32(static_cast<unsigned>(index.displayOrder.size())) == 4;
    for (const auto* record : index.displayOrder) {
        if (!ok) break;
        ok = record->text58.size() <= 0xfffe && file.WriteKUID(record->id) == 4 && file.WriteString(record->text58);
    }
    if (file.Close() && ok && MoveFileExW(temp.c_str(), path.c_str(), exists ? MOVEFILE_REPLACE_EXISTING : 0))
        return true;
    DeleteFileW(temp.c_str());
    return false;
}

Acs::Tag Field(View bytes, View key)
{
    Acs::Tag field;
    while (Acs::TakeTag(bytes, field)) if (field.name == key) return field;
    return {};
}

View Child(View bytes, View key)
{
    const auto tag = Field(bytes, key);
    return tag.type ? View{} : tag.data;
}

bool ReadBody(TStream& input, IndexTree& tree)
{
    return Acs::ReadTree(input, tree) && Done(input) && Acs::Normalize(tree);
}

bool WriteBody(TStream& output, View data)
{
    return Acs::WriteTree(output, {1, 0, std::string(data)});
}

// 449AE0: independent trees by author, full KUID text, then name and signed slot.
bool NamedData(AssetStore& store, bool write, TStream& input, TStream& output)
{
    const auto id = input.ReadKUID();
    std::string key;
    if (!Acs::ReadText(input, key)) return false;
    const auto slot = static_cast<int>(input.Read32());
    IndexTree tree;
    if (write ? !ReadBody(input, tree) : !Done(input)) return false;
    key += '#' + std::to_string(slot);
    if (key.size() > 254) return false;
    const auto author = std::to_string(id.author);
    const unsigned packed[]{(unsigned(id.author) & 0x1ffffff) | (unsigned(id.revision) << 25), unsigned(id.asset)};
    const auto name = Acs::TagText({{}, {reinterpret_cast<const char*>(packed), sizeof(packed)}, 13});
    auto& root = store.MutableIndex().tables.globalData;
    if (!root.version && !Acs::Normalize(root)) return false;
    const auto group = Child(root.data, author);
    const auto body = Child(group, name);
    if (!write) return WriteBody(output, Child(body, key));
    std::string fields(body), assets(group);
    return Acs::SetTag(fields, {key, tree.data}) && Acs::SetTag(assets, {name, fields}) &&
           Acs::SetTag(root.data, {author, assets}) && store.MarkDirty(0x20);
}

// 48D7C0 / 48D990: unlike the global tree, these names are case-insensitive. Even
// reading a missing nonempty key creates a row visible to Contains in this session.
bool KuidData(AssetStore& store, unsigned cmd, TStream& input, TStream& output)
{
    const auto id = input.ReadKUID();
    std::string key;
    if ((cmd == 121 || cmd == 122) && (!Acs::ReadText(input, key) || key.size() > 254)) return false;
    IndexTree value;
    if (cmd == 122 ? !ReadBody(input, value) : !Done(input)) return false;
    auto& index = store.MutableIndex();
    auto& rows = index.tables.kuidData;
    auto it = std::find_if(rows.begin(), rows.end(), [&](const auto& entry) { return entry.first == id; });
    if (cmd == 120) return Flag(output, it != rows.end());
    if (cmd == 123) {
        if (!store.MarkTablesDirty(1)) return false;
        if (it != rows.end()) rows.erase(it);
        return true;
    }
    if (key.empty()) return cmd == 122 || WriteBody(output, {});
    key = LocalAsset::Lower(key);
    const auto* record = index.Find(id);
    const unsigned modified = record && IsModified(*record);
    constexpr View flag = "locally-modified", data = "asset-data";
    IndexTree created;
    auto& tree = it == rows.end() ? created : it->second;
    if (!tree.version && !Acs::Normalize(tree)) return false;
    const bool marked = Acs::TagWord(Field(tree.data, flag), 0) != 0;
    // The read and write paths have opposite tests at 48D8CD and 48DB98.
    const bool clear = marked && (cmd == 121 ? modified : !modified);
    if (cmd == 122 && !store.MarkTablesDirty(1)) return false;
    if (clear) tree.data.clear();
    if (cmd == 122) {
        std::string fields(Child(tree.data, data));
        if (!Acs::SetTag(fields, {key, value.data}) || !Acs::SetTag(tree.data, {data, fields})) return false;
    }
    if (!Acs::SetTag(tree.data, {flag, {reinterpret_cast<const char*>(&modified), 4}, 1})) return false;
    if (it == rows.end()) it = rows.emplace(rows.end(), id, std::move(created));
    return cmd == 122 || WriteBody(output, Child(Child(it->second.data, data), key));
}

// 4B3310 deletes empty sections; rebuild the same first-value view as ReadIndexTables.
bool Section(AssetStore& store, TStream& input)
{
    std::string name;
    IndexTree tree;
    if (!Acs::ReadText(input, name) || name.size() > 254 || !ReadBody(input, tree)) return false;
    auto& index = store.MutableIndex();
    auto& sections = index.tables.sections;
    if (tree.data.empty()) {
        if (!sections.erase(name)) return true;
    } else sections[name] = std::move(tree.data);
    std::lock_guard lock(store.SettingsMutex());
    auto it = index.settings.lower_bound({name, {}});
    while (it != index.settings.end() && it->first.first == name) it = index.settings.erase(it);
    if (const auto section = sections.find(name); section != sections.end()) {
        View body = section->second;
        Acs::Tag tag;
        while (Acs::TakeTag(body, tag))
            if (tag.type) index.settings.try_emplace(std::pair{name, std::string(tag.name)}, Acs::TagText(tag));
    }
    if (name == generator) index.RefreshGenerator();
    return store.MarkDirty(0x40);
}

// 443F50: redirect aliases of the old target, retaining the original direct edge
// for serialization. A later replacement of an existing alias does not retarget peers.
void Redirect(auto& map, auto& direct, auto& reverse, KUID from, KUID to, KUID resolved)
{
    if (from == resolved) return;
    auto assign = [&](KUID key, KUID edge) {
        if (edge == resolved) direct.erase(key);
        else direct[key] = edge;
        map[key] = resolved;
    };
    if (auto old = map.find(from); old != map.end()) {
        const auto [first, end] = reverse.equal_range(old->second);
        auto it = std::find_if(first, end, [&](const auto& row) { return row.second == from; });
        if (it != end) reverse.erase(it);
    }
    for (;;) {
        const auto it = reverse.find(from);
        if (it == reverse.end()) break;
        auto entry = reverse.extract(it);
        const auto edge = direct.find(entry.mapped());
        assign(entry.mapped(), edge == direct.end() ? from : edge->second);
        entry.key() = resolved;
        reverse.insert(std::move(entry));
    }
    assign(from, to);
    reverse.emplace(resolved, from);
}

bool Mappings(AssetStore& store, bool batch, TStream& input, TStream& output)
{
    const unsigned count = batch ? input.Read32() : 1;
    const unsigned stride = batch ? 20 : 16;
    const unsigned bytes = input.Size() - input.Position();
    if (input.Failed() || bytes % stride || bytes / stride != count) return false;
    auto& index = store.MutableIndex();
    auto& tables = index.tables;
    decltype(index.aliases) secondary;
    const auto start = output.Position();
    unsigned requested = 0;
    if (batch && output.Write32(0) != 4) return false;
    bool changed = false, invalidated = false;
    for (unsigned i = 0; i < count; ++i) {
        const auto from = input.ReadKUID(), to = input.ReadKUID();
        const auto size = batch ? input.Read32() : 0;
        if (input.Failed()) return false;
        auto* record = const_cast<AssetRecord*>(index.Find(to));
        if (from != invalid && to != invalid && from != to) {
            if (!changed && !store.MarkTablesDirty(2)) return false;
            changed = true;
            // 44F5A0: +4C is the second map on disk. +68 requires a usable local target.
            Redirect(index.secondaryMappings, tables.directSecondaryMappings, index.aliases,
                     from, to, ResolvePrimary(index, to));
            if (record && (record->flags[4] & 1) && (record->flags[5] & 1) && IsLocal(index, *record)) {
                if (secondary.empty()) {
                    if (count > 1) secondary.reserve(index.mappings.size());
                    for (const auto& [key, target] : index.mappings)
                        if (count > 1 || target == from) secondary.emplace(target, key);
                }
                const auto resolved = ResolveSecondary(index, to);
                // Later entries in this batch already query the updated graph.
                if (!invalidated && from != resolved && ResolveSecondary(index, from) != resolved) {
                    if (!store.MarkDirty(2)) return false;
                    InvalidateDependencies(index);
                    invalidated = true;
                }
                Redirect(index.mappings, tables.directMappings, secondary, from, to, resolved);
                if (auto* alias = const_cast<AssetRecord*>(index.Find(from)); alias && alias->flags[8]) {
                    alias->flags[8] = 0;
                    if (!store.MarkRowDirty(*alias, 2)) return false;
                }
            }
        }
        if (!batch) continue;
        // 45F8C6 / 4BD810: inspect the resolved target, set the original target's size.
        const auto* target = index.Find(ResolvePrimary(index, to));
        if (target && IsInstalled(*target)) {
            const auto missing = HasMissingDependencies(index, *target);
            if (!missing) return false;
            if (!*missing) continue;
        }
        if (output.Write32(i) != 4) return false;
        ++requested;
        if (record && record->word0c == UINT32_MAX) {
            record->word0c = size;
            if (!store.MarkRowDirty(*record, 2)) return false;
        }
    }
    if (batch) {
        const auto end = output.Position();
        output.Seek(static_cast<int>(start));
        if (output.Write32(requested) != 4) return false;
        output.Seek(static_cast<int>(end));
    }
    return Done(input) && !output.Failed();
}

// 44F470 / 4B5740: prefer localized username, then the ordinary and legacy names.
bool RefreshLanguage(AssetStore& store, InfoQueries& configs)
{
    auto& index = store.MutableIndex();
    const auto language = index.settings.find({"internet", "language"});
    const auto suffix = language == index.settings.end() || language->second.empty() ? "us" : LocalAsset::Lower(language->second);
    const std::string username = "username-" + suffix, name = "name-" + suffix;
    for (auto& record : index.records) {
        if (!IsInstalled(record)) continue;
        auto tree = configs.ReadConfig(store, record);
        if (tree.data.empty() || (!tree.version && !Acs::Normalize(tree))) continue;
        std::string value;
        for (View field : {View(username), View("username"), View(name), View("name"), View("asset-filename")}) {
            value = Acs::TagText(Field(tree.data, field));
            if (!value.empty()) break;
        }
        if (record.build < 2.9f) std::replace(value.begin(), value.end(), '_', ' ');
        const auto first = value.find_first_not_of(" \t\r\n");
        if (first == value.npos || value.size() > 0xfffe) continue;
        value.resize(value.find_last_not_of(" \t\r\n") + 1);
        value.erase(0, first);
        if (value.starts_with('\'') || value.starts_with('"')) value.erase(0, 1);
        else if (value.starts_with("\xe2\x80\x98") || value.starts_with("\xe2\x80\x9c")) value.erase(0, 3);
        if (value.ends_with('\'') || value.ends_with('"')) value.pop_back();
        else if (value.ends_with("\xe2\x80\x99") || value.ends_with("\xe2\x80\x9d")) value.resize(value.size() - 3);
        if (!value.empty()) record.text50 = std::move(value);
    }
    index.Rebuild();
    return store.MarkDirty(1);
}

int AuthorId(const IndexTables& tables, View name)
{
    if (name.empty()) return 0;
    if (name.starts_with('#')) {
        View digits = name.substr(1);
        while (!digits.empty() && View(" \t\r\n\v\f").find(digits.front()) != View::npos) digits.remove_prefix(1);
        if (digits.starts_with('+')) digits.remove_prefix(1);
        int id = 0;
        if (!digits.empty() && std::from_chars(digits.data(), digits.data() + digits.size(), id).ec == std::errc{} && id)
            return id;
    }
    const auto lower = LocalAsset::Lower(name);
    const auto same = [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a + 'a' - 'A' : a) == b; };
    for (auto it = tables.authors.rbegin(); it != tables.authors.rend(); ++it)
        if (std::equal(it->name.begin(), it->name.end(), lower.begin(), lower.end(), same))
            return static_cast<int>(it->secondaryId);
    return 0;
}
} // namespace

// 49D2F0 / 49DC30: the author key is the second stored ID, not the profile ID.
std::string IndexTasks::AuthorName(const AssetIndex& index, int author, unsigned* profile)
{
    if (profile) *profile = UINT32_MAX;
    if (!author) return "-";
    if (author == -2) return "unknown";
    constexpr int builtin[]{30501, 401543, 44179, 311512, 407571, 523, 414773, 447264, 467400, 565830};
    if (author < 0 || std::find(std::begin(builtin), std::end(builtin), author) != std::end(builtin)) return "Auran";
    const auto it = index.byAuthor.find(static_cast<unsigned>(author));
    if (it == index.byAuthor.end()) return "#" + std::to_string(author);
    const auto& row = index.tables.authors[it->second];
    if (profile) *profile = row.id;
    return LocalAsset::Lower(row.name);
}

// 482EB0: seed an anonymous generator only once, then skip both aliases and exact records.
bool IndexTasks::Generate(AssetStore& store, KUID& id)
{
    const auto& index = store.Index();
    auto next = index.tables.ReadKUID(generator, base);
    if (next == invalid) {
        try {
            std::random_device random;
            next = {-2, std::uniform_int_distribution<int>(1, 0x3fffffff)(random), 127};
        } catch (const std::runtime_error&) { return false; }
    }
    next.revision = next.author < 0 ? 127 : 0;
    do {
        next.asset = static_cast<int>(static_cast<unsigned>(next.asset) + 1);
    } while (next == invalid || ResolvePrimary(index, next) != next || index.Find(next));
    if (!store.SetKUID(generator, base, next)) return false;
    id = next;
    return true;
}

bool IndexTasks::Dispatch(unsigned cmd, unsigned, AssetStore& store, TStream& input, TStream& output)
{
    if (input.Failed() || output.Failed()) return false;
    auto& index = store.MutableIndex();
    auto& tables = index.tables;
    switch (cmd) {
    case 6: case 7: {
        std::string filename;
        if (!Acs::ReadText(input, filename) || !Done(input)) return false;
        Path path;
        return Flag(output, store.PrivatePath(filename, path) && (cmd == 6 ? Backup(path, index) : Restore(path, &store)));
    }
    case 24: case 25: return NamedData(store, cmd == 25, input, output);
    case 47: case 74: return Mappings(store, cmd == 74, input, output);
    case 58: {
        KUID id;
        return Done(input) && Generate(store, id) && output.WriteKUID(id) == 4 && !output.Failed();
    }
    case 59: case 243: return Done(input) && output.Write32(static_cast<unsigned>(index.generatorAuthor)) == 4;
    case 73: return Done(input) && RefreshLanguage(store, info);
    case 90: case 91: {
        std::string query;
        if (cmd == 91 && !Acs::ReadText(input, query)) return false;
        const int author = cmd == 90 ? static_cast<int>(input.Read32()) : AuthorId(tables, query);
        if (!Done(input)) return false;
        unsigned profile = UINT32_MAX;
        std::string name;
        if (cmd == 90 || author) name = AuthorName(index, author, &profile);
        return output.Write32(profile) == 4 && (cmd == 90 || output.Write32(static_cast<unsigned>(author)) == 4) &&
               output.WriteString(name.empty() ? View{} : View(name)) && !output.Failed();
    }
    case 94: {
        input.Read32();
        uint8_t fallback;
        // 49E5E0: if no external request is launched, return the caller's default.
        return input.Read(&fallback, 1) == 1 && Done(input) && Flag(output, fallback != 0);
    }
    case 95: case 244: {
        const auto word = static_cast<int>(input.Read32());
        if (!Done(input)) return false;
        if (word <= 0) return true;
        // 482E10 changes the counter of an existing positive author; 45E2CE resets it.
        if (cmd == 95 && index.generatorAuthor <= 0) return true;
        const KUID next = cmd == 95 ? KUID{index.generatorAuthor, word, 0} : KUID{word, 100000, 0};
        return next.author < 0x1000000 && store.SetKUID(generator, base, next);
    }
    case 101: return Section(store, input);
    case 120: case 121: case 122: case 123: return KuidData(store, cmd, input, output);
    case 130:
        if (!Done(input)) return false;
        if (tables.marker == -1) return true;
        // 448190 takes the signed maximum even when the argument is -1.
        if (!store.MarkTablesDirty(9)) return false;
        if (tables.marker < -1) tables.marker = -1;
        return true;
    case 131: case 132: case 133:
        // These slots access product keys, not ordinary string metadata.
        return false;
    case 134: {
        if (!Done(input)) return false;
        View data = tables.tree84.data;
        Acs::Tag tag;
        unsigned count = 0;
        while (Acs::TakeTag(data, tag)) ++count;
        return data.empty() && output.Write32(count) == 4;
    }
    case 182: {
        if (!Done(input)) return false;
        constexpr char hex[] = "0123456789abcdef";
        char text[16];
        for (unsigned i = 0; i < 8; ++i) {
            text[2 * i] = hex[tables.identifier[i] >> 4];
            text[2 * i + 1] = hex[tables.identifier[i] & 15];
        }
        return output.WriteString({text, sizeof(text)});
    }
    case 183: return Done(input) && Flag(output, store.Source() != IndexSource::None);
    default: return false;
    }
}

} // namespace Trainz
