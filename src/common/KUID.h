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

struct KUIDHash {
    size_t operator()(const KUID& id) const noexcept
    {
        return (unsigned(id.asset) << 5) ^ unsigned(id.author) ^ unsigned(id.revision);
    }
};

}  // namespace Trainz
