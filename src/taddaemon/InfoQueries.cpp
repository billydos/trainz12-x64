#include "InfoQueries.h"
#include "Acs.h"
#include "AssetState.h"
#include "AssetStore.h"
#include "IndexTasks.h"
#include "Stream.h"
#include "../jet/core/Kernel_7c/JetLzss.h"

#include <jet/Config.h>
#include <windows.h>

#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdint>
#include <cstring>

namespace Trainz {
namespace {
using View = std::string_view;
using LocalAsset::Lower;
namespace fs = std::filesystem;
constexpr unsigned frameLimit = 64 * 1024 * 1024;
constexpr KUID invalid{-1, -1, 127};

// 5C2690 / 4B6E60: first match at the highest priority. TX;ENV alone has priority 1.
View Category(View tokens)
{
    static constexpr std::pair<View, View> names[] = {
        {"PST", "paintshedtemplate"}, {"BD", "building"}, {"SQ", "script"}, {"HT", "html"},
        {"PP", "people"}, {"CMP", "mesh"}, {"CY", "commodity"}, {"RD", "road"}, {"RT", "route"},
        {"RU", "rule"}, {"SC", "scenario"}, {"SS", "session"}, {"TP", "topology"}, {"TX", "texturenonenv"},
        {"TK", "track"}, {"TO", "trackobjects"}, {"VE", "vehicle"}, {"SD", "sound"}, {"FA", "fauna"},
        {"FL", "flora"}, {"DR", "driver"}, {"TR", "train"}, {"SY", "scenery"},
    };
    if (HasToken(tokens, "TX") && HasToken(tokens, "ENV")) return "textureenv";
    for (const auto& [key, name] : names)
        if (HasToken(tokens, key) && (key != "CMP" || HasToken(tokens, "MESH"))) return name;
    return "misc";
}

// 459370 / 4BF930: a cached +26:02, otherwise an unmodified builtin with only builtin dependencies.
std::optional<bool> BuiltinTree(const AssetIndex& index, const AssetRecord& root)
{
    std::unordered_set<const AssetRecord*> visited;
    std::vector<KUID> edges, pending;
    const auto* r = &root;
    for (;;) {
        if (!r) return false;
        if (r->flags[6] & 4) {
            if (!(r->flags[6] & 2)) return false;
        } else {
            if (!(r->flags[4] & 0x80) || !r->text68.empty() || !IsLocal(index, *r)) return false;
            if (visited.insert(r).second) {
                if (!index.dependencies || !index.dependencies->Forward(r->id, edges)) return std::nullopt;
                pending.insert(pending.end(), edges.begin(), edges.end());
            }
        }
        if (pending.empty()) return true;
        r = index.Find(ResolveSecondary(index, pending.back()));
        pending.pop_back();
    }
}

// 45B480 / 4BD240 / 4B7A70. Missing records still echo the requested KUID. Omitted
// strings are null, while selected empty AnsiStrings contain a terminating byte.
bool WriteInfo(const AssetIndex& index, KUID id, unsigned options, TStream& out)
{
    static const AssetRecord empty;
    const auto* hit = index.Find(id);
    const auto& r = hit ? *hit : empty;
    if (!hit) options = 0;
    const auto f = r.flags[4], g = r.flags[12];
    const bool state = options & 8, deps = options & 0x88;
    const auto missing = deps ? HasMissingDependencies(index, r) : false;
    if (!missing) return false;
    const auto faulty = state ? HasFaultyDependencies(index, r) : false;
    if (!faulty) return false;
    const auto builtin = deps ? BuiltinTree(index, r) : false;
    if (!builtin) return false;
    const uint8_t flags[] = {
        !state || PrimaryMatchesSecondary(index, r), state && IsObsolete(index, r), IsModified(r), IsInstalled(r),
        bool(f & 0x80), IsLocal(index, r), bool(f & 0x40), bool(f & 0x20),
        (options & 16) && IsArchived(index, r), !r.text5c.empty(), state && IsFaulty(index, r),
        state && HasWarnings(index, r), *missing, *faulty, *builtin,
        bool(g & 1), bool(g & 2), bool(g & 8), bool(g & 4), bool(g & 16), bool(g & 32),
    };
    const uint8_t attributes[] = {bool(f & 1), bool(f & 2), bool(f & 4)};
    const uint8_t found = hit != nullptr;
    const auto text = [&](unsigned bit, View value) { return out.WriteString(options & bit ? value : View{}); };
    return out.WriteKUID(id) == 4 && text(1, r.text54.empty() ? r.text50 : r.text54) && text(4, r.text70) &&
           text(4, r.text4c) && out.Write(flags, sizeof(flags)) == sizeof(flags) && out.Write32(hit ? id.author : 0) == 4 &&
           (options & 64 ? out.WriteString(IndexTasks::AuthorName(index, id.author)) : out.WriteString({})) &&
           text(4, r.text74) && out.Write32(r.word0c) == 4 && out.WriteString(options & 2 ? Category(r.text6c) : View{}) &&
           text(4, r.text6c) && out.Write(attributes, 3) == 3 && out.Write32(r.rating) == 4 &&
           out.Write32(std::bit_cast<unsigned>(r.build)) == 4 && out.Write(&r.value30, 8) == 8 &&
           out.Write(&r.value38, 8) == 8 && out.Write(&r.value40, 8) == 8 &&
           out.WriteKUID(options & 32 ? ResolveSecondary(index, r.linked) : invalid) == 4 &&
           out.Write(&found, 1) == 1 && !out.Failed() && out.Position() <= frameLimit;
}

bool WritePath(TStream& out, View base = {}, View path = "")
{
    return out.WriteString(base) && out.WriteString(path) && !out.Failed();
}

Acs::Tag Field(View body, View key)
{
    Acs::Tag field;
    while (!body.empty() && Acs::TakeTag(body, field)) if (field.name == key) return field;
    return {};
}

// 4BDD50: force bypasses fault checks and keeps the selected path even if compilation fails.
bool PathPair(InfoQueries& queries, const AssetStore& store, const AssetRecord* r, bool force, TStream& out)
{
    const auto& index = store.Index();
    if (!r || !(r->flags[5] & 1) || !IsLocal(index, *r)) return WritePath(out);
    if (!force && r->text64 != "base" && !HasToken(r->text6c, "RT") && !HasToken(r->text6c, "SC") &&
        !HasToken(r->text6c, "SS")) {
        if (IsFaulty(index, *r)) return WritePath(out);
        const auto faulty = HasFaultyDependencies(index, *r);
        if (!faulty) return false;
        if (*faulty) return WritePath(out);
        const auto missing = HasMissingDependencies(index, *r);
        if (!missing) return false;
        if (*missing) return WritePath(out);
    }
    const bool local = !r->text68.empty() && (r->text60.empty() || (r->flags[12] & 4));
    // 4A5490 checks the serving path, which need not be the config source used by RPC 20.
    if (!force) {
        IndexTree config;
        if (!local && !r->text68.empty()) {
            AssetRecord original;
            original.id = r->id;
            original.text64 = r->text64;
            original.text60 = r->text60;
            config = queries.ReadConfig(store, original);
        } else config = queries.ReadConfig(store, *r);
        const auto field = Field(config.data, "kuid");
        if ((field.type == 13 ? Acs::TagKUID(field.data) : Acs::TextKUID(Acs::TagText(field))) == invalid)
            return WritePath(out);
    }
    if (local) {
        if (!r->text68.starts_with("local\\")) return WritePath(out);
        return WritePath(out, "local", r->text68.substr(6) + "/");
    }
    return WritePath(out, r->text64, r->text60);
}

bool SafeName(View name)
{
    return !name.empty() && name.back() != '.' && name.back() != ' ' &&
           name.find_first_of("\\/:*?\"<>|") == name.npos && name.find('\0') == name.npos;
}

bool Mounted(View path) { return path.starts_with("tadinfo"); }

bool Open(Jet::File& file, const std::string& path)
{
    if (path.size() > 0x102 || (!Mounted(path) && (GetFileAttributesA(path.c_str()) &
        (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))) return false;
    return !file.Open(path.c_str(), Jet::File::READ, 0).code;
}

bool ReadFile(const std::string& path, std::string& data, unsigned limit)
{
    Jet::File file;
    if (!Open(file, path)) return false;
    const auto size = file.Size();
    if (size > limit) return false;
    data.resize(size);
    return !size || file.Read(data.data(), size, 1) == size;
}

// 446BF0 / 48EE70: a chump is preferred even when editable text is also present.
IndexTree Config(const std::string& dir)
{
    if (dir.empty()) return {};
    constexpr unsigned maxConfig = 16 * 1024 * 1024;
    std::string bytes;
    if (ReadFile(dir + "/config.chump", bytes, maxConfig)) {
        Jet::DynamicBuffer buffer(bytes.data(), static_cast<unsigned>(bytes.size()), true);
        TBuffer input(buffer);
        IndexTree tree;
        if (Acs::ReadTree(input, tree) && input.AtEnd() && Acs::Normalize(tree)) {
            tree.reserved = 0;
            return tree;
        }
    }
    std::string text;
    if (!ReadFile(dir + "/config.txt", text, maxConfig) || !LocalAsset::ParseText(text, bytes)) return {};
    return {1, 0, std::move(bytes)};
}

std::string AssetName(KUID id)
{
    if (id == invalid) return "NULLKUID";
    const std::string numbers = std::to_string(id.author) + " " + std::to_string(id.asset);
    return id.revision == (id.author < 0 ? 127 : 0) ? "kuid " + numbers : "kuid2 " + numbers + " " + std::to_string(id.revision);
}

// 4BA540: undersized images cost twice as much as oversized ones. Keep the first tie.
std::string ThumbnailImage(View body, unsigned size)
{
    View children = Field(body, "thumbnails").data;
    View best;
    int score = 100000;
    Acs::Tag child;
    while (!children.empty() && Acs::TakeTag(children, child)) {
        if (child.type) continue;
        const int width = Acs::TagWord(Field(child.data, "width"), 32);
        const int height = Acs::TagWord(Field(child.data, "height"), 32);
        // 4BA8E1–4BA8F0: 32-bit subtraction and doubling, then a signed comparison.
        const unsigned diff = unsigned(std::max(width, height)) - size;
        const int cost = int(diff) < 0 ? int(0u - 2 * diff) : int(diff);
        if (cost < score) { best = child.data; score = cost; }
    }
    return Lower(Acs::TagText(Field(best, "image")));
}

bool Thumbnail(const AssetStore& store, KUID id, const AssetRecord* r, const std::string& dir,
               View config, unsigned size, TStream& out)
{
    const auto reply = [&](View base, View path, View key, unsigned result) {
        return WritePath(out, base, path) && out.WriteString(key) && out.Write32(result) == 4 && !out.Failed();
    };
    const auto cached = "thumbnails/" + AssetName(id) + ".jpg";
    const bool haveCache = !(GetFileAttributesW((store.Root() / "cache" / cached).c_str()) &
                             (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
    if (!r || !IsInstalled(*r)) {
        if (haveCache) return reply("cache", cached, {}, 1);
        // 4B2464: a negative author is never queued for download.
        return reply({}, "", {}, r && id.author >= 0 ? UINT_MAX : 0);
    }
    const bool edit = !r->text5c.empty(), local = !edit && !r->text68.empty();
    const View base = edit || local ? View{} : View(r->text64);
    const auto& location = edit ? r->text5c : local ? r->text68 : r->text60;
    const std::string prefix = edit || local ? Lower(store.Root().parent_path().string()) + "/" +
        store.Root().filename().string() + "/" + location : location;
    std::string key, candidate;
    if (Acs::TagWord(Field(Field(config, "privileges").data, "is-payware-content"), 0)) key = AssetName(id);
    const auto exists = [&](const std::string& image) {
        if (dir.empty() || image.empty()) return false;
        const auto file = dir + "/" + image;
        View rest(image);
        while (!rest.empty()) {
            const auto sep = rest.find_first_of("/\\");
            if (!SafeName(rest.substr(0, sep))) return false;
            if (sep == rest.npos) break;
            rest.remove_prefix(sep + 1);
            if (rest.empty()) return false;
        }
        fs::path checked;
        if (!Mounted(dir) && !store.PrivatePath(file, checked)) return false;
        candidate = prefix + "/" + image;
        Jet::File input;
        return Open(input, file) || (image.ends_with(".texture") && Open(input, file + ".txt"));
    };
    const auto found = [&] {
        if (!edit && !local) return reply(base, candidate, key.empty() ? View{} : View(key), 1);
        auto path = candidate.substr(prefix.size() - location.size());
        const auto sep = path.find('\\');
        if (sep == path.npos) return false;
        std::replace(path.begin(), path.end(), '/', '\\');
        return reply(View(path).substr(0, sep), View(path).substr(sep + 1), key.empty() ? View{} : View(key), 1);
    };
    if (const auto image = ThumbnailImage(config, size); !image.empty() && exists(image)) return found();
    if (r->build * 100.0 < 291) {
        for (auto field : {"icon-texture", "face-texture"}) {
            const auto image = Lower(Acs::TagText(Field(config, field)));
            if (!image.empty()) return exists(image) ? found() : reply(base, candidate, key.empty() ? View{} : View(key), 0);
        }
        auto stem = Lower(Acs::TagText(Field(config, "asset-filename")));
        if (stem.empty()) stem = location.substr(location.find_last_of("/\\") + 1);
        if (exists(stem + "_art/" + stem + (size > 128 ? "_art_512.texture" : "_art_icon.texture")) ||
            exists(stem + ".texture")) return found();
    }
    return haveCache ? reply("cache", cached, {}, 1) : reply(base, candidate, {}, 0);
}

// 483560 / 483880 / 483900: only asset file types, not arbitrary package-directory contents.
bool PackageFile(View name)
{
    constexpr View extensions = "txt;bmp;tga;chump;pm;im;kin;wav;jpg;jpeg;gnd;ref;tso;obs;trk;texture;bmk;dat;gs;gse;"
                                "html;htm;evt;lm;mp3;lst;pfx;tfx;avi;wmv;lyr;trc;srt;rlr";
    const auto dot = name.rfind('.');
    return dot != name.npos && HasToken(extensions, name.substr(dot + 1));
}

size_t BeginTag(std::string& bytes, View name, uint8_t type)
{
    const auto start = bytes.size();
    bytes.append(4, 0);
    bytes += char(name.size() + 1);
    bytes += name;
    bytes += '\0';
    bytes += char(type);
    return start;
}

// 487C10 / 486B20: recursively append named children in Jet enumeration order. The
// uncompressed length precedes a level-9 Jet block only for LZSS packages.
bool Files(const AssetStore& store, const std::string& dir, unsigned options, std::string& bytes, unsigned depth)
{
    if (depth > 64 || dir.size() + 2 > 0x102) return false;
    Jet::File::Find find;
    if (Mounted(dir)) {
        const auto sep = dir.find(':');
        const auto pattern = dir.substr(sep + 1) + "/*";
        if (!find.Open(pattern.c_str(), Jet::PString(dir.substr(0, sep).c_str()))) return false;
    } else if (!find.Open((dir + "/*").c_str())) return false;
    do {
        const auto name = Lower(find.name);
        if (name == "." || name == ".." || name == "thumbs.db" || name == "pspbrwse.jbf" || name == ".ds_store" ||
            name.ends_with(".imw") || name.ends_with(".gmw") || (!depth && (name == "config.txt" || name == "config.chump"))) continue;
        if (name.empty() || name.size() > 254 || name.find_first_of(" .~") == 0 || !SafeName(name) ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-&,+'._$ ()~") != name.npos) return false;
        const auto path = dir + "/" + name;
        fs::path checked;
        if (!Mounted(dir) && !store.PrivatePath(path, checked)) return false;
        const bool folder = find.IsDir();
        if (!folder && !PackageFile(name)) return false;
        if (!folder && (options & 2) && name.ends_with(".texture")) {
            Jet::File companion;
            if (Open(companion, path + ".txt")) continue;
        }
        const auto start = BeginTag(bytes, name, folder ? 0 : 4);
        if (bytes.size() > frameLimit - 16) return false;
        if (folder) {
            if (!Files(store, path, options, bytes, depth + 1)) return false;
        } else {
            Jet::File file;
            if (!Open(file, path)) return false;
            const unsigned size = file.Size();
            const auto offset = bytes.size();
            if (size > frameLimit - 16 - offset) return false;
            bytes.resize(offset + size);
            if (size && file.Read(bytes.data() + offset, size, 1) != size) return false;
            if (options & 1) {
                auto packed = size ? Jet::JetLzss::Compress(reinterpret_cast<const uint8_t*>(bytes.data() + offset), size, 9)
                                   : std::vector<uint8_t>{};
                // 4873C1 gives the codec only size + 1 bytes. An expanding block is stored.
                if (packed.size() > size + 1) {
                    bytes.insert(offset, 1, '\0');
                    bytes.insert(offset, reinterpret_cast<const char*>(&size), 4);
                } else {
                    bytes.resize(offset);
                    bytes.append(reinterpret_cast<const char*>(&size), 4);
                    if (size) bytes.append(reinterpret_cast<const char*>(packed.data()), packed.size());
                }
                if (bytes.size() > frameLimit - 16) return false;
            }
        }
        Acs::FinishTag(bytes, start);
    } while (find.Next());
    return true;
}

// 493B0E reads trainz-build from the package config, with a zero fallback, not from TDX.
float PackageBuild(Acs::Tag tag)
{
    if (tag.type == 2 && tag.data.size() == sizeof(float)) {
        float value;
        std::memcpy(&value, tag.data.data(), sizeof(value));
        return value;
    }
    if (tag.type == 1) return static_cast<float>(static_cast<int>(Acs::TagWord(tag, 0)));
    if (tag.type != 3) return 0;
    const auto text = tag.data.substr(0, tag.data.find('\0'));
    float value;
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value);
    return parsed.ec == std::errc{} && parsed.ptr == end ? value : 0;
}

bool Package(const AssetStore& store, const std::string& dir, unsigned options, TStream& out)
{
    // 493140: the compression tag survives even a failed open, not the config or files.
    const Acs::Tag compression{"compression", options & 1 ? View("LZSS\0", 5) : View{}, 3};
    auto tree = Config(dir);
    if (!tree.data.empty()) {
        if (PackageBuild(Field(tree.data, "trainz-build")) < 2.5f && Field(tree.data, "asset-filename").name.empty()) {
            const auto end = dir.find_last_not_of("/\\");
            const auto start = dir.find_last_of("/\\:", end) + 1;
            const auto leaf = dir.substr(start, end - start + 1) + '\0';
            if (!Acs::SetTag(tree.data, {"asset-filename", leaf, 3})) return false;
        }
        if (!Acs::SetTag(tree.data, compression)) return false;
        const auto start = BeginTag(tree.data, "files", 0);
        if (Files(store, dir, options, tree.data, 0)) {
            Acs::FinishTag(tree.data, start);
            return Acs::WriteTree(out, tree);
        }
    }
    tree.data.clear();
    return Acs::SetTag(tree.data, compression) && Acs::WriteTree(out, tree);
}
} // namespace

InfoQueries::~InfoQueries()
{
    for (const auto& item : mounts) Jet::File::Subst(Jet::PString(item.second.c_str()), nullptr, false);
}

std::string InfoQueries::Directory(const AssetStore& store, const AssetRecord& r)
{
    if (!r.text68.empty() || (r.text60.empty() && r.text64 != "data") || r.text64 == "original")
        return store.Directory(r.id).string();
    if (r.text60.find_first_of(":*?") != r.text60.npos || r.text60.find("..") != r.text60.npos) return {};
    const auto name = Mount(store, r.text64);
    return name.empty() ? std::string{} : name + ":" + r.text60;
}

std::string InfoQueries::Mount(const AssetStore& store, const std::string& package)
{
    if (package != "base" && package != "data" &&
        !(package.starts_with("builtin\\") && SafeName(View(package).substr(8)))) return {};
    const auto path = store.GameRoot() / (package + ".ja");
    const auto archive = path.string();
    auto it = mounts.find(archive);
    if (it == mounts.end()) {
        if ((GetFileAttributesW(path.parent_path().c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) ||
            (GetFileAttributesW(path.c_str()) & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
            archive.size() > 0x102 || !Jet::PString::Cache()) return {};
        const auto name = "tadinfo" + std::to_string(reinterpret_cast<uintptr_t>(this)) + "_" + std::to_string(mounts.size());
        it = mounts.emplace(archive, name).first;
        Jet::File::Subst(Jet::PString(name.c_str()), archive.c_str(), false);
    }
    return it->second;
}

bool InfoQueries::CheckOriginal(const AssetStore& store, const AssetRecord& row)
{
    // The local override and the open draft are not substitutes for the mounted source.
    AssetRecord original;
    original.id = row.id;
    original.text64 = row.text64;
    original.text60 = row.text60;
    const auto config = ReadConfig(store, original);
    const auto id = Field(config.data, "kuid");
    return (id.type == 13 ? Acs::TagKUID(id.data) : Acs::TextKUID(Acs::TagText(id))) == row.id;
}

bool InfoQueries::CheckArchive(const AssetStore& store, const std::string& package, std::span<const KUID> registered)
{
    try {
        const auto path = store.GameRoot() / (package + ".ja");
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
            const auto error = GetLastError();
            return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND; // Optional mount; rows checked separately.
        }
        const auto name = Mount(store, package);
        if (name.empty()) return false;
        const Jet::PString mount(name.c_str());
        Jet::File::Find folders;
        if (!folders.Open("*", mount)) return false;
        std::unordered_set<View> known;
        for (auto id : registered) {
            const auto* row = store.Index().Find(id);
            if (row && row->text64 == package) known.insert(row->text60);
        }
        // 453240 -> 452EE0: two directory levels. Leave unindexed members pending, never invent a row.
        do {
            if (!folders.IsDir()) continue;
            const auto folder = Lower(folders.name);
            if (!SafeName(folder) || folder.size() + 2 > 0x102) return false;
            Jet::File::Find entries;
            if (!entries.Open((folder + "/*").c_str(), mount)) return false;
            do {
                if (entries.IsDir() && !known.contains(folder + "\\" + Lower(entries.name))) return false;
            } while (entries.Next());
        } while (folders.Next());
        return true;
    } catch (const Jet::FileEx&) {
        return false;
    } catch (const fs::filesystem_error&) {
        return false;
    }
}

// 4BF5A0 resolves the path; 4D1680 succeeds only if Jet can open a nonempty file.
bool InfoQueries::Resource(const AssetStore& store, View url, std::string& path, std::string& base)
{
    AssetRecord data{};
    const AssetRecord* row;
    if (url.starts_with("data/")) {
        data.text64 = "data";
        row = &data;
        url.remove_prefix(5);
    } else if (url.starts_with("asset/")) {
        url.remove_prefix(6);
        const auto sep = url.find('/');
        if (sep == url.npos) return false;
        const auto id = Acs::TextKUID(url.substr(0, sep));
        if (id == invalid) return false;
        row = store.Index().Find(id);
        if (!row || !IsInstalled(*row)) return false;
        url.remove_prefix(sep + 1);
    } else return false;
    if (url.empty() || url.size() > 254) return false;
    for (auto rest = url;;) {
        const auto sep = rest.find('/');
        if (!SafeName(rest.substr(0, sep))) return false;
        if (sep == rest.npos) break;
        rest.remove_prefix(sep + 1);
    }
    try {
        const auto dir = Directory(store, *row);
        if (dir.empty() || dir.size() + url.size() + 1 > 0x102) return false;
        std::string file = dir;
        if (file.back() != ':') file += '/';
        file += url;
        fs::path checked;
        if (!Mounted(dir) && !store.PrivatePath(file, checked)) return false;
        Jet::File handle;
        if (!Open(handle, file) || !handle.Size()) return false;
        if (!Mounted(dir)) {
            // A private edit may be the only copy, or take precedence over an original.
            const auto relative = fs::path(dir).lexically_relative(store.Root()).string();
            const auto sep = relative.find('\\');
            if (sep == relative.npos) return false;
            base.assign(relative, 0, sep);
            path.assign(relative, sep + 1);
        } else {
            base = row->text64;
            path = row->text60;
        }
        if (!path.empty()) path += '/';
        path += url;
        return true;
    } catch (const Jet::FileEx&) {
        return false;
    } catch (const fs::filesystem_error&) {
        return false;
    }
}

IndexTree InfoQueries::ReadConfig(const AssetStore& store, const AssetRecord& r)
{
    try {
        // 446BF0 prefers the installed original over an open edit. Resource URLs can use the edit.
        if (r.text68.empty() && r.text64 == "original" && !r.text60.empty()) {
            const auto installed = InstalledPackageDirectory(store.Root(), r.id);
            if (installed.empty() || (installed.parent_path().filename() / installed.filename()).string() != r.text60)
                return {};
            fs::path path;
            if (!store.PrivatePath("original\\" + r.text60, path)) return {};
            return Config(path.string());
        }
        return IsInstalled(r) ? Config(Directory(store, r)) : IndexTree{};
    } catch (const Jet::FileEx&) {
        return {};
    } catch (const fs::filesystem_error&) {
        return {};
    }
}

bool InfoQueries::Dispatch(unsigned cmd, unsigned, AssetStore& store, TStream& input, TStream& output)
{
    const auto& index = store.Index();
    if (input.Failed()) return false;
    if (cmd == 70) { // 45CD60: unlike 21, options precede the count. No reply count.
        const unsigned options = input.Read32(), count = input.Read32();
        if (input.Failed() || count > frameLimit / 109 || input.Size() - input.Position() != count * 8) return false;
        for (unsigned i = 0; i < count; ++i) {
            const auto id = input.ReadKUID();
            if (input.Failed() || !WriteInfo(index, id, options, output)) return false;
        }
        return input.AtEnd() && !output.Failed();
    }
    const auto id = input.ReadKUID();
    const unsigned options = cmd == 21 || cmd == 29 || cmd == 48 ? input.Read32() : 0;
    uint8_t force = 0;
    if (cmd == 23 && input.Read(&force, 1) != 1) return false;
    if (!input.AtEnd() || input.Failed()) return false;
    if (cmd == 21) return WriteInfo(index, id, options, output);
    const auto* r = index.Find(id);
    if (cmd == 20 || cmd == 28) {
        if (cmd == 28 && r && !r->text48.empty()) return output.WriteString(r->text48);
        const auto tree = r ? ReadConfig(store, *r) : IndexTree{};
        if (cmd == 20) return Acs::WriteTree(output, tree);
        // 48F4D3 excludes negative authors before the description request.
        if (r && id.author >= 0 && !IsInstalled(*r)) return output.WriteString("<< Downloading description... >>");
        return output.WriteString(Acs::TagText(Field(tree.data, "description")));
    }
    if (cmd != 23 && cmd != 29 && cmd != 48) return false;
    try {
        if (cmd == 23) return PathPair(*this, store, r, force != 0, output);
        if (cmd == 48) {
            const bool available = r && IsLocal(index, *r) && r->text5c.empty();
            return Package(store, available ? Directory(store, *r) : std::string{}, options, output);
        }
        if (r && !r->text5c.empty()) {
            fs::path edit;
            if (!r->text5c.starts_with("editing\\") || !store.PrivatePath(r->text5c, edit)) return false;
            return Thumbnail(store, id, r, edit.string(), ReadConfig(store, *r).data, options, output);
        }
        const auto dir = r && IsInstalled(*r) ? Directory(store, *r) : std::string{};
        return Thumbnail(store, id, r, dir, Config(dir).data, options, output);
    } catch (const Jet::FileEx&) {
        return false;
    } catch (const fs::filesystem_error&) {
        return false;
    }
}

} // namespace Trainz
