#include "AssetIndex.h"
#include "AssetState.h"
#if defined(_WIN64)
#include <cstdlib>
#else
#include "../jet/core/KernelStandard_7c/Crt80.h"
#endif

#include <algorithm>
#include <numeric>
#include <set>

namespace Trainz {
namespace {

// 445F20 / 627008: ASCII letters precede punctuation, controls sort last.
unsigned Rank(unsigned char c)
{
    const unsigned letter = (c | 0x20u) - 'a';
    if (letter < 26) return letter + 1;
    return c < 32 ? 255 : c;
}

int __cdecl CompareNames(const void* a, const void* b)
{
    const auto name = [](const void* item) {
        const auto* r = *static_cast<const AssetRecord* const*>(item);
        return (r->text54.empty() ? r->text50 : r->text54).c_str();
    };
    const char* left = name(a);
    const char* right = name(b);
    while (*left && *right) {
        const unsigned x = Rank(*left++), y = Rank(*right++);
        if (x != y) return x < y ? -1 : 1;
    }
    return int(*left != 0) - int(*right != 0);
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
        if (old->second == resolved) {
            assign(from, to);
            return;
        }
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

}  // namespace

void AssetIndex::Rebuild()
{
    byId.resize(records.size());
    std::iota(byId.begin(), byId.end(), size_t{0});
    std::sort(byId.begin(), byId.end(), [&](size_t a, size_t b) {
        return KUIDLess{}(records[a].id, records[b].id);
    });

    for (auto& record : records) record.BuildSearchText();
    RefreshDisplayOrder();

    const auto reverse = [](auto& result, const auto& edges) {
        result.clear();
        result.reserve(edges.size());
        for (const auto& [from, to] : edges) result.emplace(to, from);
    };
    reverse(aliases, secondaryMappings);
    reverse(localAliases, mappings);
}

void AssetIndex::InvalidateObsolete(KUID id)
{
    // +28 is a generation in memory but just a validity bit on disk.
    if (const auto* row = Find(id)) records[row - records.data()].flags[8] = 0;
}

bool AssetIndex::MapVersion(KUID from, KUID to)
{
    // 44F5A0 / 44C2E1: +4C tracks known replacements; +68 requires a usable local target.
    Redirect(secondaryMappings, tables.directSecondaryMappings, aliases, from, to, ResolvePrimary(*this, to));
    const auto* target = Find(to);
    if (!target || !(target->flags[4] & 1) || !(target->flags[5] & 1) || !IsLocal(*this, *target)) return false;
    const auto resolved = ResolveSecondary(*this, to);
    const bool changed = from != resolved && ResolveSecondary(*this, from) != resolved;
    Redirect(mappings, tables.directMappings, localAliases, from, to, resolved);
    if (changed) InvalidateObsolete(from);
    return changed;
}

void AssetIndex::AddVersion(KUID id, std::span<const KUID> obsolete)
{
    // 44BF61 / 44C01F: include gaps, but never expand a negative author's legacy revision.
    if (id.author >= 0)
        for (int revision = 0; revision < id.revision; ++revision)
            MapVersion({id.author, id.asset, revision}, id);
    // 44C206–44C277: positive-author obsolete-table entries cover the whole base asset.
    for (auto old : obsolete) {
        if (old.author <= 0) MapVersion(old, id);
        else for (old.revision = 0; old.revision <= 127; ++old.revision) MapVersion(old, id);
    }
}

void AssetIndex::RemoveVersion(KUID id)
{
    // 44EF50 removes both sets of incoming edges before replaying surviving rows in KUID order.
    if (!localAliases.contains(id) && !aliases.contains(id)) return;
    std::set<KUID, KUIDLess> sources;
    std::vector<std::pair<KUID, KUID>> redirects;
    const auto remove = [&](auto& map, auto& direct, auto& reverse) {
        const auto [first, end] = reverse.equal_range(id);
        for (auto it = first; it != end; ++it) {
            sources.insert(it->second);
            // TDX keeps direct edges through superseded versions. Preserve those of a
            // surviving replacement when its final target goes away.
            const auto edge = direct.find(it->second);
            if (edge != direct.end() && (edge->first.author == edge->second.author ?
                edge->first.asset != edge->second.asset : edge->second.author < 0))
                redirects.emplace_back(edge->first, edge->second);
            map.erase(it->second);
            if (edge != direct.end()) direct.erase(edge);
        }
        reverse.erase(first, end);
    };
    remove(mappings, tables.directMappings, localAliases);
    remove(secondaryMappings, tables.directSecondaryMappings, aliases);
    for (const auto source : sources) {
        if (!Find(source)) continue;
        InvalidateObsolete(source);
        AddVersion(source);
    }
    for (const auto& [from, to] : redirects)
        if (sources.contains(to) && Find(to)) MapVersion(from, to);
}

void AssetIndex::RefreshDisplayOrder()
{
    // Always start from file order: equal names can change places in VC80 qsort.
    displayOrder.clear();
    displayOrder.reserve(records.size());
    for (auto& record : records) displayOrder.push_back(&record);
#if defined(_WIN64)
    // The display permutation is not serialized. Only Win32 reproduces VC80 ties.
    using std::qsort;
#else
    // 447C20: use the same CRT because ties are not stable.
    using Jet::Crt80::qsort;
#endif
    if (displayOrder.size() > 1)
        qsort(displayOrder.data(), displayOrder.size(), sizeof(displayOrder[0]), CompareNames);
}

bool AssetIndex::StorePackage(AssetRecord&& row, bool keepDisplaySorted, std::span<const KUID> obsolete)
{
    row.BuildSearchText();
    const auto it = std::lower_bound(byId.begin(), byId.end(), row.id, [&](size_t pos, KUID key) {
        return KUIDLess{}(records[pos].id, key);
    });
    const AssetRecord* current;
    if (it != byId.end() && records[*it].id == row.id) {
        auto& old = records[*it];
        current = &old;
        const auto* incoming = &row;
        const bool moved = CompareNames(&current, &incoming) != 0;
        old = std::move(row);
        RemoveVersion(old.id);
        AddVersion(old.id, obsolete);
        if (!moved) return false;
        if (keepDisplaySorted) displayOrder.erase(std::find(displayOrder.begin(), displayOrder.end(), current));
    } else {
        // A multi-tick repair must keep existing display pointers valid across vector growth.
        std::vector<size_t> positions;
        if (keepDisplaySorted && records.size() == records.capacity()) {
            positions.reserve(displayOrder.size());
            for (auto* ptr : displayOrder) positions.push_back(ptr - records.data());
        }
        byId.insert(it, records.size());
        records.push_back(std::move(row));
        for (size_t i = 0; i < positions.size(); ++i) displayOrder[i] = &records[positions[i]];
        current = &records.back();
        AddVersion(current->id, obsolete);
    }
    if (keepDisplaySorted) {
        const auto pos = std::upper_bound(displayOrder.begin(), displayOrder.end(), current,
            [](const AssetRecord* a, const AssetRecord* b) { return CompareNames(&a, &b) < 0; });
        displayOrder.insert(pos, current);
    }
    return true;
}

void AssetIndex::RefreshGenerator()
{
    const auto id = tables.ReadKUID("kuid-generator", "base-kuid");
    generatorAuthor = id == KUID{-1, -1, 127} ? -2 : id.author;
}

const AssetRecord* AssetIndex::Find(const KUID& id) const
{
    const auto it = std::lower_bound(byId.begin(), byId.end(), id, [&](size_t pos, KUID key) {
        return KUIDLess{}(records[pos].id, key);
    });
    return it != byId.end() && records[*it].id == id ? &records[*it] : nullptr;
}

std::span<const size_t> AssetIndex::Versions(const KUID& id) const
{
    const KUID base{id.author, id.asset, 0};
    auto first = std::lower_bound(byId.begin(), byId.end(), base, [&](size_t pos, KUID key) {
        return KUIDLess{}(records[pos].id, key);
    });
    auto end = first;
    while (end != byId.end() && records[*end].id.author == id.author && records[*end].id.asset == id.asset) ++end;
    return {first, end};
}

KUID AssetIndex::ResolveRecordKUID(const KUID& id) const
{
    const auto* record = Find(id);
    return record ? ResolveSecondary(*this, record->linked) : KUID{-1, -1, 127};
}

}  // namespace Trainz
