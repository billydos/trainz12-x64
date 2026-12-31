#include "IndexTables.h"
#include "Acs.h"
#include "AssetIndex.h"
#include "Stream.h"

#include <windows.h>
#include <algorithm>
#include <charconv>
#include <climits>
#include <cstring>

namespace Trainz {
namespace {

constexpr KUID invalid{-1, -1, 127};
constexpr unsigned acs = 0x24534341;
using View = std::string_view;
using Map = std::unordered_map<KUID, KUID, KUIDHash>;

// 443DA0 / 4442C0: the wire order is resolved replacement, old ID, direct replacement.
// 443F50 flattens earlier aliases before replacing an existing entry for the same old ID.
bool ReadMap(TStream& in, Map& map, Map& direct, std::vector<KUID>& order)
{
    const unsigned version = in.Read32();
    // Keep the first edge for aliases already pointing through it. Later substitutions
    // affect new lookups only, not the previously resolved chains (443980 / 443AB0).
    std::unordered_map<KUID, std::pair<KUID, KUID>, KUIDHash> replacements;
    auto resolve = [&](Map::iterator first) {
        KUID target = first->second;
        for (auto i = map.find(target); i != map.end(); i = map.find(target)) target = i->second;
        while (first->second != target) {
            direct.try_emplace(first->first, first->second);
            first = map.find(std::exchange(first->second, target));
        }
        return target;
    };
    for (;;) {
        KUID target = in.ReadKUID();
        if (in.Failed()) return false;
        if (target == invalid) break;
        const KUID old = in.ReadKUID();
        const KUID next = version ? in.ReadKUID() : target;
        if (in.Failed() || old == invalid) return false;
        if (!replacements.empty()) {
            const auto i = replacements.find(target);
            if (i != replacements.end()) target = i->second.first;
        }
        if (auto i = map.find(target); i != map.end()) target = resolve(i);
        if (target == old) return false;
        if (!map.try_emplace(old, target).second) replacements[old] = {target, next};
        else {
            order.push_back(old);
            if (target != next) direct.emplace(old, next);
        }
    }
    for (auto i = map.begin(); i != map.end(); ++i) resolve(i);
    for (auto& entry : replacements) {
        auto& target = entry.second.first;
        if (auto i = map.find(target); i != map.end()) target = i->second;
    }
    for (const auto& [old, pair] : replacements) {
        map.at(old) = pair.first;
        if (pair.first == pair.second) direct.erase(old);
        else direct[old] = pair.second;
    }
    return true;
}

template<class T>
T Load(View bytes)
{
    T value;
    std::memcpy(&value, bytes.data(), sizeof(value));
    return value;
}

} // namespace

namespace Acs {
// 5744C0: size excludes its own word; name length includes the terminating NUL.
bool TakeTag(View& body, Tag& tag)
{
    if (body.size() < 7) return false;
    const unsigned size = Load<unsigned>(body);
    const unsigned name = static_cast<uint8_t>(body[4]);
    if (size > body.size() - 4 || !name || size < name + 2 || body[4 + name]) return false;
    tag.name = body.substr(5, name - 1);
    tag.data = body.substr(6 + name, size - name - 2);
    tag.type = static_cast<uint8_t>(body[5 + name]);
    body.remove_prefix(4 + size);
    return true;
}

// 576080 / 569300: version zero stored text in the local ANSI code page.
bool AppendText(std::string& out, View data, unsigned version)
{
    if (!version && std::any_of(data.begin(), data.end(), [](unsigned char ch) { return ch >= 128; })) {
        data = data.substr(0, data.find('\0'));
        if (data.empty()) { out.push_back(0); return true; }
        const int length = static_cast<int>(data.size());
        const int n = MultiByteToWideChar(CP_ACP, 0, data.data(), length, nullptr, 0);
        if (!n) return false;
        std::wstring wide(n, 0);
        if (!MultiByteToWideChar(CP_ACP, 0, data.data(), length, wide.data(), n)) return false;
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide.data(), n, nullptr, 0, nullptr, nullptr);
        if (!bytes) return false;
        const auto start = out.size();
        out.resize(start + bytes + 1);
        return WideCharToMultiByte(CP_UTF8, 0, wide.data(), n, out.data() + start, bytes, nullptr, nullptr) == bytes;
    }
    out.append(data);
    if (!data.empty() && data.back()) out.push_back(0);
    return true;
}

void FinishTag(std::string& out, size_t start)
{
    const auto length = static_cast<unsigned>(out.size() - start - 4);
    std::memcpy(out.data() + start, &length, 4);
}

// Validate without recursing on file-controlled depth. Only settings need the v1
// serialization for command 100 (575F20 / 575000); keep other trees in their original form.
static bool Decode(View data, unsigned version, std::string* out, bool keepUnknown)
{
    std::vector<std::pair<View, size_t>> parents;
    View body = data;
    while (!body.empty() || !parents.empty()) {
        if (body.empty()) {
            if (out) FinishTag(*out, parents.back().second);
            body = parents.back().first;
            parents.pop_back();
            continue;
        }
        Tag tag;
        if (!TakeTag(body, tag)) return false;
        size_t start = 0;
        if (out) {
            start = out->size();
            out->append(4, 0);
            out->push_back(static_cast<char>(tag.name.size() + 1));
            out->append(tag.name);
            out->push_back(0);
            const auto type = tag.type == 12 ? 4 : keepUnknown || tag.type <= 4 || tag.type == 13 ? tag.type : 5;
            out->push_back(static_cast<char>(type));
        }
        if (!tag.type) {
            parents.emplace_back(body, start);
            body = tag.data;
        } else if (out) {
            if (tag.type == 3) {
                if (!AppendText(*out, tag.data, version)) return false;
            } else if (tag.type == 12) {
                const size_t offset = tag.data.data() - data.data();
                const size_t padding = (16 - (offset & 15)) & 15;
                if (padding > tag.data.size()) return false;
                out->append(tag.data.substr(padding));
            } else if (keepUnknown || tag.type <= 4 || tag.type == 13) {
                out->append(tag.data);
            }
            FinishTag(*out, start);
        }
    }
    return true;
}

bool DecodeTags(const IndexTree& tree, std::string* out)
{
    return Decode(tree.data, tree.version, out, false);
}

bool Normalize(IndexTree& tree)
{
    std::string body;
    if (tree.version > 1 || !Decode(tree.data, tree.version, &body, true)) return false;
    tree.data = std::move(body);
    tree.version = 1;
    return true;
}

KUID Unpack(unsigned packed, int asset)
{
    // 579AD0: unlike TStream::ReadKUID, ACS puts the packed author first.
    const int author = static_cast<int>(packed << 7) >> 7;
    return {author, asset, static_cast<int>(packed >> 25)};
}

KUID TagKUID(View bytes)
{
    if (bytes.size() != 8) return invalid;
    return Unpack(Load<unsigned>(bytes), Load<int>(bytes.substr(4)));
}

// 409B40 / 409CB0 / 409F00: numeric arrays become comma-separated text.
std::string TagText(Tag tag)
{
    if (tag.type == 3) return std::string(tag.data.substr(0, tag.data.find('\0')));
    if (tag.type == 13 && tag.data.size() == 8) {
        const KUID id = TagKUID(tag.data);
        if (id == invalid) return "<NULL>";
        const bool plain = id.revision == (id.author < 0 ? 127 : 0);
        std::string text = plain ? "<kuid:" : "<kuid2:";
        text += std::to_string(id.author) + ":" + std::to_string(id.asset);
        if (!plain) text += ":" + std::to_string(id.revision);
        return text + ">";
    }
    std::string text;
    if (tag.type == 1 || tag.type == 2) {
        while (tag.data.size() >= 4) {
            if (!text.empty()) text += ',';
            if (tag.type == 1) text += std::to_string(Load<int>(tag.data));
            else {
                char buffer[64];
                auto end = std::to_chars(buffer, buffer + sizeof(buffer), Load<float>(tag.data),
                                         std::chars_format::fixed, 6).ptr;
                while (end != buffer && end[-1] == '0') --end;
                if (end != buffer && end[-1] == '.') --end;
                text.append(buffer, end);
            }
            tag.data.remove_prefix(4);
        }
    }
    return text;
}

// 577680 validates the whole number, but 4097D0 parses only its signed decimal prefix.
unsigned TextWord(View text, unsigned fallback)
{
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
    const bool negative = text.starts_with('-');
    if (negative) text.remove_prefix(1);
    if (text.empty() || text.front() < '0' || text.front() > '9') return fallback;
    unsigned value = 0;
    bool point = false, exponent = false;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c >= '0' && c <= '9') {
            if (!point) value = value * 10 + (c - '0');
        } else if (c == '.' && !point) point = true;
        else if (c == 'e' && point && !exponent && i + 2 < text.size() &&
                 (text[i + 1] == '-' || text[i + 1] == '+')) {
            exponent = true;
            ++i;
        } else return fallback;
    }
    return negative ? 0u - value : value;
}

// 409A50 calls the non-strict 5854A0 parser then packs the result into an ACS value.
KUID TextKUID(View text)
{
    const bool angle = text.starts_with('<');
    if (angle) text.remove_prefix(1);
    bool extended = false;
    if (text.size() >= 5 && (text[0] | 32) == 'k' && (text[1] | 32) == 'u' &&
        (text[2] | 32) == 'i' && (text[3] | 32) == 'd') {
        extended = text.substr(4).starts_with("2:");
        if (!extended && text[4] != ':') return invalid;
        text.remove_prefix(extended ? 6 : 5);
    } else {
        if (angle) return invalid;
        if (text.find_first_not_of("0123456789-:") != View::npos) return invalid;
        if (text.find(':') == View::npos) {
            int asset;
            if (std::from_chars(text.data(), text.data() + text.size(), asset).ec != std::errc{}) return invalid;
            return {-1, asset, 127};
        }
        if (std::count(text.begin(), text.end(), ':') != 1) return invalid;
    }
    auto number = [&](int& value) {
        const auto n = std::from_chars(text.data(), text.data() + text.size(), value);
        if (n.ec != std::errc{}) return false;
        text.remove_prefix(n.ptr - text.data());
        return true;
    };
    KUID id = invalid;
    if (!number(id.author) || !text.starts_with(':')) return invalid;
    text.remove_prefix(1);
    if (!number(id.asset)) return invalid;
    if (extended) {
        if (static_cast<unsigned>(id.author) > 0x1ffffff) return invalid;
        if (text.starts_with(':')) {
            text.remove_prefix(1);
            if (!number(id.revision) || static_cast<unsigned>(id.revision) > 127) return invalid;
        }
    } else {
        if (id.author < -0x2000000 || id.author > 0x1ffffff) return invalid;
        id.revision = id.author < 0 ? 127 : 0;
    }
    return Unpack((id.author & 0x1ffffffu) | (static_cast<unsigned>(id.revision) << 25), id.asset);
}

} // namespace Acs

using namespace Acs;

namespace {
Tag Setting(const IndexTables& tables, View section, View key)
{
    const auto it = tables.sections.find(section);
    if (it == tables.sections.end()) return {};
    View data = it->second;
    Tag tag;
    while (TakeTag(data, tag)) if (tag.name == key) return tag;
    return {};
}

// 44D7CD: old releases reset this setting through the ordinary string setter.
void ResetLanguage(std::string& section)
{
    View rest = section;
    Tag tag;
    while (!rest.empty()) {
        const auto start = section.size() - rest.size();
        if (!TakeTag(rest, tag)) break;
        if (tag.name == "language") {
            section.erase(start, section.size() - rest.size() - start);
            break;
        }
    }
    const size_t start = section.size();
    section.append(4, 0);
    section.append("\x09language\0\x03US\0", 14);
    FinishTag(section, start);
}

// Variable rows are bounded by the remaining logical stream, never the outer file.
struct Reader {
    TStream& in;
    unsigned end;

    bool Fits(unsigned count, unsigned stride = 1) const
    {
        const unsigned pos = in.Position();
        return !in.Failed() && pos <= end && count <= (end - pos) / stride;
    }

    bool Tree(IndexTree& tree, std::string* normalized = nullptr)
    {
        if (in.Read32() != acs) return false;
        tree.version = in.Read32();
        tree.reserved = in.Read32();
        const unsigned size = in.Read32();
        if (tree.version > 1 || size > INT_MAX || !Fits(size)) return false;
        tree.data.resize(size);
        return in.Read(tree.data.data(), size) == size && Decode(tree.data, tree.version, normalized, true);
    }

    // 46E4D0 v1 embedded two dependency lists per asset. V2 moved them out of the index.
    bool Dependencies()
    {
        uint16_t version;
        if (in.Read(&version, 2) != 2) return false;
        if (version == 2) return true;
        if (version != 1) return false;
        unsigned count = in.Read32();
        if (!Fits(count, 16)) return false;
        while (count--) {
            in.ReadKUID();
            for (int i = 0; i < 2; ++i) {
                const unsigned n = in.Read32();
                if (!Fits(n, 8)) return false;
                in.Seek(static_cast<int>(n * 8), TStream::Origin::Current);
            }
        }
        return !in.Failed();
    }

    bool Metadata(unsigned version, IndexTables& tables)
    {
        // 49DC30: ID -1 is invalid; the secondary ID is required for anonymous rows.
        if (in.Read32() != 0) return false;
        unsigned count = in.Read32();
        if (!Fits(count, 12)) return false;
        while (count--) {
            auto& row = tables.authors.emplace_back();
            row.name = in.ReadString();
            row.id = in.Read32();
            row.secondaryId = in.Read32();
            if (in.Failed() || row.id == UINT_MAX || (row.name.empty() && row.secondaryId == UINT_MAX)) return false;
        }
        // 44CFE1 / 48DC50: v39 includes KUID data, but v40-42 do not.
        if (version == 39 || version > 42) {
            uint8_t format;
            if (in.Read(&format, 1) != 1 || format) return false;
            count = in.Read32();
            if (!Fits(count, 24)) return false;
            while (count--) {
                auto& [id, tree] = tables.kuidData.emplace_back();
                id = in.ReadKUID();
                if (!Tree(tree)) return false;
            }
        }
        if (version >= 35) {
            uint16_t format;
            if (in.Read(&format, 2) != 2 || format) return false;
            tables.messageSerial = in.Read32();
            count = in.Read32();
            if (!Fits(count, 11)) return false;
            while (count--) {
                auto& row = tables.messages.emplace_back();
                uint8_t present;
                if (in.Read(&row.type, 1) != 1 || in.Read(&present, 1) != 1) return false;
                row.id = present ? in.ReadKUID() : invalid;
                row.text = in.ReadString();
                if (in.Read(&row.flag, 1) != 1) return false;
                row.value = in.Read32();
                if (in.Failed()) return false;
            }
        }
        return true;
    }

    bool Settings(unsigned version, AssetIndex& index)
    {
        auto& tables = index.tables;
        if (version >= 24 && version <= 37) in.ReadString();
        if (version == 36) in.ReadString();
        if (version >= 36) {
            if (in.Read(&tables.flagC4, 1) != 1) return false;
            tables.flagC4 = tables.flagC4 != 0;
        }
        if (version >= 38 && !Tree(tables.tree84)) return false;
        if (version >= 40 && !Tree(tables.tree88)) return false;
        if (version >= 25 && in.Read(&tables.reservedByte, 1) != 1) return false;
        if (version >= 41) {
            if (!Tree(tables.treeC8)) return false;
        } else if (version >= 30) {
            in.Read32();
            in.Read32();
        }
        if (version >= 31 && in.Read(&tables.reservedTime, 8) != 8) return false;
        if (version >= 27) {
            IndexTree settings;
            if (!Tree(settings, &tables.settingsRoot.data)) return false;
            tables.settingsRoot.reserved = settings.reserved;
            View root = tables.settingsRoot.data;
            Tag section;
            while (TakeTag(root, section)) {
                if (!section.type) tables.sections.try_emplace(std::string(section.name), section.data);
            }
        }
        if (version <= 42) ResetLanguage(tables.sections["internet"]);
        for (const auto& [name, data] : tables.sections) {
            View body = data;
            Tag field;
            while (TakeTag(body, field)) {
                if (field.type) index.settings.try_emplace(std::pair{name, std::string(field.name)}, TagText(field));
            }
        }
        return Tree(tables.globalData);
    }

    // 4458A0 owns the table version; each 48C460 row has its own version and terminator.
    bool Archives(IndexTables& tables)
    {
        if (in.Read32() != 0) return false;
        unsigned count = in.Read32();
        if (!Fits(count, 29)) return false;
        while (count--) {
            auto& row = tables.archives.emplace_back();
            if (in.Read32() != 1 || in.Read(&row.flag, 1) != 1) return false;
            row.flag = row.flag != 0;
            row.word08 = in.Read32();
            row.path = in.ReadString();
            row.label = in.ReadString();
            row.word120 = in.Read32();
            unsigned assets = in.Read32();
            if (!Fits(assets, 8)) return false;
            for (unsigned slot = 0; slot < assets; ++slot) {
                const KUID id = in.ReadKUID();
                if (id != invalid) row.assets.push_back(id);
                else row.emptySlots.push_back(slot);
            }
            if (in.Read32() != 0x41494e65) return false;
        }
        return true;
    }

    bool Trailer(unsigned version, AssetIndex& index)
    {
        auto& tables = index.tables;
        const int marker = static_cast<int>(in.Read32());
        if (version >= 32) tables.marker = marker;
        // 46FEB0: the same body for versions 1-3. Keep the on-disk timestamp and names.
        tables.downloadVersion = in.Read32();
        if (tables.downloadVersion < 1 || tables.downloadVersion > 3) return false;
        tables.downloadName = in.ReadString();
        if (in.Read(&tables.downloadTime, 8) != 8) return false;
        unsigned count = in.Read32();
        if (!Fits(count, 4)) return false;
        while (count--) {
            tables.downloadEntries.push_back(in.ReadString());
            if (in.Failed()) return false;
        }
        tables.reservedWord = in.Read32();
        tables.status = in.Read32();
        if (in.Read(&tables.statusValue, 4) != 4 || in.Read32() != 0xdeadd00d ||
            in.Read(tables.identifier, 8) != 8) return false;
        if (version <= 41) {
            uint8_t enabled;
            if (in.Read(&enabled, 1) != 1) return false;
            tables.state = enabled ? 100 : 0;
        } else tables.state = in.Read32();
        if (version >= 47) tables.build = in.Read32();
        if (version >= 49) {
            count = in.Read32();
            if (!Fits(count, 8)) return false;
            while (count--) index.listed.insert(in.ReadKUID());
        }
        return !in.Failed() && in.Position() == end;
    }
};

} // namespace

bool Acs::ReadTree(TStream& input, IndexTree& tree)
{
    return Reader{input, input.Size()}.Tree(tree);
}

bool Acs::WriteTree(TStream& output, const IndexTree& tree)
{
    if (tree.version > 1 || tree.data.size() > INT_MAX || !DecodeTags(tree)) return false;
    const unsigned size = static_cast<unsigned>(tree.data.size());
    return output.Write32(acs) == 4 && output.Write32(tree.version) == 4 && output.Write32(tree.reserved) == 4 &&
           output.Write32(size) == 4 && output.Write(tree.data.data(), size) == size && !output.Failed();
}

bool IndexTables::InArchive(const KUID& id) const
{
    for (const auto& row : archives)
        if (std::find(row.assets.begin(), row.assets.end(), id) != row.assets.end()) return true;
    return false;
}

bool IndexTables::WriteSection(TStream& output, View section) const
{
    const auto i = sections.find(section);
    std::string data;
    if (i != sections.end() && !Decode(i->second, 1, &data, false)) return false;
    const unsigned size = static_cast<unsigned>(data.size());
    return output.Write32(acs) == 4 && output.Write32(1) == 4 && output.Write32(0) == 4 &&
           output.Write32(size) == 4 && output.Write(data.data(), size) == size;
}

unsigned Acs::TagWord(const Tag& tag, unsigned fallback)
{
    if (tag.type == 1) return tag.data.size() == 4 ? Load<unsigned>(tag.data) : fallback;
    return TextWord(TagText(tag), fallback);
}

unsigned IndexTables::ReadWord(View section, View key, unsigned fallback) const
{
    return TagWord(Setting(*this, section, key), fallback);
}

KUID IndexTables::ReadKUID(View section, View key) const
{
    const Tag tag = Setting(*this, section, key);
    if (tag.type == 13) return TagKUID(tag.data);
    return TextKUID(TagText(tag));
}

bool ReadIndexTables(TStream& input, unsigned version, AssetIndex& index)
{
    if (version < 20 || version > 50 || version == 37 || input.Failed()) return false;
    Reader reader{input, input.Size()};
    AssetIndex parsed;
    auto& t = parsed.tables;
    if (!ReadMap(input, parsed.mappings, t.directMappings, t.mappingOrder) ||
        (version >= 26 && !ReadMap(input, parsed.secondaryMappings, t.directSecondaryMappings, t.secondaryMappingOrder)) ||
        !reader.Dependencies() || !reader.Metadata(version, parsed.tables) || !reader.Settings(version, parsed) ||
        !reader.Archives(parsed.tables) || !reader.Trailer(version, parsed)) return false;
    index.mappings = std::move(parsed.mappings);
    index.secondaryMappings = std::move(parsed.secondaryMappings);
    index.settings = std::move(parsed.settings);
    index.listed = std::move(parsed.listed);
    index.tables = std::move(parsed.tables);
    index.byAuthor.clear();
    for (size_t i = 0; i < index.tables.authors.size(); ++i)
        index.byAuthor[index.tables.authors[i].secondaryId] = i;
    return true;
}

} // namespace Trainz
