#pragma once

#include "AssetRecord.h"

#include <filesystem>
#include <vector>

namespace Trainz {

struct LocalConfig {
    AssetRecord record;
    std::vector<KUID> dependencies, scriptIncludes, obsolete;
    std::string script, className;
    std::vector<std::string> errors, warnings;
    bool parsed = false; // A structurally readable config with a usable ID can still be faulty.
    bool scriptCompiled = false;
};

// Editable text takes precedence. Diagnostics and any recovered ID survive validation failure.
bool ReadLocalConfig(const std::filesystem::path& directory, LocalConfig& result);
// Read-only conversions: the package owner stages the returned bytes.
bool ExportLocalConfig(const std::filesystem::path& directory, std::string& text);
bool CompileLocalConfig(const std::filesystem::path& directory, std::string& bytes);

namespace LocalAsset {
std::string Lower(std::string_view text);
bool ReadFileBytes(const std::filesystem::path& path, std::string& data);
bool SameFile(const std::filesystem::path& a, const std::filesystem::path& b);
bool DerivedTexture(const std::filesystem::path& path);
// Omit derived textures from an edit, or restore unchanged ones on publication.
bool StageTextures(const std::filesystem::path& staged, const std::filesystem::path& installed = {});
bool ParseText(std::string_view input, std::string& body, bool listing = false);
} // namespace LocalAsset

} // namespace Trainz
