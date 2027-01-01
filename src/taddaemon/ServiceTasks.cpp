#include "ServiceTasks.h"
#include "Acs.h"
#include "AssetStore.h"
#include "Stream.h"

#include <charconv>
#include <climits>
#include <map>

namespace Trainz {
namespace {
using View = std::string_view;

unsigned Word(View data, View name, unsigned fallback = 0)
{
    Acs::Tag tag;
    while (Acs::TakeTag(data, tag))
        if (tag.name == name) return Acs::TagWord(tag, fallback);
    return fallback;
}

bool SetWord(std::string& data, View name, unsigned value)
{
    return Acs::SetTag(data, {name, {reinterpret_cast<const char*>(&value), 4}, 1});
}

// 57A9E0 removes the old tag before appending. The order is visible in 253.
bool ChangeBuild(AssetStore& store, std::string& data, View name, bool remove, unsigned build)
{
    View rest = data;
    auto start = data.size();
    while (!rest.empty()) {
        const auto pos = data.size() - rest.size();
        Acs::Tag tag;
        if (!Acs::TakeTag(rest, tag)) return false;
        if (tag.name == name) {
            start = pos;
            break;
        }
    }
    if (remove) {
        if (start == data.size()) return true;
        if (!store.MarkTablesDirty()) return false;
        data.erase(start, data.size() - rest.size() - start);
        return true;
    }
    std::string updated(data, 0, start);
    updated.append(rest);
    if (!SetWord(updated, name, build)) return false;
    if (updated == data) return true;
    if (!store.MarkTablesDirty()) return false;
    data.swap(updated);
    return true;
}

// 4B62E0: product zero first. Without it, report only the executable build.
std::string BuildText(View data)
{
    const auto base = Word(data, "product_build_0", UINT_MAX);
    if (base == UINT_MAX) return "61388,";
    std::string text = std::to_string(int(base)) + ',';
    constexpr View prefix = "product_build_";
    Acs::Tag tag;
    while (Acs::TakeTag(data, tag)) {
        if (!tag.name.starts_with(prefix)) continue;
        const auto id = tag.name.substr(prefix.size());
        int product = 0;
        std::from_chars(id.data(), id.data() + id.size(), product);
        if (product) text += std::to_string(int(Acs::TagWord(tag, 0))) + ',';
    }
    return text;
}

// 4491B0 / 449440 / 4495E0 stop at the first missing patch-N, regardless of tag order.
using PatchList = std::map<unsigned, View>;

unsigned PatchNumber(View name)
{
    if (!name.starts_with("patch-")) return UINT_MAX;
    name.remove_prefix(6);
    if (name.size() > 1 && name.front() == '0') return UINT_MAX;
    unsigned n;
    const auto end = name.data() + name.size();
    const auto result = std::from_chars(name.data(), end, n);
    return result.ec == std::errc{} && result.ptr == end ? n : UINT_MAX;
}

PatchList Patches(View data)
{
    PatchList patches;
    Acs::Tag tag;
    while (Acs::TakeTag(data, tag)) {
        const auto n = PatchNumber(tag.name);
        // 5789B0 tests existence before 5790A0 opens the child. A scalar is present but has no fields.
        if (n != UINT_MAX) patches.try_emplace(n, tag.type ? View{} : tag.data);
    }
    unsigned next = 0;
    for (auto it = patches.begin(); it != patches.end(); ++it) {
        if (it->first != next++) {
            patches.erase(it, patches.end());
            break;
        }
    }
    return patches;
}

// 44C780 compares patch-from -> patch-to, not the prompted flag or tag order.
bool ApplyPatches(AssetStore& store, IndexTree& current, IndexTree& incoming)
{
    const auto before = Patches(current.data);
    const auto after = Patches(incoming.data);
    if (before.size() == after.size()) {
        std::map<unsigned, unsigned> targets;
        for (const auto& [n, patch] : after) targets[Word(patch, "patch-from")] = Word(patch, "patch-to");
        bool same = true;
        for (const auto& [n, patch] : before) {
            const auto it = targets.find(Word(patch, "patch-from"));
            if (it == targets.end() || it->second != Word(patch, "patch-to")) {
                same = false;
                break;
            }
        }
        if (same) return true;
    }
    // 448290 keeps the current list for an unknown format. Only 254 raises note bit 7.
    if (!Word(incoming.data, "version")) current = std::move(incoming);
    return SetWord(current.data, "version", 0) && store.MarkDirty(0x80);
}

bool MarkPrompted(AssetStore& store, std::string& data, const PatchList& patches)
{
    View rest = data, pending = data;
    Acs::Tag tag;
    std::string updated;
    while (Acs::TakeTag(rest, tag)) {
        const auto it = patches.find(PatchNumber(tag.name));
        if (it == patches.end() || it->second.data() != tag.data.data() || Word(tag.data, "prompted") == 1) continue;
        std::string fields(tag.data);
        if (!SetWord(fields, "prompted", 1)) return false;
        const auto header = tag.name.size() + 7;
        updated.append(pending.substr(0, pending.size() - rest.size() - tag.data.size()));
        const auto start = updated.size() - header;
        updated += fields;
        Acs::FinishTag(updated, start);
        pending = rest;
    }
    if (!updated.empty()) {
        updated.append(pending);
        if (!store.MarkTablesDirty()) return false;
        data.swap(updated);
    }
    return true;
}

bool Flag(TStream& output, bool value) { return output.Write(&value, 1) == 1; }
} // namespace

bool ServiceTasks::Dispatch(unsigned cmd, unsigned, AssetStore& store, TStream& input, TStream& output)
{
    auto& tables = store.MutableIndex().tables;
    auto done = [&] { return !input.Failed() && input.AtEnd(); };
    uint8_t flag;
    std::string text;
    switch (cmd) {
    case 250: case 251: case 252: {
        const auto id = input.Read32();
        const auto build = cmd == 250 ? input.Read32() : 0;
        if (!done()) return false;
        const auto key = "product_build_" + std::to_string(int(id));
        if (cmd == 252) return output.Write32(Word(tables.tree88.data, key, UINT_MAX)) == 4;
        return ChangeBuild(store, tables.tree88.data, key, cmd == 251, build);
    }
    case 253:
        return done() && output.WriteString(BuildText(tables.tree88.data));
    case 254: {
        IndexTree tree;
        return Acs::ReadTree(input, tree) && done() && ApplyPatches(store, tables.treeC8, tree);
    }
    case 255: case 256: case 257: {
        if (!done()) return false;
        const auto patches = Patches(tables.treeC8.data);
        if (cmd == 256) return MarkPrompted(store, tables.treeC8.data, patches);
        for (const auto& [n, patch] : patches) {
            if (cmd == 255 ? Word(patch, "patch-from") != Word(patch, "patch-to") : !Word(patch, "prompted"))
                return Flag(output, true);
        }
        return Flag(output, false);
    }
    case 280: // 46A5BC: no provider, so neither a handle nor a library version is allocated.
        return Acs::ReadText(input, text) && done() && output.Write32(0) == 4 && output.Write32(0) == 4;
    case 281: // 46A410: releasing an unknown handle has no result body.
        input.Read32();
        return done();
    case 282: case 283: // 46A300 / 46A330 reject the transaction itself.
        return false;
    case 290: // 43CC00: String + PString. No local content match (43DDB9).
        return Acs::ReadText(input, text) && Acs::ReadText(input, text) && done() && Flag(output, false);
    case 303: // 462468: no developer service, so no update is started and no body is sent.
        return done();
    case 304: // 590C70 -> 59C5B1 -> 47A848: connection unavailable, not a successful submission.
        for (int i = 0; i < 3; ++i) if (!Acs::ReadText(input, text)) return false;
        return done() && output.Write32(unsigned(-3)) == 4;
    case 305: // 479D0D: no fresh service response, including a forced refresh.
        return input.Read(&flag, 1) == 1 && done() && Flag(output, false);
    case 306: case 307: // 44213B / 4419E0: content lookup miss.
        return Acs::ReadText(input, text) && done() && Flag(output, false);
    case 308: case 309: // 4679C0 / 467820: no pending service events or returned content records.
        return done() && output.Write32(0) == 4;
    case 310: // 477130 reads a separate value from 311; 43F1E0 constructs a non-null empty String.
        return done() && output.WriteString("");
    case 311: // 477340: remember only in memory. An offline refresh cannot populate 310.
        if (!Acs::ReadText(input, text) || !done()) return false;
        if (submitted != text) submitted = std::move(text);
        return true;
    default:
        return false;
    }
}

} // namespace Trainz
