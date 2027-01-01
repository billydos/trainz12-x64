#pragma once

#include <filesystem>

namespace Trainz {
struct AssetIndex;

enum class IndexSource { None, Primary, Temporary, Backup, Prebuilt, Unavailable };

// On failure leave the current snapshot intact. Never rename or repair source files.
bool ReadIndex(const std::filesystem::path& path, AssetIndex& index);
IndexSource LoadIndex(const std::filesystem::path& userData, const std::filesystem::path& prebuilt, AssetIndex& index);

// Probe the header before discarding an unselected generation. Refuse unreadable or newer images.
bool CanReplaceIndex(const std::filesystem::path& path);

}  // namespace Trainz
