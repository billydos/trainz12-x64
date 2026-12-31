#pragma once

#include "KUID.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace Trainz {

class TStream;

// 458320: suffixes are Win32 record offsets, not positions in the variable-length file.
struct AssetRecord {
    KUID id{-1, -1, 127}, linked{-1, -1, 127};
    uint32_t word0c = 0xffffffff, word10 = 0;
    float build = 0;
    std::array<uint8_t, 14> flags{};  // +20..+2D; packed in memory, separate booleans on disk
    uint8_t rating = 0xff;
    uint64_t value30 = 0, value38 = 0, value40 = 0;
    std::string text48, text4c, text50, text54, text58, text5c, text60, text64, text68, text6c, text70, text74;

    void BuildSearchText();
};

bool ReadAssetRecord(TStream& input, unsigned version, AssetRecord& record);
bool HasToken(std::string_view list, std::string_view term);

}  // namespace Trainz
