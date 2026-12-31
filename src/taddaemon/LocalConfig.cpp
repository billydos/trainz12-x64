#include "LocalConfig.h"
#include "Acs.h"

#include <windows.h>
#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <string_view>

namespace Trainz {
namespace {
using View = std::string_view;
using Path = std::filesystem::path;
using Acs::Tag;
constexpr KUID invalid{-1, -1, 127};
constexpr size_t maxSize = 16 * 1024 * 1024;
constexpr unsigned maxDepth = 64;
} // namespace

namespace LocalAsset {

std::string Lower(View s)
{
    std::string result(s);
    for (char& c : result) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return result;
}

bool ReadFileBytes(const Path& path, std::string& data)
{
    if (GetFileAttributesW(path.c_str()) & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = file.tellg();
    if (size <= 0 || size > static_cast<std::streamoff>(maxSize)) return false;
    data.resize(static_cast<size_t>(size));
    return bool(file.seekg(0).read(data.data(), static_cast<std::streamsize>(size)));
}

} // namespace LocalAsset

namespace {
using LocalAsset::Lower;
using LocalAsset::ReadFileBytes;

unsigned Word(View data)
{
    unsigned n;
    std::memcpy(&n, data.data(), 4);
    return n;
}

void Put(std::string& data, unsigned n)
{
    data.append(reinterpret_cast<const char*>(&n), 4);
}

template<class T>
bool Number(View s, T& value)
{
    if (s.empty()) return false;
    auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    return error == std::errc{} && end == s.data() + s.size();
}

// Config files use the strict angle-bracket form, not the settings reader's decimal prefix.
KUID ParseID(View s)
{
    if (s.size() < 10 || !s.ends_with('>')) return invalid;
    const bool extended = Lower(s.substr(0, 7)) == "<kuid2:";
    if (!extended && Lower(s.substr(0, 6)) != "<kuid:") return invalid;
    s.remove_prefix(extended ? 7 : 6);
    s.remove_suffix(1);
    KUID id{};
    const auto part = [&](int& v) {
        const auto n = s.find(':');
        if (n == s.npos || !Number(s.substr(0, n), v)) return false;
        s.remove_prefix(n + 1);
        return true;
    };
    if (!part(id.author) || id.author < -0x1000000 || id.author >= 0x1000000) return invalid;
    if (extended) {
        if (!part(id.asset) || !Number(s, id.revision) || unsigned(id.revision) > 127) return invalid;
    } else {
        if (!Number(s, id.asset)) return invalid;
        id.revision = id.author < 0 ? 127 : 0;
    }
    return id;
}

// Asset config.txt is the daemon's tag/value grammar, not Jet ConfigParser's versioned
// SCFG assignments. Emit the same ACS tags as installed assets for a single validation path.
struct TextReader {
    View in;
    std::string& out;
    bool listing;

    void Space()
    {
        for (;;) {
            in.remove_prefix(std::min(in.size(), in.find_first_not_of(" \t\r\n")));
            if (!in.starts_with("//") && !in.starts_with(';') && !in.starts_with('#')) return;
            in.remove_prefix(std::min(in.size(), in.find_first_of("\r\n")));
        }
    }

    View Token()
    {
        const auto token = in.substr(0, in.find_first_of(listing ? " \t\r\n{},\"" : " \t\r\n{},\";"));
        in.remove_prefix(token.size());
        return token;
    }

    bool Value(unsigned depth)
    {
        if (in.starts_with('{')) {
            in.remove_prefix(1);
            out += '\0';
            return Body(depth + 1);
        }
        if (in.starts_with('"')) {
            in.remove_prefix(1);
            out += '\3';
            while (!in.empty()) {
                char c = in.front();
                in.remove_prefix(1);
                if (c == '"') { out += '\0'; return true; }
                // A final backslash can itself be the bound key, as in DriverControls.
                if (c == '\\' && (in.starts_with('\\') || (in.starts_with('"') &&
                    in.size() > 1 && in[1] != '\r' && in[1] != '\n'))) {
                    c = in.front();
                    in.remove_prefix(1);
                }
                out += c;
            }
            return false;
        }
        View token = Token();
        if (token.empty()) return false;
        if (token.starts_with('<')) {
            const auto id = ParseID(token);
            if (id == invalid && Lower(token) != "<null>") return false;
            out += char(13);
            Put(out, (unsigned(id.author) & 0x1ffffff) | (unsigned(id.revision) << 25));
            Put(out, id.asset);
            return true;
        }
        const auto start = out.size();
        out += '\1';
        for (;;) {
            int integer;
            float real;
            if (out[start] == 1 && Number(token, integer)) Put(out, integer);
            else if (Number(token, real) && std::isfinite(real)) {
                if (out[start] == 1) {
                    out[start] = 2;
                    for (size_t i = start + 1; i < out.size(); i += 4) {
                        const float f = float(std::bit_cast<int>(Word(View(out).substr(i))));
                        std::memcpy(out.data() + i, &f, 4);
                    }
                }
                Put(out, std::bit_cast<unsigned>(real));
            } else {
                if (out.size() != start + 1 || token.empty()) return false;
                out[start] = 3;
                out.append(token);
                out += '\0';
                return true;
            }
            Space();
            if (!in.starts_with(',')) return true;
            in.remove_prefix(1);
            Space();
            token = Token();
        }
    }

    bool Body(unsigned depth)
    {
        if (depth > maxDepth) return false;
        for (;;) {
            Space();
            if (in.empty()) return !depth;
            if (in.starts_with('}')) { in.remove_prefix(1); return depth != 0; }
            const auto name = Token();
            if (name.empty() || name.size() > 254 || out.size() > maxSize) return false;
            const auto start = out.size();
            Put(out, 0);
            out += char(name.size() + 1);
            out += Lower(name);
            out += '\0';
            const auto before = in;
            Space();
            // A bare key ends at the line break, unless its container opens on the next line.
            if (!in.starts_with('{') && (in.empty() || in.starts_with('}') ||
                before.substr(0, before.size() - in.size()).find_first_of("\r\n") != View::npos))
                out += '\5';
            else if (!Value(depth)) return false;
            Acs::FinishTag(out, start);
        }
    }
};

bool ParseBody(View text, std::string& bytes, std::string* error, bool listing)
{
    const auto start = bytes.size();
    TextReader reader{text, bytes, listing};
    if (reader.in.starts_with("\xef\xbb\xbf")) reader.in.remove_prefix(3);
    if (text.size() > maxSize || text.find('\0') != text.npos) {
        if (error) *error = "Cannot read config.txt";
        bytes.clear();
        return false;
    }
    if (reader.Body(0) && bytes.size() > start && bytes.size() <= maxSize) return true;
    if (error) *error = "Invalid config.txt near line " + std::to_string(1 + std::count(text.cbegin(),
        text.cend() - reader.in.size(), '\n'));
    bytes.clear();
    return false;
}

bool Compile(const Path& directory, std::string& bytes, std::string* error)
{
    std::string text;
    if (!ReadFileBytes(directory / "config.txt", text)) {
        if (error) *error = "Cannot read config.txt";
        return false;
    }
    bytes.assign("ACS$", 4);
    Put(bytes, 1);
    Put(bytes, 0);
    Put(bytes, 0);
    if (!ParseBody(text, bytes, error, false)) return false;
    Acs::FinishTag(bytes, 12);
    return true;
}

bool Chump(const Path& directory, std::string& bytes)
{
    if (!ReadFileBytes(directory / "config.chump", bytes) || bytes.size() <= 16 || !bytes.starts_with("ACS$")) return false;
    View data(bytes);
    return Word(data.substr(4)) <= 1 && Word(data.substr(12)) == data.size() - 16;
}

bool Next(View& body, Tag& t)
{
    if (!Acs::TakeTag(body, t) || t.name.empty() || t.name.find('\0') != View::npos) return false;
    switch (t.type) {
    case 0: return true;
    case 1: case 2: return !t.data.empty() && t.data.size() % 4 == 0;
    case 3: return t.data.empty() || t.data.find('\0') == t.data.size() - 1;
    case 4: return true; // Binary values include inline JPEG thumbnails.
    case 5: return t.data.empty();
    case 13: return t.data.size() == 8;
    default: return false;
    }
}

std::string StringValue(Tag t, unsigned version)
{
    if (t.data.empty()) return {};
    if (t.type != 3 || version) return Acs::TagText(t);
    std::string converted;
    if (!Acs::AppendText(converted, t.data, version)) return {};
    converted.pop_back();
    return converted;
}

bool Export(View body, unsigned version, std::string& text, unsigned depth)
{
    if (depth > maxDepth) return false;
    while (!body.empty()) {
        Tag t;
        if (!Next(body, t) || text.size() > maxSize) return false;
        // Binary names are length-prefixed. Text delimiters and embedded blobs cannot round-trip.
        if (t.type == 4 || t.name.find_first_of(" \t\r\n{},\";") != View::npos) return false;
        text.append(depth, '\t').append(t.name);
        if (!t.type) {
            text += "\r\n";
            text.append(depth, '\t') += "{\r\n";
            if (!Export(t.data, version, text, depth + 1)) return false;
            text.append(depth, '\t') += '}';
        } else if (t.type == 3) {
            text += " \"";
            for (char c : StringValue(t, version)) {
                if (c == '"' || c == '\\') text += '\\';
                text += c;
            }
            text += '"';
        } else if (t.type == 2) {
            text += ' ';
            for (View rest = t.data; !rest.empty(); rest.remove_prefix(4)) {
                const float f = std::bit_cast<float>(Word(rest));
                if (!std::isfinite(f)) return false;
                char buf[64];
                auto end = std::to_chars(buf, buf + sizeof(buf), f).ptr;
                const View number(buf, size_t(end - buf));
                text += number;
                if (number.find_first_of(".eE") == View::npos) text += ".0";
                if (rest.size() > 4) text += ',';
            }
        } else if (t.type != 5) {
            text += ' ';
            text += Acs::TagText(t);
        }
        text += "\r\n";
    }
    return text.size() <= maxSize;
}

bool LocalFile(const Path& directory, View name)
{
    if (name.empty() || name.find(':') != View::npos) return false;
    auto path = directory;
    for (;;) {
        const auto end = name.find_first_of("/\\");
        const auto part = name.substr(0, end);
        if (part.empty() || part.ends_with('.') || part.ends_with(' ')) return false;
        path /= std::u8string_view(reinterpret_cast<const char8_t*>(part.data()), part.size());
        const DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        if (end == name.npos) return !(attributes & FILE_ATTRIBUTE_DIRECTORY);
        if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
        name.remove_prefix(end + 1);
    }
}

struct Metadata {
    const Path& directory;
    LocalConfig& result;
    unsigned version;
    std::map<std::string, std::string, std::less<>> fields;
    bool meshTable = false, thumbnails = false, incompleteThumbnail = false, missingMesh = false;
    bool hasID = false;

    View Get(View key) const
    {
        const auto it = fields.find(key);
        return it == fields.end() ? View{} : View(it->second);
    }

    // 5558BD..555C81: check the extension and the resource source before loading.
    void CheckFile(View key, const std::string& name, bool external)
    {
        const auto dot = name.find_last_of('.');
        const auto ext = dot == name.npos ? std::string{} : Lower(View(name).substr(dot + 1));
        if ((key == "mesh" && !HasToken("im;lm;pm;srt", ext)) ||
            (key == "image" && !HasToken("bmp;tga;jpg;texture", ext)) || (key == "animation" && ext != "kin")) {
            result.errors.push_back("Invalid " + std::string(key) + " extension: " + name);
        } else if (!external && !LocalFile(directory, name) &&
                   !((ext == "texture" || ext == "lm") && LocalFile(directory, name + ".txt"))) {
            result.errors.push_back("File not found: " + name);
        }
    }

    bool Scan(View body, View parent, unsigned depth, View group = {})
    {
        if (depth > maxDepth) return false;
        std::string mesh, animation;
        bool external = false;
        bool image = false, width = false, height = false;
        while (!body.empty()) {
            Tag t;
            if (!Next(body, t)) return false;
            if (t.type == 4 || t.type == 5) continue;
            auto key = Lower(t.name);
            if (!depth && HasToken("mesh-table;thumbnails;kuid-table;script-include-table", key) && t.type)
                result.errors.push_back("Expected a container: " + key);
            if (!t.type) {
                if (!depth && key == "mesh-table") meshTable = !t.data.empty();
                if (!depth && key == "script-include-table") result.hasScriptIncludes = !t.data.empty();
                if (!depth && key == "thumbnails") thumbnails = !t.data.empty();
                if (!Scan(t.data, parent == "obsolete-table" ? parent : View(key), depth + 1, parent)) return false;
                continue;
            }
            const bool own = !depth && key == "kuid";
            const bool linked = !depth && key == "map-kuid";
            const bool reference = own || linked || t.type == 13 || parent == "kuid-table" ||
                                   parent == "script-include-table" || key == "mesh-asset";
            if (reference) {
                // Legacy integer asset numbers are in the -1 namespace (e.g. original/hash-A6).
                const auto id = t.type == 13 ? Acs::TagKUID(t.data)
                              : t.type == 1 && t.data.size() == 4 ? KUID{-1, int(Word(t.data)), 127}
                              : ParseID(Acs::TagText(t));
                if (own) {
                    if (hasID) return false;
                    hasID = true;
                    result.record.id = id;
                } else if (parent != "obsolete-table") {
                    if (linked) result.record.linked = id;
                    if (key == "mesh-asset" && id != invalid) external = true;
                    if (id != invalid) result.dependencies.push_back(id);
                    else if (t.type == 13) result.warnings.push_back("Null KUID: " + key);
                    else result.errors.push_back("Invalid KUID: " + key);
                }
            } else if (group == "thumbnails") {
                if (key == "image" && t.type == 3) {
                    image = true;
                    CheckFile(key, StringValue(t, version), false);
                } else if (key == "width" || key == "height") {
                    int pixels;
                    if (!Number(Acs::TagText(t), pixels)) result.errors.push_back("Invalid thumbnail " + key);
                    if (key == "width") width = true;
                    else height = true;
                }
            } else if (!depth) {
                if (!fields.try_emplace(key, StringValue(t, version)).second && key == "kind")
                    result.errors.emplace_back("Duplicate kind");
            } else if (key == "mesh" && t.type == 3) mesh = StringValue(t, version);
            else if ((key == "anim" || key == "animation") && t.type == 3) animation = StringValue(t, version);
            else if (t.type == 3 && (parent == "textures" || HasToken("image;diffuse-texture;normal-texture", key)))
                CheckFile("image", StringValue(t, version), false);
            else if (parent == "sound" && t.type == 3) CheckFile("sound", StringValue(t, version), false);
        }
        if (group == "thumbnails" && !(image && width && height)) incompleteThumbnail = true;
        if (group == "mesh-table" && mesh.empty()) missingMesh = true;
        if (!mesh.empty()) CheckFile("mesh", mesh, external);
        if (!animation.empty()) CheckFile("animation", animation, external);
        return true;
    }

    std::string List(View name) const
    {
        if (fields.contains(name)) return std::string(Get(name));
        std::string list;
        for (unsigned i = 0;; ++i) {
            auto value = Get(std::string(name) + "-" + std::to_string(i));
            if (value.empty()) break;
            if (name == "category-era") {
                if (value.ends_with('s') || value.ends_with('S')) value.remove_suffix(1);
                if ((value.size() != 2 && value.size() != 4) || value.find_first_not_of("0123456789") != View::npos) continue;
            }
            if (!list.empty()) list += ';';
            list += value;
        }
        return list;
    }

    // 4471B0: category-class refines kind; the search list is not the raw class code.
    std::string Categories(View kind) const
    {
        static constexpr std::pair<View, View> kinds[] = {
            {"fixedtrack","FIXD;SWT"}, {"spline","SPLN;BRG"}, {"asset-group","AGRP"}, {"groundbrush","BRSH"},
            {"groundtexture","TX;ENV;GRND"}, {"map","RT"}, {"industry","BD;IND;ACTV;FIXD"}, {"profile","SS"},
            {"tutorial","SS;TUT"}, {"mospeedboard","TO;?WS"}, {"mosignal","TO;?WA"}, {"mojunction","TO;?WX"},
            {"mocrossing","FIXD;CROS"}, {"buildable","BD;BDB;FIXD"}, {"turntable","FIXD;TURN"}, {"consist","CN"},
            {"water2","?EW"}, {"environment","?ENV"}, {"engine","TR;CMP;ESPC"}, {"steam-engine","TR;CMP;ESPC"},
            {"bogey","TR;CMP;BOGY"}, {"interior","TR;CMP;INTR"}, {"pantograph","TR;CMP;PANT"},
            {"hornsound","TR;CMP;HORN;SD"}, {"enginesound","TR;CMP;ESND;SD"}, {"soundset","SNDS"},
            {"region","REGN"}, {"activity","SC"}, {"behavior","RU;GEN"}, {"behavior-template","RLTM"},
            {"drivercharacter","DR"}, {"drivercommand","SQ;GEN"}, {"library","SLIB"}, {"tni-render-plugin","SLIB"},
            {"servlet","SVLT"}, {"gameplaymenu","GMNU"}, {"gameplaymenu-mobile","GMNM"}, {"product","PROD"},
            {"product-category","PRDC"}, {"html-asset","HT"}, {"mesh","CMP;MESH"}, {"texture","CMP;TX"},
            {"texture-group","CMP;TX"}, {"tracksound","CMP;TSND;SD"}, {"achievement-group","ACHG"},
            {"achievement-category","ACHC"}, {"controlset","CS"}
        };
        const View c = Get("category-class");
        std::string value;
        if (kind == "traincar") {
            value = "TR;TV";
            if (HasToken("AA;AC;AD", c)) value += ";LOC;ELEC";
            else if (HasToken("AH;AL", c)) value += ";LOC;DIES";
            else if (HasToken("AS;AT", c)) value += ";LOC;STEM";
            else if (HasToken("AE;AG;AM", c)) value += ";LOC;OTHR";
            else if (HasToken("PA;PC;PD;PO", c)) value += ";PAX;SEAT";
            else if (c == "PM") value += ";PAX;MAIL";
            else if (c.starts_with('P')) value += ";PAX;OTHR";
            else if (c.starts_with("XF")) value += ";FRT;FLAT";
            else if (c.starts_with("XT")) value += ";FRT;TANK";
            else if (c.starts_with("XA")) value += ";FRT;RACK";
            else if (c.starts_with("XG") || c.starts_with("XH")) value += ";FRT;HOPP";
            else if (c.starts_with("XB") || c.starts_with("XR") || c.starts_with("XV")) value += ";FRT;REEF";
            else if (c.starts_with("XL")) value += ";FRT;ANTX";
            else if (c.starts_with('X')) value += ";FRT;OTHR";
            value += Get("tender") == "1" ? ";TEND" : Get("engine") == "1" ? ";LOCO" : ";ROLL";
        } else if (kind == "scenery") {
            if (fields.contains("trackside")) value = "TO";
            else if (c == "BH") value = "BD;RES;SY;SCEN";
            else if (c == "BC") value = "BD;COM;SY;SCEN";
            else if (c == "OH") value = "PP;SY;SCEN";
            else if (c == "OA") value = "FA;SY;SCEN";
            else if (HasToken("FC;FF;FO;FS;FT", c)) value = "FL;SCEN;SY";
            else value = "SY;SCEN";
        } else if (kind == "track" || kind == "bridge") {
            const auto type = Lower(Get("type"));
            const bool rail = Get("istrack") == "1" || type == "rails" || type == "track";
            if (kind == "bridge") value = rail ? "TK;BRG" : "SPLN;BRG";
            else if (rail) value = c == "TR" ? "TK;RLS" : "TK";
            else if (c == "SS") value = "SY;PWL;SPLN";
            else if (c == "SF") value = "SY;FNC;SPLN";
            else if (c == "SR") value = "RD;SPLN";
            else if (c == "SV") value = "FL;SPLN";
            else if (c == "SP") value = "SY;SPLN";
            else value = "SPLN";
        } else if (kind == "product" && HasToken("IC;IP;IB;IL", c)) {
            value = c == "IC" ? "CY;CON;PROD" : c == "IP" ? "CY;PAX;PROD" : c == "IB" ? "CY;BKL;PROD" : "CY;LIQ;PROD";
        } else if (kind == "texture" && HasToken("JC;JI;JO;JP", c)) value = "TX;NEV;CMP";
        else for (auto [key, list] : kinds) if (key == kind) { value = list; break; }
        if (value.empty() && !kind.empty() &&
            !HasToken("obsolete-track;chunky-track;mesh-reducing-track;tunnel;double-track;scenery-trackside;"
                      "paintshed-template;paintshed-skin;water;animation;corona;passengerproduct;achievement", kind))
            result.errors.push_back("Unknown kind: " + std::string(kind));
        const auto custom = Get("custom-category-list");
        if (!custom.empty() && custom.size() <= 64) { value += '#'; value += custom; }
        return value;
    }

    void Finish()
    {
        auto& r = result.record;
        const auto kind = Lower(Get("kind"));
        result.parsed = r.id != invalid && r.id.author;
        if (!result.parsed) result.errors.emplace_back("Missing or invalid kuid");
        if (kind.empty()) result.errors.emplace_back("Missing kind");
        if (kind == "water" || kind == "paintshed-skin") result.errors.push_back("Obsolete kind: " + kind);
        // 4B5F90 adds half a hundredth before storing a supplied build; 55ABF6/59951F
        // compare the unadjusted value with the supported range, in hundredths.
        float build = 0;
        if (fields.contains("trainz-build") && (!Number(Get("trainz-build"), build) || !std::isfinite(build) ||
                                               build < 1 || build >= 100)) {
            result.errors.emplace_back("Invalid trainz-build");
            build = 0;
        }
        const int hundredths = int(double(build) * 100 + 0.1f);
        // TETData/inheritance.txt and container.txt; 550250 selects errors at the
        // compulsory build and warnings on older content (553C59).
        auto& required = hundredths >= 340 ? result.errors : result.warnings;
        if (Get("username").empty()) required.emplace_back("Missing username");
        if (Get("category-class").empty()) required.emplace_back("Missing category-class");
        if (!thumbnails) required.emplace_back("Missing thumbnails");
        if (incompleteThumbnail) required.emplace_back("Thumbnail requires image, width and height");
        if (missingMesh) required.emplace_back("Missing mesh in mesh-table");
        if (kind == "profile" && r.linked == invalid) required.emplace_back("Missing map-kuid");
        if (!meshTable && HasToken("fixedtrack;mospeedboard;mosignal;mojunction;mocrossing;turntable;traincar;"
                                   "mesh;industry;buildable;bogey;interior;pantograph;scenery;scenery-trackside", kind))
            (hundredths >= 300 ? result.errors : result.warnings).emplace_back("Missing mesh-table");
        for (auto key : {"product-texture", "icon-texture", "face-texture", "texture", "normal-texture",
                         "displacement-bitmap", "award-image"})
            if (!Get(key).empty()) CheckFile("image", std::string(Get(key)), false);
        if (!Get("info-page").empty()) CheckFile("info-page", std::string(Get("info-page")), false);
        if (hundredths < 290) result.warnings.emplace_back("Obsolete trainz-build (below 2.9)");
        if (hundredths > 370) result.errors.emplace_back("Future trainz-build (above 3.7)");
        const bool legacyMesh = meshTable || fields.contains("class") || fields.contains("scriptclass");
        r.build = build ? float(double(build) + 0.005f) : (legacyMesh ? 2.f : 1.3f);
        r.text50 = Get("username");
        if (r.text50.empty()) r.text50 = Get("name");
        if (r.text50.empty()) r.text50 = Get("asset-filename");
        if (r.build < 2.9f) std::replace(r.text50.begin(), r.text50.end(), '_', ' ');
        r.text4c = Get("category-keyword");
        if (r.text4c.empty() && !Get("company").empty()) {
            AssetRecord company;
            company.text50 = Get("company");
            company.BuildSearchText();
            r.text4c = std::move(company.text58);
        }
        r.text6c = Categories(kind);
        r.text70 = List("category-region");
        r.text74 = List("category-era");
        r.BuildSearchText();
        if (Get("product-type") == "reskin") r.flags[4] |= 4;
        if (int(double(r.build) * 100) <= 370) r.flags[5] |= 1;
        r.flags[12] = 0x0c;
        if (Get("permit-listing") != "0" && Get("secret") != "1") r.flags[12] |= 0x10;
        result.script = Get("script");
        if (result.script.empty()) result.script = Get("scriptlibrary");
        result.className = Get("class");
        if (result.className.empty()) result.className = Get("scriptclass");
        auto& deps = result.dependencies;
        std::erase(deps, r.id);
        std::sort(deps.begin(), deps.end(), KUIDLess{});
        deps.erase(std::unique(deps.begin(), deps.end()), deps.end());
    }
};
} // namespace

bool LocalAsset::ParseText(std::string_view input, std::string& body, bool listing)
{
    body.clear();
    return ParseBody(input, body, nullptr, listing);
}

bool CompileLocalConfig(const Path& directory, std::string& bytes)
{
    if (Compile(directory, bytes, nullptr)) return true;
    bytes.clear();
    return false;
}

bool ExportLocalConfig(const Path& directory, std::string& text)
{
    text.clear();
    std::string bytes;
    if (Chump(directory, bytes) && Export(View(bytes).substr(16), Word(View(bytes).substr(4)), text, 0)) return true;
    text.clear();
    return false;
}

bool ReadLocalConfig(const Path& directory, LocalConfig& result)
{
    result = {};
    std::string bytes, error;
    const auto text = directory / "config.txt";
    const auto attributes = GetFileAttributesW(text.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES || GetLastError() != ERROR_FILE_NOT_FOUND) {
        if (!Compile(directory, bytes, &error)) result.errors.push_back(std::move(error));
    } else if (!Chump(directory, bytes)) result.errors.emplace_back("Missing or invalid config.chump");
    if (result.errors.empty()) {
        Metadata metadata{directory, result, Word(View(bytes).substr(4)), {}};
        try {
            if (metadata.Scan(View(bytes).substr(16), {}, 0)) metadata.Finish();
            else {
                result.record.id = invalid;
                result.errors.emplace_back("Malformed ACS config tag");
            }
        } catch (const std::filesystem::filesystem_error&) {
            result.errors.emplace_back("Invalid local file path");
        }
    }
    result.record.flags[5] |= 0x80;
    if (!result.errors.empty()) result.record.flags[5] |= 8;
    if (!result.warnings.empty()) result.record.flags[5] |= 0x10;
    return result.errors.empty();
}

} // namespace Trainz
