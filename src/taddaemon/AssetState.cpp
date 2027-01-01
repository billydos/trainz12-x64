#include "AssetState.h"
#include "AssetIndex.h"
#include "DependencyDatabase.h"
#include "Stream.h"

#include <algorithm>
#include <set>
#include <unordered_set>
#include <vector>

namespace Trainz {

namespace {
constexpr KUID invalid{-1, -1, 127};

// 4438D0 reads the final target (+18); the loader has already flattened redirects.
KUID Resolve(const auto& mappings, KUID id)
{
    const auto it = mappings.find(id);
    return it == mappings.end() || it->second == invalid ? id : it->second;
}
}  // namespace

KUID ResolvePrimary(const AssetIndex& index, KUID id)  // 456E40
{
    return Resolve(index.secondaryMappings, id);
}

KUID ResolveSecondary(const AssetIndex& index, KUID id)  // 456EB0
{
    return id == invalid ? id : Resolve(index.mappings, id);
}

KUID ResolveAvailable(const AssetIndex& index, KUID id)
{
    // 4BB8E0: an exact hit after the secondary lookup wins, even for an uninstalled record.
    id = ResolveSecondary(index, id);
    return index.Find(id) ? id : ResolvePrimary(index, id);
}

bool IsInstalled(const AssetRecord& record)  // 445EF0
{
    return !record.text60.empty() || !record.text5c.empty() || !record.text68.empty();
}

bool IsModified(const AssetRecord& record)  // 456F60
{
    return !record.text68.empty() || (IsInstalled(record) && !(record.flags[4] & 0xc0));
}

bool IsListed(const AssetIndex& index, const AssetRecord& record)  // 455180
{
    return index.listed.contains(record.id);
}

bool IsLocal(const AssetIndex& index, const AssetRecord& record)  // 4551E0
{
    return (!record.text60.empty() || !record.text68.empty()) &&
           (!(record.flags[12] & 0x20) || IsListed(index, record));
}

bool PrimaryMatchesSecondary(const AssetIndex& index, const AssetRecord& record)  // 457200
{
    const auto primary = ResolvePrimary(index, record.id);
    return primary == invalid || primary == ResolveSecondary(index, record.id);
}

bool IsObsolete(const AssetIndex& index, const AssetRecord& record)
{
    // 4A5C30 / 4574A0: +28 holds the current generation when the saved bit is valid.
    if (record.flags[8]) return (record.flags[6] & 8) != 0;
    return ResolveSecondary(index, record.id) != record.id;
}

bool IsArchived(const AssetIndex& index, const AssetRecord& record)  // 4A5C10 / 457280
{
    if (record.flags[4] & 0x10) return (record.flags[4] & 8) != 0;
    return index.tables.InArchive(record.id);
}

bool IsFaulty(const AssetIndex& index, const AssetRecord& record)
{
    // 455520: without +25:80 the old result is stale; 4594B0 runs package validation.
    return (record.flags[5] & 0x88) == 0x88 && IsLocal(index, record);
}

bool HasWarnings(const AssetIndex& index, const AssetRecord& record)
{
    // 4B0B80 / 4B66C0 also show warnings for the local author's unmodified assets.
    const int author = record.id.author;
    return (record.flags[5] & 0x90) == 0x90 && IsLocal(index, record) &&
           (author == -2 || (author != -1 && author == index.generatorAuthor) || IsModified(record));
}

void InvalidateDependencies(AssetIndex& index)
{
    // Redirects can affect transitive parents through aliases and cycles.
    for (auto& r : index.records) {
        r.flags[5] &= 0xbb; // missing and faulty dependencies
        r.flags[6] &= 0xfb; // builtin dependency tree
    }
}

namespace {
// 459210 / 4596D0 mark a record visited before descending. Keep the equivalent
// state per query so cycles terminate without modifying the shared snapshot.
std::optional<bool> DependencyIssue(const AssetIndex& index, const AssetRecord& root, bool faulty)
{
    if (!IsLocal(index, root)) return false;
    const unsigned value = faulty ? 0x20 : 2;
    const unsigned valid = value << 1;
    if (root.flags[5] & valid) return (root.flags[5] & value) != 0;

    std::unordered_set<const AssetRecord*> seen;
    std::vector<KUID> edges, pending;
    const auto* record = &root;
    for (;;) {
        if (record->id != invalid && seen.insert(record).second) {
            if (!index.dependencies || !index.dependencies->Forward(record->id, edges)) return std::nullopt;
            pending.insert(pending.end(), edges.rbegin(), edges.rend());
        }
        for (;;) {
            if (pending.empty()) return false;
            const auto id = ResolveSecondary(index, pending.back());
            pending.pop_back();
            record = index.Find(id);
            // 459810 also leads to 45993E: an absent record sets the faulty-dependencies bit.
            if (!record || (faulty ? IsFaulty(index, *record) : !IsInstalled(*record))) return true;
            if (!IsLocal(index, *record)) continue;
            if (!(record->flags[5] & valid)) break;
            if (record->flags[5] & value) return true;
        }
    }
}

// 4441F0 / 4BD6B0: 43 returns direct aliases only. 45 also resolves the input
// and includes both endpoints. These are explicit keys, not all known revisions.
void Aliases(const AssetIndex& index, KUID id, bool resolve, std::vector<KUID>& result)
{
    result.clear();
    const KUID target = resolve ? ResolvePrimary(index, id) : id;
    auto [first, end] = index.aliases.equal_range(target);
    for (; first != end; ++first) result.push_back(first->second);
    if (resolve) {
        result.push_back(target);
        if (target != id) result.push_back(id);
    }
    std::sort(result.begin(), result.end(), KUIDLess{});
    result.erase(std::unique(result.begin(), result.end()), result.end());
}

bool WriteList(TStream& output, const auto& ids)  // 467910
{
    if (output.Write32(static_cast<unsigned>(ids.size())) != 4) return false;
    for (const auto& id : ids)
        if (output.WriteKUID(id) != 4) return false;
    return !output.Failed();
}

// 45F420 / 46EE40: each parent contributes its own sorted set, in request
// order. Backfill the total so repeated edges need no second in-memory list.
bool ForwardList(const AssetIndex& index, TStream& input, TStream& output, unsigned count)
{
    const auto start = output.Position();
    if (output.Write32(0) != 4) return false;
    constexpr unsigned maxIds = (64 * 1024 * 1024 - 4) / 8;  // RPC frame limit
    unsigned total = 0;
    std::vector<KUID> edges;
    for (unsigned i = 0; i < count; ++i) {
        const auto id = input.ReadKUID();
        if (input.Failed()) return false;
        if (id == invalid) continue;
        if (!index.dependencies || !index.dependencies->Forward(id, edges) || edges.size() > maxIds - total)
            return false;
        for (const auto& edge : edges)
            if (output.WriteKUID(edge) != 4) return false;
        total += static_cast<unsigned>(edges.size());
    }
    const auto end = output.Position();
    output.Seek(static_cast<int>(start));
    if (output.Write32(total) != 4) return false;
    output.Seek(static_cast<int>(end));
    return !output.Failed();
}

bool QuerySets(unsigned command, const AssetIndex& index, TStream& input, TStream& output, unsigned count)
{
    std::vector<KUID> aliases, edges;
    std::set<KUID, KUIDLess> result;
    const bool existence = command == 46 || command == 60;
    uint8_t found = 0;
    for (unsigned i = 0; i < count; ++i) {
        const auto id = input.ReadKUID();
        if (input.Failed()) return false;
        if (found || (command == 44 && id == invalid)) continue;
        if (command == 66) {  // 4BD710: union of resolved alias groups
            if (result.contains(id)) continue;
            Aliases(index, id, true, aliases);
            result.insert(aliases.begin(), aliases.end());
            continue;
        }
        if (!index.dependencies) return false;
        if (command == 46) {  // 46E7F0
            if (!index.dependencies->Forward(id, edges, true)) return false;
        } else {  // 46EA60 / 46E8C0: group alias revisions before the reverse lookup.
            Aliases(index, id, true, aliases);
            if (!index.dependencies->ReverseRanges(aliases, edges, existence)) return false;
        }
        if (existence) found = !edges.empty();
        else result.insert(edges.begin(), edges.end());
    }
    if (existence) return output.Write(&found, 1) == 1 && !output.Failed();
    return WriteList(output, result);
}
}  // namespace

bool InvalidateDependents(AssetIndex& index, KUID changed, bool faultsOnly)
{
    // 44F190 -> 46EA60 -> 475100: include aliases and gaps in their revision ranges.
    std::vector<KUID> pending{changed}, aliases, parents;
    std::unordered_set<const AssetRecord*> affected;
    while (!pending.empty()) {
        const auto id = pending.back();
        pending.pop_back();
        Aliases(index, id, true, aliases);
        if (!index.dependencies || !index.dependencies->ReverseRanges(aliases, parents)) return false;
        for (const auto& parent : parents) {
            if (parent == changed) continue;
            const auto* row = index.Find(parent);
            if (!row) continue;
            const bool valid = (row->flags[5] & 0x80) && !(row->flags[6] & 1);
            if (!faultsOnly && !valid && !(row->flags[5] & 0x44)) continue;
            if (affected.insert(row).second) pending.push_back(parent);
        }
    }
    // 44F0F0 / 459DAB. Collect first: do not leave a partially cleared chain on SQL failure.
    for (const auto* row : affected) {
        auto& flags = index.records[row - index.records.data()].flags;
        if (faultsOnly) {
            // A repeated failure invalidates the dependency answer, not the parent's own verdict.
            flags[5] &= ~0x40;
            continue;
        }
        flags[5] &= flags[6] & 1 ? 0xbb : 0x3b;
        flags[6] &= 0xfb;
    }
    return true;
}

std::optional<bool> HasMissingDependencies(const AssetIndex& index, const AssetRecord& record)
{
    return DependencyIssue(index, record, false);
}

std::optional<bool> HasFaultyDependencies(const AssetIndex& index, const AssetRecord& record)
{
    return DependencyIssue(index, record, true);
}

bool IsAssetQuery(unsigned command)
{
    return command == 26 || command == 27 || (command >= 42 && command <= 46) || command == 60 ||
           command == 66 || command == 71 || command == 72 || command == 75 || command == 76;
}

bool DispatchAssetQuery(unsigned command, const AssetIndex& index, TStream& input, TStream& output)
{
    if (!IsAssetQuery(command) || input.Failed()) return false;
    if (command == 72)  // 45F760 / 447D00
        return input.AtEnd() && output.Write32(static_cast<unsigned>(index.records.size())) == 4 && !output.Failed();
    if (command == 26 || command == 27 || command == 43 || command == 45) {
        const auto id = input.ReadKUID();
        if (input.Failed() || !input.AtEnd()) return false;
        if (command == 26 || command == 27) {
            const auto resolved = command == 26 ? ResolveSecondary(index, id) : ResolvePrimary(index, id);
            return output.WriteKUID(resolved) == 4 && !output.Failed();
        }
        std::vector<KUID> aliases;
        Aliases(index, id, command == 45, aliases);
        return WriteList(output, aliases);
    }

    const unsigned bytes = input.Size() - input.Position();
    const unsigned count = input.Read32();
    if (input.Failed() || bytes < 4 || (bytes - 4) % 8 || count != (bytes - 4) / 8) return false;
    if (command == 42) return ForwardList(index, input, output, count);
    if (command < 71) return QuerySets(command, index, input, output, count);

    // 463AC0 / 463C90 / 463E60: batch replies preserve order and omit the count.
    for (unsigned i = 0; i < count; ++i) {
        const auto id = input.ReadKUID();
        if (input.Failed()) return false;
        const auto resolved = command == 71 ? ResolveSecondary(index, id) :
                              command == 75 ? ResolvePrimary(index, id) : ResolveAvailable(index, id);
        if (output.WriteKUID(resolved) != 4) return false;
    }
    return !output.Failed();
}

}  // namespace Trainz
