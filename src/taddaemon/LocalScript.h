#pragma once

#include <filesystem>
#include <span>
#include <string_view>

namespace Trainz {

struct LocalConfig;
struct ScriptSource { std::string_view filename, bytes; };

// Configure once before starting workers. Primary source first, then its verified include closure.
using ScriptCompiler = bool (*)(const std::filesystem::path& privateRoot, std::span<const ScriptSource> sources,
                                LocalConfig& config);
void SetLocalScriptCompiler(ScriptCompiler compiler);

// Append script diagnostics without changing the outcome of earlier config checks.
bool ValidateLocalScript(const std::filesystem::path& directory, LocalConfig& config,
                         const std::filesystem::path& privateRoot);

}  // namespace Trainz
