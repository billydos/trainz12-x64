#pragma once

#include "KUID.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace Trainz { struct IndexTree; }

namespace Trainz::Acs {

struct Tag {
    std::string_view name, data;
    uint8_t type = 0;
};

bool TakeTag(std::string_view& body, Tag& tag);
bool AppendText(std::string& out, std::string_view data, unsigned version);
bool DecodeTags(const IndexTree& tree, std::string* out = nullptr);
void FinishTag(std::string& out, size_t start);
KUID TagKUID(std::string_view bytes);
std::string TagText(Tag tag);
KUID TextKUID(std::string_view text);

} // namespace Trainz::Acs
