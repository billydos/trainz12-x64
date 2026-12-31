#include "AssetFilter.h"
#include "AssetIndex.h"
#include "AssetState.h"
#include "Stream.h"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Trainz {
namespace {

// 4AB3F0: the tag is a little-endian word, not four bytes in spelling order.
enum Tag : unsigned {
    Boolean = 0x626f6f6c, Integer = 0x696e7465, Timestamp = 0x74696d65,
    Text = 0x7374726e, Group = 0x67727570, AssetID = 0x61737374
};

struct Element {
    unsigned tag, key;
    uint8_t first, second;  // inclusive endpoints, exact name, or AND / NOT
    uint64_t lower, upper;
    std::string text;
    std::vector<KUID> ids;
    std::vector<Element> children;
};

// 4AB5A0 / 4AB640. Local limits bound nesting and allocations across all siblings.
struct Reader {
    TStream& in;
    unsigned size;
    unsigned nodesLeft = 4095;  // root already allocated
    unsigned idsLeft = 1u << 20;

    bool Read(Element& e, unsigned depth)
    {
        if (depth >= 64) return false;
        e.tag = in.Read32();
        if (e.tag != Group) e.key = in.Read32();
        if (in.Failed()) return false;
        switch (e.tag) {
        case Boolean:
            return true;
        case Integer:
            e.lower = in.Read32();
            e.upper = in.Read32();
            break;
        case Timestamp:
            if (in.Read(&e.lower, 8) != 8 || in.Read(&e.upper, 8) != 8) return false;
            break;
        case Text:
            e.text = in.ReadString();
            return !in.Failed() && in.Read(&e.first, 1) == 1;
        case AssetID: {
            const unsigned count = in.Read32();
            if (in.Failed() || count > idsLeft || count > (size - in.Position()) / 8) return false;
            idsLeft -= count;
            e.ids.reserve(count);
            for (unsigned i = 0; i < count; ++i) e.ids.push_back(in.ReadKUID());
            std::sort(e.ids.begin(), e.ids.end(), KUIDLess{});
            return !in.Failed();
        }
        case Group:
            break;
        default:
            return false;
        }
        if (in.Failed() || in.Read(&e.first, 1) != 1 || in.Read(&e.second, 1) != 1) return false;
        if (e.tag == Group) {
            const unsigned count = in.Read32();
            if (in.Failed() || count > nodesLeft || count > (size - in.Position()) / 8) return false;
            nodesLeft -= count;
            e.children.resize(count);
            for (auto& child : e.children) if (!Read(child, depth + 1)) return false;
        }
        return true;
    }
};

std::string_view Name(const AssetRecord& r)
{
    return r.text54.empty() ? r.text50 : r.text54;
}

// 4A7F70, key names at 4A61B0.
std::optional<bool> Flag(unsigned key, const AssetIndex& index, const AssetRecord& r)
{
    const unsigned f = r.flags[4];
    switch (key) {
    case 0: return IsInstalled(r);
    case 1: return (f & 0x20) && !IsInstalled(r);
    case 2: return (f & 0x20) != 0;
    case 3: return !(f & 0x20) && !IsInstalled(r);
    case 4: return IsLocal(index, r);
    case 5: return PrimaryMatchesSecondary(index, r);
    case 6: return IsObsolete(index, r);
    case 7: return IsModified(r);
    case 8: return !Name(r).empty();
    case 9: return !r.text5c.empty();
    case 10: return IsArchived(index, r);
    case 11: return (f & 1) != 0;
    case 12: return HasMissingDependencies(index, r);
    case 13: return HasFaultyDependencies(index, r);
    case 14: return IsFaulty(index, r);
    case 15: return (f & 4) != 0;
    case 16: return (f & 0x80) != 0;
    case 17: return (r.flags[12] & 0x10) != 0;
    case 18: return (r.flags[12] & 4) != 0;
    case 19: return HasWarnings(index, r);
    case 20: return r.flags[13] != 0;
    case 21: return (r.flags[5] & 1) != 0;
    case 22: return (f & 0x80) && r.text64 == "base";  // 5BD729 -> 62A52C
    case 23: return (r.flags[12] & 0x20) && !IsListed(index, r);
    default: return false;
    }
}

// 445F20 / 57F470: only ASCII letters fold. The exact comparator also
// equates control bytes (01..1F) with FF, unlike substring search.
bool MatchName(std::string_view name, std::string_view query, bool exact)
{
    const auto fold = [exact](unsigned char c) {
        if (exact && c < 0x20) return 0xff;
        return c >= 'A' && c <= 'Z' ? c + 32 : int(c);
    };
    const auto same = [fold](char a, char b) { return fold(a) == fold(b); };
    if (exact) return std::equal(name.begin(), name.end(), query.begin(), query.end(), same);
    return query.empty() || std::search(name.begin(), name.end(), query.begin(), query.end(), same) != name.end();
}

// 4B4E20 / 4B4ED0: '|' separates alternatives, ';' combines required terms.
// Keywords use substring search instead of token membership and have no negation.
bool MatchList(std::string_view list, std::string_view query, bool keywords)
{
    if (keywords && query.empty()) return false;
    do {
        const auto end = query.find('|');
        auto terms = query.substr(0, end);
        while (!terms.empty()) {
            const auto next = terms.find(';');
            const auto term = terms.substr(0, next);
            if (keywords ? list.find(term) == list.npos : !HasToken(list, term)) break;
            if (next == terms.npos) return true;
            terms.remove_prefix(next + 1);
            while (terms.starts_with(';')) terms.remove_prefix(1);
        }
        if (terms.empty()) return true;
        if (end == query.npos) break;
        query.remove_prefix(end + 1);
    } while (!query.empty());
    return false;
}

template<class T>
bool InRange(const Element& e, T value)
{
    const auto lo = static_cast<T>(e.lower), hi = static_cast<T>(e.upper);
    return (e.first ? lo <= value : lo < value) && (e.second ? value <= hi : value < hi);
}

bool MatchValue(const Element& e, const AssetRecord& r)
{
    switch (e.tag) {
    case AssetID:  // 4A7E70
        return e.key <= 1 && std::binary_search(e.ids.begin(), e.ids.end(), e.key ? r.linked : r.id, KUIDLess{});
    case Integer:  // 4A6FD0, constants 5F55E0 / 5F55D8
        if (e.key == 0) return InRange(e, int(r.rating));
        if (e.key == 1) return InRange(e, r.id.author);
        if (e.key == 2) {
            const double build = r.build * 100.0 + 0.1f;
            return build >= -2147483648.0 && build < 2147483648.0 && InRange(e, static_cast<int>(build));
        }
        return false;
    case Timestamp:  // 4A71B0 / 4A67B0
        if (e.key == 0) return InRange(e, !IsInstalled(r) && r.value40 ? r.value40 : r.value30);
        if (e.key == 1) return InRange(e, r.value38);
        return false;
    case Text:  // 4A6CA0
        switch (e.key) {
        case 0: return MatchName(Name(r), e.text, e.first != 0);
        case 1: return MatchList(r.text6c, e.text, false);
        case 2: return MatchList(r.text74, e.text, false);
        case 3: return MatchList(r.text58, e.text, true);
        case 4: return MatchList(r.text70, e.text, false);
        }
    }
    return false;
}

// 447AD0 / 44E520: avoid dependency and validation queries until the cheap
// predicates have had a chance to decide the entire expression (4A6B00).
enum Match { No, Deferred, Yes, LookupFailed };

Match Evaluate(const Element& e, const AssetIndex& index, const AssetRecord& r, bool resolve)
{
    if (e.tag == Boolean) {
        if (!resolve && ((e.key >= 12 && e.key <= 14) || e.key == 19)) return Deferred;
        const auto value = Flag(e.key, index, r);
        if (!value) return LookupFailed;
        return *value ? Yes : No;
    }
    if (e.tag != Group) return MatchValue(e, r) ? Yes : No;
    Match result = e.first || e.children.empty() ? Yes : No;
    for (const auto& child : e.children) {
        const Match value = Evaluate(child, index, r, resolve);
        if (value == LookupFailed) return LookupFailed;
        result = e.first ? std::min(result, value) : std::max(result, value);
        if (result == (e.first ? No : Yes)) break;
    }
    if (!e.second || result == Deferred) return result;
    return result == No ? Yes : No;
}

}  // namespace

// 460250: a single root, then count and packed KUIDs in +AC traversal order.
bool FilterAssets(const AssetIndex& index, TStream& input, TStream& output)
{
    Element root{};
    Reader reader{input, input.Size()};
    if (!reader.Read(root, 0) || !input.AtEnd()) return false;

    const unsigned start = output.Position();
    unsigned count = 0;
    if (output.Write32(0) != 4) return false;
    for (const auto* record : index.displayOrder) {
        Match result = Evaluate(root, index, *record, false);
        if (result == Deferred) result = Evaluate(root, index, *record, true);
        if (result == LookupFailed) return false;
        if (result != Yes) continue;
        if (output.WriteKUID(record->id) != 4 || output.Failed()) return false;
        ++count;
    }
    if (count) {
        const unsigned end = output.Position();
        output.Seek(static_cast<int>(start));
        if (output.Write32(count) != 4) return false;
        output.Seek(static_cast<int>(end));
    }
    return !output.Failed();
}

}  // namespace Trainz
