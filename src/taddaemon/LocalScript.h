#pragma once

#include <filesystem>

namespace Trainz {

struct LocalConfig;

// Append script diagnostics without changing the outcome of earlier config checks.
bool ValidateLocalScript(const std::filesystem::path& directory, LocalConfig& config);

}  // namespace Trainz
