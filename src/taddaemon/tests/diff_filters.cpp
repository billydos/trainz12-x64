#undef NDEBUG
#include "../AssetFilter.h"
#include "../AssetIndex.h"
#include "../DependencyDatabase.h"
#include "Stream.h"

#include <cassert>
#include <cstdio>
#include <initializer_list>

namespace {
using namespace Trainz;

constexpr KUID alpha{-2, 801, 3}, bravo{4, 101, 2}, charlie{4, 101, 1}, delta{44, 8, 0};

void Byte(TStream& s, uint8_t value)
{
    assert(s.Write(&value, 1) == 1);
}

void Group(TStream& s, bool all, bool negate, unsigned count)
{
    s.Write32(0x67727570);
    Byte(s, all);
    Byte(s, negate);
    s.Write32(count);
}

void Flag(TStream& s, unsigned key)
{
    s.Write32(0x626f6f6c);
    s.Write32(key);
}

void Text(TStream& s, unsigned key, const char* text, bool exact = false)
{
    s.Write32(0x7374726e);
    s.Write32(key);
    assert(s.WriteString(text));
    Byte(s, exact);
}

void Range(TStream& s, unsigned key, int low, int high, bool includeLow, bool includeHigh)
{
    s.Write32(0x696e7465);
    s.Write32(key);
    s.Write32(low);
    s.Write32(high);
    Byte(s, includeLow);
    Byte(s, includeHigh);
}

void Check(const AssetIndex& index, auto write, std::initializer_list<KUID> expected, bool valid = true)
{
    Jet::DynamicBuffer request, reply;
    TBuffer in(request), out(reply);
    write(in);
    in.Seek(0);
    assert(FilterAssets(index, in, out) == valid);
    if (!valid) {
        assert(!reply.size);
        return;
    }
    assert(!in.Failed() && !out.Failed() && out.Position() == 4 + 8 * expected.size());
    out.Seek(0);
    assert(out.Read32() == expected.size());
    for (const auto& id : expected) assert(out.ReadKUID() == id);
    assert(out.AtEnd() && !out.Failed());
}

void VersionFilters()
{
    AssetIndex index;
    AssetRecord builtin;
    builtin.id = charlie;
    builtin.text60 = "package";
    builtin.flags[4] = 0x81;
    builtin.flags[5] = 1;
    builtin.text50 = "Original";
    index.StorePackage(std::move(builtin), true);
    const auto replace = [&](bool enabled, bool compatible, bool hidden) {
        AssetRecord row;
        row.id = bravo;
        row.text50 = "Replacement";
        row.text68 = "local";
        row.flags[4] = enabled;
        row.flags[5] = compatible;
        row.flags[12] = hidden ? 0x20 : 0;
        index.StorePackage(std::move(row), true);
    };
    const auto current = [](TStream& s) { Flag(s, 5); };
    const auto obsolete = [](TStream& s) { Flag(s, 6); };
    replace(false, true, false);
    Check(index, current, {bravo});
    Check(index, obsolete, {});
    replace(true, false, false);
    Check(index, obsolete, {});
    replace(true, true, true);
    Check(index, obsolete, {});
    index.listed.insert(bravo);
    replace(true, true, true);
    Check(index, current, {charlie, bravo});
    Check(index, obsolete, {charlie});
    Check(index, [](TStream& s) { Flag(s, 16); }, {charlie});
    replace(false, true, false);
    Check(index, current, {bravo});
    Check(index, obsolete, {});
}

void Populate(AssetIndex& index)
{
    index.records.resize(4);
    auto& d = index.records[0];
    d.id = delta;
    d.text50 = "Delta";
    d.text5c = "editing";
    d.text60 = "package";
    d.flags[12] = 0x20;
    auto& b = index.records[1];
    b.id = bravo;
    b.text50 = "Bravo";
    b.linked = delta;
    b.flags[4] = 0x20;
    b.value30 = 7;
    b.value40 = 1ull << 34;
    b.rating = 3;
    auto& c = index.records[2];
    c.id = charlie;
    c.text50 = "Charlie Train";
    c.rating = 4;
    c.value38 = 1ull << 34;
    auto& a = index.records[3];
    a.id = alpha;
    a.linked = bravo;
    a.text50 = "Zulu";
    a.text4c = "diesel engine";
    a.text54 = "alpha Train";
    a.text68 = "installed";
    a.text64 = "base";
    a.text6c = "AB;CD;EF";
    a.text70 = "US;UK";
    a.text74 = "1980s;1990s";
    a.flags[4] = 0xbd;
    a.flags[5] = 0xff;
    a.flags[12] = 0x14;
    a.flags[13] = 1;
    a.value30 = 7;
    a.value40 = 1ull << 34;
    a.build = 3.7f;
    a.rating = 5;
    index.mappings.emplace(charlie, bravo);
    index.Rebuild();
}

void Values(const AssetIndex& index)
{
    // Wire shapes from 460250 / 4AB5A0. The order differs from both TDX and KUID order.
    Check(index, [](TStream& s) { Group(s, false, false, 0); }, {alpha, bravo, charlie, delta});
    Check(index, [](TStream& s) { Group(s, true, true, 0); }, {});
    Check(index, [](TStream& s) {
        s.Write32(0x61737374);
        s.Write32(0);
        s.Write32(3);
        s.WriteKUID(charlie);
        s.WriteKUID(alpha);
        s.WriteKUID(alpha);
    }, {alpha, charlie});
    Check(index, [](TStream& s) {
        s.Write32(0x61737374);
        s.Write32(1);
        s.Write32(1);
        s.WriteKUID(delta);
    }, {bravo});
    Check(index, [](TStream& s) { Range(s, 0, 3, 5, false, false); }, {charlie});
    Check(index, [](TStream& s) { Range(s, 1, -2, 4, true, false); }, {alpha});
    Check(index, [](TStream& s) { Range(s, 2, 370, 370, true, true); }, {alpha});
    for (unsigned key : {0u, 1u}) {
        Check(index, [key](TStream& s) {
            s.Write32(0x74696d65);
            s.Write32(key);
            s.Write32(0); s.Write32(4);
            s.Write32(1); s.Write32(4);
            Byte(s, 1); Byte(s, 0);
        }, {key ? charlie : bravo});
    }
    Check(index, [](TStream& s) { Text(s, 0, "tRaIn"); }, {alpha, charlie});
    Check(index, [](TStream& s) { Text(s, 0, "Train", true); }, {});
    Check(index, [](TStream& s) { Text(s, 0, "ALPHA train", true); }, {alpha});
    Check(index, [](TStream& s) { Text(s, 0, "Zulu"); }, {});
    Check(index, [](TStream& s) { Text(s, 1, "A|AB;CD;-GH"); }, {alpha});
    Check(index, [](TStream& s) { Text(s, 1, "AB;-CD"); }, {});
    Check(index, [](TStream& s) { Text(s, 1, "--AB;;-GH"); }, {alpha});
    Check(index, [](TStream& s) { Text(s, 1, "GH|"); }, {});
    Check(index, [](TStream& s) { Text(s, 1, ""); }, {alpha, bravo, charlie, delta});
    Check(index, [](TStream& s) { Text(s, 2, "1970s|1980s"); }, {alpha});
    Check(index, [](TStream& s) { Text(s, 3, "coal|ies;gin"); }, {alpha});
    Check(index, [](TStream& s) { Text(s, 3, "train;alpha"); }, {alpha});
    Check(index, [](TStream& s) { Text(s, 3, ""); }, {});
    Check(index, [](TStream& s) { Text(s, 4, "us|U"); }, {});
}

void States(const AssetIndex& index)
{
    Check(index, [](TStream& s) { Flag(s, 0); }, {alpha, delta});
    Check(index, [](TStream& s) { Flag(s, 1); }, {bravo});
    Check(index, [](TStream& s) { Flag(s, 2); }, {alpha, bravo});
    Check(index, [](TStream& s) { Flag(s, 3); }, {charlie});
    Check(index, [](TStream& s) { Flag(s, 5); }, {alpha, bravo, delta});
    Check(index, [](TStream& s) { Flag(s, 6); }, {charlie});
    Check(index, [](TStream& s) { Flag(s, 23); }, {delta});
    // 456F60 checks installed paths and flags 0xC0, not the availability lock at +2C.
    Check(index, [](TStream& s) { Flag(s, 7); }, {alpha, delta});
    Check(index, [](TStream& s) { Flag(s, 8); }, {alpha, bravo, charlie, delta});
    Check(index, [](TStream& s) { Flag(s, 9); }, {delta});
    for (unsigned key : {4, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22})
        Check(index, [key](TStream& s) { Flag(s, key); }, {alpha});
    Check(index, [](TStream& s) {
        Group(s, true, false, 2);
        Flag(s, 2);
        Group(s, false, true, 2);
        Flag(s, 12);
        Flag(s, 13);
    }, {bravo});
    Check(index, [](TStream& s) {
        Group(s, false, false, 2);
        Flag(s, 14);
        Flag(s, 23);
    }, {alpha, delta});
}

void Disconnected(AssetIndex& index)
{
    DependencyDatabase db;
    index.dependencies = &db;
    index.records.back().flags[5] &= 0xbb;
    for (unsigned key : {12, 13}) {
        Jet::DynamicBuffer request, reply;
        TBuffer in(request), out(reply);
        Group(in, true, true, 1);
        Flag(in, key);
        in.Seek(0);
        assert(!FilterAssets(index, in, out));
        Check(index, [key](TStream& s) {
            Group(s, true, false, 2);
            Flag(s, key);
            Flag(s, 1); // No local record needs the deferred lookup.
        }, {});
    }
    index.dependencies = nullptr;
}

void Malformed(const AssetIndex& index)
{
    Check(index, [](TStream& s) { s.Write32(0); }, {}, false);
    Check(index, [](TStream& s) { Flag(s, 0); Byte(s, 1); }, {}, false);
    Check(index, [](TStream& s) { Group(s, true, false, 0xffffffff); }, {}, false);
    Check(index, [](TStream& s) {
        s.Write32(0x61737374); s.Write32(0); s.Write32(2); s.WriteKUID(alpha);
    }, {}, false);
    Check(index, [](TStream& s) {
        s.Write32(0x7374726e); s.Write32(0); s.Write32(10); s.Write32(0);
    }, {}, false);
    const auto nested = [](TStream& s, unsigned groups) {
        for (unsigned i = 0; i < groups; ++i) Group(s, true, false, 1);
        Flag(s, 0);
    };
    Check(index, [&](TStream& s) { nested(s, 63); }, {alpha, delta});
    Check(index, [&](TStream& s) { nested(s, 64); }, {}, false);
    // The node budget includes the root and is shared by sibling groups.
    const auto wide = [](TStream& s, unsigned last) {
        Group(s, true, false, 2);
        for (unsigned count : {2046u, last}) {
            Group(s, false, false, count);
            for (unsigned i = 0; i < count; ++i) Flag(s, 0);
        }
    };
    Check(index, [&](TStream& s) { wide(s, 2047); }, {alpha, delta});
    Check(index, [&](TStream& s) { wide(s, 2048); }, {}, false);
}
}  // namespace

int main()
{
    Trainz::AssetIndex index;
    VersionFilters();
    Populate(index);
    Values(index);
    States(index);
    Malformed(index);
    Disconnected(index);
    std::puts("Command 2 filter fixtures passed");
}
