#undef NDEBUG
#include "../AssetIndex.h"
#include "../AssetState.h"
#include "../DependencyDatabase.h"
#include "Stream.h"

#include <cassert>
#include <initializer_list>

namespace {
using namespace Trainz;
using IDs = std::initializer_list<KUID>;

constexpr KUID base{7, 5, 0}, local{7, 5, 1}, gap{7, 5, 2}, latest{7, 5, 3};
constexpr KUID root{2, 1, 0}, leaf{9, 2, 0}, legacy{-2, 5, 127}, absent{11, 12, 4};
constexpr KUID invalid{-1, -1, 127};

struct Exchange {
    Jet::DynamicBuffer request, reply;
    TBuffer input{request}, output{reply};

    bool Run(const AssetIndex& index, unsigned command)
    {
        input.Seek(0);
        const bool ok = DispatchAssetQuery(command, index, input, output);
        if (ok) assert(input.AtEnd() && !input.Failed() && !output.Failed());
        output.Seek(0);
        return ok;
    }
};

void Query(const AssetIndex& index, unsigned command, IDs request, IDs expected, int flag = -1)
{
    Exchange tx;
    if (command != 26 && command != 27 && command != 43 && command != 45)
        tx.input.Write32(static_cast<unsigned>(request.size()));
    for (auto id : request) tx.input.WriteKUID(id);
    assert(tx.Run(index, command));
    if (flag >= 0) {
        uint8_t value;
        assert(tx.output.Read(&value, 1) == 1 && value == flag);
    } else {
        if ((command >= 42 && command <= 45) || command == 66)
            assert(tx.output.Read32() == expected.size());
        for (auto id : expected) assert(tx.output.ReadKUID() == id);
    }
    assert(!tx.output.Failed() && tx.output.AtEnd());
}

void Versions(AssetIndex& index)
{
    const auto versions = index.Versions(gap);
    assert(versions.size() == 3 && index.records[versions[0]].id == base &&
           index.records[versions[1]].id == local && index.records[versions[2]].id == latest);
    assert(IsObsolete(index, *index.Find(base)));
    assert(!IsObsolete(index, *index.Find(local)));
    assert(!PrimaryMatchesSecondary(index, *index.Find(local)));
    assert(PrimaryMatchesSecondary(index, *index.Find(latest)));
    // No implicit upgrade across an unmapped revision, even when a higher revision exists.
    Query(index, 26, {base}, {local});
    Query(index, 27, {base}, {latest});
    Query(index, 27, {gap}, {gap});
    Query(index, 71, {legacy, base, base, invalid}, {gap, local, local, invalid});
    Query(index, 75, {legacy, gap, local}, {latest, gap, latest});
    Query(index, 76, {base, legacy, absent}, {local, gap, latest});
    Query(index, 76, {}, {});
    Query(index, 43, {base}, {});
    Query(index, 43, {latest}, {base, local, absent, legacy});
    Query(index, 45, {base}, {base, local, latest, absent, legacy});
    Query(index, 45, {invalid}, {invalid});
    Query(index, 66, {legacy, latest, legacy, invalid}, {base, local, latest, absent, legacy, invalid});
    Query(index, 66, {legacy, base, gap, root}, {root, base, local, gap, latest, absent, legacy});
    Exchange count;
    assert(count.Run(index, 72) && count.output.Read32() == 5 && count.output.AtEnd());
}

void VersionChanges()
{
    AssetIndex index;
    const auto install = [&](KUID id, bool builtin = false) {
        AssetRecord row;
        row.id = id;
        row.text50 = "Same name";
        row.flags[4] = builtin ? 0x81 : 1;
        row.flags[5] = 1;
        if (builtin) row.text60 = "builtin";
        else row.text68 = "local";
        index.StorePackage(std::move(row), true);
    };
    install(base, true);
    index.records.front().flags[8] = 1; // Warm, not obsolete.
    install(local);
    assert(!index.Find(base)->flags[8] && IsObsolete(index, *index.Find(base)));
    assert(index.MapVersion(leaf, local));
    install(latest);
    Query(index, 43, {latest}, {base, local, gap, leaf});
    Query(index, 71, {base, local, gap, leaf}, {latest, latest, latest, latest});
    assert(index.tables.directMappings.at(leaf) == local);
    assert(index.tables.directSecondaryMappings.at(leaf) == local);
    install(local); // A tied display name and a later write of an older version do not promote it.
    assert(index.records.size() == 3 && index.displayOrder.size() == 3);
    Query(index, 76, {base, local}, {latest, latest});
    index.RemoveVersion(latest);
    Query(index, 43, {local}, {base});
    Query(index, 71, {base, local, gap, leaf}, {local, local, gap, leaf});
    assert(!IsObsolete(index, *index.Find(local)) && index.tables.directMappings.empty());
    install(legacy);
    constexpr KUID negative{-2, 5, 0};
    Query(index, 26, {negative}, {negative});
    Query(index, 27, {negative}, {negative});
}

void Flags(AssetIndex& index)
{
    AssetRecord r;
    r.id = base;
    r.flags[8] = 1;
    assert(!IsObsolete(index, r)); // cached false overrides the mapping
    r.flags[6] = 8;
    assert(IsObsolete(index, r));
    r.text5c = "editing";
    assert(IsInstalled(r) && !IsLocal(index, r));
    r.text60 = "package";
    r.flags[12] = 0x20;
    assert(!IsLocal(index, r));
    index.listed.insert(r.id);
    assert(IsLocal(index, r));
    r.flags[4] = 0x98;
    r.flags[5] = 0x98;
    index.generatorAuthor = -2;
    assert(IsArchived(index, r) && !IsModified(r) && IsFaulty(index, r) && !HasWarnings(index, r));
    index.generatorAuthor = r.id.author;
    assert(HasWarnings(index, r));
    index.generatorAuthor = -2;
    r.text68 = "modified";
    assert(IsModified(r) && HasWarnings(index, r));
    r.flags[5] = 0x18;
    assert(!IsFaulty(index, r) && !HasWarnings(index, r));
}

void Dependencies(AssetIndex& index)
{
    DependencyDatabase db;
    assert(db.Open(":memory:"));
    index.dependencies = &db;
    const auto replace = [&](KUID id, IDs edges) { assert(db.Replace(id, {edges.begin(), edges.size()})); };
    const auto& parent = *index.Find(root);
    auto& child = index.records[0];
    assert(child.id == leaf);
    replace(root, {base});
    replace(local, {root, leaf});
    assert(HasMissingDependencies(index, parent) == false && HasFaultyDependencies(index, parent) == false);
    child.flags[5] = 0x88;
    assert(HasMissingDependencies(index, parent) == false && HasFaultyDependencies(index, parent) == true);
    child.text60.clear();
    assert(HasMissingDependencies(index, parent) == true && HasFaultyDependencies(index, parent) == false);
    replace(local, {root, absent});
    assert(HasMissingDependencies(index, parent) == true && HasFaultyDependencies(index, parent) == true);
    child.text60 = "package";
    child.flags[5] = 0x46;  // cached missing, cached no faulty dependencies
    replace(local, {leaf});
    assert(HasMissingDependencies(index, parent) == true && HasFaultyDependencies(index, parent) == false);
    replace(root, {leaf, base});
    replace(legacy, {gap});
    Query(index, 42, {root, invalid, local, root}, {base, leaf, leaf, base, leaf});
    // 475100 covers the gap inside [0,3]. Reverse queries combine parents into one set.
    Query(index, 44, {latest}, {root, legacy});
    Query(index, 44, {leaf, base, leaf}, {root, local, legacy});
    Query(index, 46, {leaf, local}, {}, 1);
    Query(index, 46, {leaf}, {}, 0);
    Query(index, 60, {latest}, {}, 1);
    Query(index, 60, {root}, {}, 0);
    Query(index, 60, {}, {}, 0);
    Query(index, 46, {}, {}, 0);
    db.Close();
    // Invalid IDs contribute no edges and require no SQL lookup.
    Query(index, 42, {invalid}, {});
    Query(index, 44, {invalid}, {});
    for (unsigned command : {42u, 44u, 46u, 60u}) {
        Exchange tx;
        tx.input.Write32(1);
        tx.input.WriteKUID(root);
        assert(!tx.Run(index, command));
    }
    assert(!HasMissingDependencies(index, parent).has_value() && !HasFaultyDependencies(index, parent).has_value());
    assert(HasMissingDependencies(index, child) == true && HasFaultyDependencies(index, child) == false);
    index.dependencies = nullptr;
    assert(!HasMissingDependencies(index, parent).has_value() && !HasFaultyDependencies(index, parent).has_value());
    assert(HasMissingDependencies(index, *index.Find(latest)) == false);
}

void InvalidInput(const AssetIndex& index)
{
    for (unsigned command : {42u, 44u, 46u, 60u, 66u, 71u, 75u, 76u}) {
        Exchange missing;
        assert(!missing.Run(index, command) && !missing.reply.size);
        Exchange tx;
        tx.input.Write32(0x20000001u);  // count * 8 would wrap to one KUID
        tx.input.WriteKUID(base);
        assert(!tx.Run(index, command) && !tx.reply.size);
    }
    Exchange extra;
    extra.input.WriteKUID(base);
    extra.input.Write32(1);
    assert(!extra.Run(index, 26) && !extra.reply.size);
    Exchange shortId;
    shortId.input.Write32(1);
    assert(!shortId.Run(index, 45) && !shortId.reply.size);
}
}  // namespace

int main()
{
    AssetIndex index;
    for (auto id : {leaf, latest, root, local, base}) {
        auto& record = index.records.emplace_back();
        record.id = id;
        if (id == root || id == local || id == leaf) record.text60 = "package";
    }
    index.mappings = {{base, local}, {legacy, gap}};
    index.secondaryMappings = {{legacy, latest}, {base, latest}, {local, latest}, {absent, latest}};
    index.Rebuild();
    Versions(index);
    VersionChanges();
    Flags(index);
    Dependencies(index);
    InvalidInput(index);
}
