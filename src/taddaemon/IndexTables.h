#pragma once

#include "KUID.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Trainz {

struct AssetIndex;
class TStream;

struct IndexArchive {
    uint8_t flag;
    unsigned word08;
    std::string path, label;
    unsigned word120;
    std::vector<KUID> assets;
    std::vector<unsigned> emptySlots;  // Null KUID positions excluded from lookups.
};

struct IndexAuthor {
    std::string name;
    unsigned id, secondaryId;
};

struct IndexMessage {
    uint8_t type;
    KUID id;
    std::string text;
    uint8_t flag;
    unsigned value;
};

// A validated ACS$ body, including nested and non-text values in their stored order.
struct IndexTree {
    unsigned version = 1, reserved = 0;
    std::string data;
};

struct IndexTables {
    // Only the exceptions: otherwise the direct and resolved replacements agree.
    std::unordered_map<KUID, KUID, KUIDHash> directMappings, directSecondaryMappings;
    std::vector<KUID> mappingOrder, secondaryMappingOrder;
    std::vector<IndexAuthor> authors;
    std::vector<std::pair<KUID, IndexTree>> kuidData;
    unsigned messageSerial = 0;
    std::vector<IndexMessage> messages;
    uint8_t flagC4 = 0;
    uint8_t reservedByte = 0;
    uint64_t reservedTime = 0;
    IndexTree tree84, tree88, treeC8, globalData;
    // Keep root order, duplicate sections and non-section values alongside the editable view.
    IndexTree settingsRoot;
    std::map<std::string, std::string, std::less<>> sections;
    std::vector<IndexArchive> archives;
    std::map<unsigned, IndexArchive> archiveOriginals;  // Live edits are visible to clients, not to the writer.
    int64_t marker = 0;
    unsigned downloadVersion = 3;
    std::string downloadName;
    uint64_t downloadTime = 0;
    std::vector<std::string> downloadEntries;
    unsigned reservedWord = 0, status = 0;
    float statusValue = 0;
    uint8_t identifier[8]{};
    unsigned state = 100, build = 0;

    bool InArchive(const KUID& id) const;
    bool WriteSection(TStream& output, std::string_view section) const;
    unsigned ReadWord(std::string_view section, std::string_view key, unsigned fallback) const;
    KUID ReadKUID(std::string_view section, std::string_view key) const;
};

bool ReadIndexTables(TStream& input, unsigned version, AssetIndex& index);

} // namespace Trainz
