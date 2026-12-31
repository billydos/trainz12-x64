#pragma once

#include <filesystem>

namespace Trainz {

struct AssetIndex;
class TStream;

// The caller owns publication. Never truncate an existing file or reuse a nonempty stream.
bool WriteIndex(const std::filesystem::path& output, const AssetIndex& index);
bool WriteIndex(TStream& output, const AssetIndex& index);

} // namespace Trainz
