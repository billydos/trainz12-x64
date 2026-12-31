#pragma once

#include <cstddef>

namespace Trainz {

struct KUID {
    int author;
    int asset;
    int revision;

    bool operator==(const KUID&) const = default;
};
static_assert(sizeof(KUID) == 12);

// 4444A0: KUID set order compares the three fields as unsigned words.
struct KUIDLess {
    bool operator()(const KUID& a, const KUID& b) const noexcept
    {
        if (a.author != b.author) return unsigned(a.author) < unsigned(b.author);
        if (a.asset != b.asset) return unsigned(a.asset) < unsigned(b.asset);
        return unsigned(a.revision) < unsigned(b.revision);
    }
};

struct KUIDHash {
    size_t operator()(const KUID& id) const noexcept
    {
        return (unsigned(id.asset) << 5) ^ unsigned(id.author) ^ unsigned(id.revision);
    }
};

}  // namespace Trainz
