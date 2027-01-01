#pragma once

#include "KUID.h"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

namespace Trainz {

// One read-only v102 Jet member. No game archive or external profile is needed.
inline void WriteRepairArchive(const std::filesystem::path& path, const std::string& folder, KUID id)
{
    const auto word = [](unsigned value) { return std::string(reinterpret_cast<const char*>(&value), 4); };
    const auto config = "kuid <kuid2:" + std::to_string(id.author) + ":" + std::to_string(id.asset) + ":" +
                        std::to_string(id.revision) + ">\nkind \"library\"\ntrainz-build 3.3\n";
    auto entry = folder + "/config.txt";
    std::replace(entry.begin(), entry.end(), '\\', '/');
    assert(entry.size() < 260);
    entry.resize(260);
    const auto size = unsigned(config.size());
    entry += word(size) + word(size);
    entry.resize(288);
    constexpr unsigned data = 44 + 8 + 288;
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << "ARCHINFO" << word(32) << "0CRA" << word(0x102) << word(1) << word(data + size)
        << word(61388) << std::string(12, '\0') << "FIL " << word(288 + size) << entry << config
        << "IDX " << word(296) << word(data) << word(size) << entry;
    out.close();
    assert(out);
}

} // namespace Trainz
