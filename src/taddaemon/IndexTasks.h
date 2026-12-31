#pragma once

#include "InfoQueries.h"

#include <string>

namespace Trainz {

struct AssetIndex;
class AssetStore;
struct KUID;
class TStream;

class IndexTasks {
public:
    InfoQueries info;

    bool Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output);
    // Like Dispatch, called while holding the store lock.
    static std::string AuthorName(const AssetIndex& index, int author, unsigned* profile = nullptr);
    static bool Generate(AssetStore& store, KUID& id);
};

} // namespace Trainz
