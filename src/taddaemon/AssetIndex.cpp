#include "AssetIndex.h"
#include "AssetState.h"
#if defined(_WIN64)
#include <cstdlib>
#else
#include "../jet/core/KernelStandard_7c/Crt80.h"
#endif

#include <algorithm>
#include <numeric>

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

    aliases.clear();
    aliases.reserve(secondaryMappings.size());
    for (const auto& [from, to] : secondaryMappings) aliases.emplace(to, from);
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

bool AssetIndex::StorePackage(AssetRecord&& row, bool keepDisplaySorted)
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
