#include "AssetRecord.h"
#include "AssetState.h"
#include "Stream.h"

#include <bit>
#include <utility>

namespace Trainz {
namespace {
// 57F640: package names use the same fixed-size path and normalization as Jet.
std::string ReadPath(TStream& in)
{
    auto value = in.ReadString();
    if (value.empty()) return {};
    Jet::File::Path path(value.c_str());
    if (path.Length()) {
        path.Normalize();
        path.ReplaceForwardSlashes();
        path.ToLower();
        if (path.Length() > 1) path.DelSlash();
    }
    return path.text;
}
}  // namespace

// 4B4C10: a category/era/region term must match a whole, case-sensitive token.
bool HasToken(std::string_view list, std::string_view term)
{
    bool negate = false;
    while (term.starts_with('-')) {
        negate = !negate;
        term.remove_prefix(1);
    }
    while (!list.empty() && !term.empty()) {
        const auto end = list.find_first_of(";|");
        if (list.substr(0, end) == term) return !negate;
        if (end == list.npos || list[end] == '|') break;
        list.remove_prefix(end + 1);
    }
    return negate;
}

// 458120 / 4B5C30 / 4B4CC0. Keep the explicit keywords first, then unique name tokens.
void AssetRecord::BuildSearchText()
{
    text58 = text4c;
    const auto append = [&](std::string_view word) {
        if (word.empty() || HasToken(text58, word)) return;
        if (!text58.empty()) text58 += ';';
        text58 += word;
    };
    std::string word;
    for (char c : text54.empty() ? text50 : text54) {
        if (c == '|') break;
        if (std::string_view(" \t\r\n'\",();").find(c) != std::string_view::npos) {
            append(word);
            word.clear();
        } else word += c >= 'A' && c <= 'Z' ? char(c + 32) : c;
    }
    append(word);
    if (HasToken(text6c, "ACTV")) append("interactive");
    if (HasToken(text6c, "LOCO")) append("locomotive");
    if (HasToken(text6c, "TEND")) append("tender");
    if (HasToken(text6c, "ROLL")) append("rollingstock");
}

// 458320: read into a fresh record. Counts and field order change independently.
bool ReadAssetRecord(TStream& in, unsigned v, AssetRecord& r)
{
    r.id = in.ReadKUID();
    r.text6c = in.ReadString();
    r.text50 = in.ReadString();
    r.text70 = in.ReadString();
    r.text74 = in.ReadString();
    r.text4c = in.ReadString();
    r.text5c = ReadPath(in);
    r.text60 = ReadPath(in);
    r.text64 = in.ReadString();
    r.text68 = ReadPath(in);
    r.linked = in.ReadKUID();
    if (in.Failed()) return false;

    uint8_t legacy = 0;
    if (v < 44 && in.Read(&legacy, 1) != 1) return false;
    auto& f = r.flags;
    const auto bits = [&](unsigned field, unsigned first, unsigned count) {
        uint8_t bytes[8];
        if (in.Read(bytes, count) != count) return false;
        for (unsigned i = 0; i < count; ++i)
            if (bytes[i]) f[field] |= uint8_t(1u << (first + i));
        return true;
    };
    if (!bits(4, 0, 8) || !bits(5, 1, 3) || (v >= 28 && !bits(5, 4, 1)) || !bits(5, 5, 2)) return false;
    if (r.text60.empty()) f[4] &= 0x3f;
    else if (r.text64 == "original") f[4] &= 0x7f;
    if (v < 43) f[5] |= 0x80;
    else if (!bits(5, 7, 1)) return false;
    if (v < 45) f[6] |= 2;
    else if (!bits(6, 1, 2)) return false;
    if (v >= 23 && (!bits(6, 3, 1) || !bits(8, 0, 1))) return false;
    if (!bits(12, 2, 3) || (v >= 46 && !bits(12, 5, 1)) ||
        (v >= 29 && !bits(12, 0, 2)) || (v >= 33 && !bits(13, 0, 1))) return false;

    r.word0c = in.Read32();
    r.build = std::bit_cast<float>(in.Read32());
    if (in.Read(&r.rating, 1) != 1 || in.Read(&r.value30, 8) != 8 || in.Read(&r.value38, 8) != 8) return false;
    if (legacy) r.rating = 5;
    if (!r.value30 && !(f[4] & 0x80)) f[4] &= 0xbf;
    if (v >= 48) {
        if (in.Read(&r.value40, 8) != 8) return false;
    } else if ((f[4] & 0x20) && !IsInstalled(r)) r.value40 = std::exchange(r.value30, 0);
    r.text48 = in.ReadString();
    r.text54 = in.ReadString();
    if (v >= 21) r.word10 = in.Read32();
    if (r.text64 == "base") {
        f[12] &= 0xfb;
        if (!r.text68.empty()) {
            r.text68.clear();
            r.word10 = 0;
        }
    }
    if (!IsInstalled(r)) f[12] |= 0x0c;
    if (v < 50) f[5] |= 1;
    else if (!bits(5, 0, 1)) return false;
    return !in.Failed();
}

}  // namespace Trainz
