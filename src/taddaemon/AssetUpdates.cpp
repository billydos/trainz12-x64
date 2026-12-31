#include "AssetStore.h"
#include "Acs.h"
#include "Stream.h"

namespace Trainz {
namespace {
// Mutation requests must have the complete string, even though 585E60 tolerates short bodies.
bool Text(TStream& input, std::string& value)
{
    const auto n = input.Read32();
    if (input.Failed() || n > 0xffff || n > input.Size() - input.Position()) return false;
    if (!n) return true;
    value.resize(n);
    if (input.Read(value.data(), n) != n || value.find('\0') != n - 1) return false;
    value.pop_back();
    return true;
}
} // namespace

// 44DF80 / 44E0C0 / 44E220: retain unrelated ACS fields and replace the first matching key.
bool AssetStore::SetSetting(unsigned command, TStream& input)
{
    std::string section, key, value;
    if (!Text(input, section) || !Text(input, key) || section.size() > 254 || key.size() > 254) return false;
    const auto name = std::pair{section, key};
    auto& tables = index.tables;
    uint8_t type;
    if (command == 103) {
        if (!Text(input, value) || !input.AtEnd()) return false;
        const auto old = index.settings.find(name);
        if (old == index.settings.end() ? value.empty() : old->second == value) return true;
        type = 3;
        value += '\0';
    } else if (command == 105) {
        const auto word = input.Read32();
        if (input.Failed() || !input.AtEnd()) return false;
        if (tables.ReadWord(section, key, !word) == word) return true;
        type = 1;
        value.assign(reinterpret_cast<const char*>(&word), 4);
    } else {
        const auto id = input.ReadKUID();
        if (input.Failed() || !input.AtEnd()) return false;
        if (tables.ReadKUID(section, key) == id) return true;
        type = 13;
        const unsigned words[]{(unsigned(id.author) & 0x1ffffff) | (unsigned(id.revision) << 25), unsigned(id.asset)};
        value.assign(reinterpret_cast<const char*>(words), sizeof(words));
    }
    auto& bytes = tables.sections[section];
    std::string_view remaining = bytes;
    size_t pos = bytes.size(), length = 0;
    while (!remaining.empty()) {
        Acs::Tag field;
        const auto before = remaining.size();
        if (!Acs::TakeTag(remaining, field)) return false;
        if (field.name == key) {
            pos = bytes.size() - before;
            length = before - remaining.size();
            break;
        }
    }
    std::string tag(4, 0);
    tag += char(key.size() + 1);
    tag += key;
    tag += '\0';
    tag += char(type);
    tag += value;
    Acs::FinishTag(tag, 0);
    bytes.replace(pos, length, tag);
    index.settings[name] = Acs::TagText({key, value, type});
    if (section == "kuid-generator" && key == "base-kuid") {
        const auto id = tables.ReadKUID(section, key);
        index.generatorAuthor = id == KUID{-1, -1, 127} ? -2 : id.author;
    }
    return scheduler.MarkDirty(0x40, clock);
}

bool AssetStore::Update(unsigned command, TStream& input, TStream& output)
{
    std::lock_guard lock(Mutex());
    if (!active) return false;
    if (command == 5) return input.AtEnd() && output.Write32(index.tables.state) == 4;
    if (command == 8) {
        const unsigned level = input.Read32();
        if (input.Failed() || !input.AtEnd()) return false;
        if (int(level) <= int(index.tables.state)) return true;
        index.tables.state = level;
        return scheduler.MarkDirty(0x10, clock);
    }
    if (command == 103 || command == 105 || command == 107) return SetSetting(command, input);
    if (command < 50 || command > 55) return false;
    const KUID id = input.ReadKUID();
    std::string text;
    uint8_t byte = 0;
    if (command >= 52 && command <= 54) {
        if (!Text(input, text)) return false;
    } else if (input.Read(&byte, 1) != 1) return false;
    if (input.Failed() || !input.AtEnd()) return false;
    // The lookup returns a view into this mutable snapshot. None of these commands change the key.
    auto* row = const_cast<AssetRecord*>(index.Find(id));
    if (!row) return true;
    switch (command) {
    case 50: row->rating = byte ? 5 : 0xff; break;
    case 51: row->flags[4] = (row->flags[4] & ~1u) | (byte != 0); break;
    case 52: row->text48 = std::move(text); break;
    case 53: row->text54 = std::move(text); row->BuildSearchText(); break;
    case 54: row->text4c = std::move(text); row->BuildSearchText(); break;
    case 55:
        if (byte > 5) return true;
        row->rating = byte;
        break;
    }
    return scheduler.MarkDirty(command == 50 ? 1 : 2, clock);
}

} // namespace Trainz
