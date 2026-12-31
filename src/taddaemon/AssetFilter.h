#pragma once

namespace Trainz {

struct AssetIndex;
class TStream;

bool FilterAssets(const AssetIndex& index, TStream& input, TStream& output);

}  // namespace Trainz
