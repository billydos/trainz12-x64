// Optional read-only argument: UserData/local/hash-00 or an individual installed asset directory.
#undef NDEBUG
#include "../LocalConfig.h"
#include "../Acs.h"
#include "TestResources.h"

#include <windows.h>
#include <cassert>
#include <cstdio>
#include <fstream>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;

void Write(const fs::path& filename, std::string_view contents)
{
    std::ofstream out(filename, std::ios::binary);
    assert(out.write(contents.data(), static_cast<std::streamsize>(contents.size())));
    out.close();
    assert(out);
}

void Fixtures(const fs::path& dir)
{
    LocalConfig config;
    assert(!ReadLocalConfig(dir, config) && !config.errors.empty());
    const auto text = dir / "config.txt", binary = dir / "config.chump";
    Write(text, R"cfg(// editable asset
KUID <kuid2:1234:56:3>
kind "traincar"
engine 1
username "Cab \"One\""
trainz-build 3.6
category-class "AD"
category-keyword "custom"
category-region "US;CA"
category-era "1980s;1990s"
scriptlibrary "MyScript"
scriptclass "MyClass"
script-include-table { ext <kuid:31:5> }
mesh-table { default { mesh "cab.im" position 0,1.25,2 } }
thumbnails { 0 { image "cab.bmp" width 4 height 2 } }
kuid-table { 0 <kuid:31:5> 1 <kuid:-1:42> 2 <kuid2:1234:56:3> }
obsolete-table { 0 <kuid:1234:55> 1 <kuid2:1234:55:7> 2 <kuid:31:5> 3 <kuid:1234:56> }
)cfg");
    WriteTestResources(dir, "cab");
    assert(fs::remove(dir / "cab.im"));
    assert(!ReadLocalConfig(dir, config));
    assert((config.parsed && config.record.id == KUID{1234, 56, 3}));
    assert(config.errors.size() == 1 && config.errors.front().find("cab.im") != std::string::npos);
    assert((config.record.flags[5] & 0x88) == 0x88);
    Write(dir / "cab.im", "mesh");
    assert(!ReadLocalConfig(dir, config) && config.errors.front().find("cab.im") != std::string::npos);
    WriteTestResources(dir, "cab");
    const auto check = [&] {
        assert(ReadLocalConfig(dir, config));
        const auto& r = config.record;
        assert((r.id == KUID{1234, 56, 3} && r.build == 3.605f));
        assert(r.text50 == "Cab \"One\"" && r.text58 == "custom;cab;one;locomotive");
        assert(r.text6c == "TR;TV;LOC;ELEC;LOCO" && r.text70 == "US;CA" && r.text74 == "1980s;1990s");
        assert((r.flags[5] & 0x99) == 0x81 && config.warnings.empty());
        assert(config.script == "MyScript" && config.className == "MyClass");
        assert((config.scriptIncludes == std::vector<KUID>{{31, 5, 0}}));
        assert((config.dependencies == std::vector<KUID>{{31, 5, 0}, {-1, 42, 127}}));
        assert((config.obsolete == std::vector<KUID>{{1234, 55, 0}}));
    };
    check();
    std::string compiled, exported;
    assert(CompileLocalConfig(dir, compiled));
    Write(binary, compiled);
    assert(fs::remove(text));
    check();
    assert(ExportLocalConfig(dir, exported));
    assert(exported.find("position 0.0,1.25,2.0") != std::string::npos);
    Write(text, exported);
    check();
    std::string roundtrip;
    assert(CompileLocalConfig(dir, roundtrip) && roundtrip == compiled);

    // A bad edit must not fall through to a stale installed copy.
    for (auto bad : {"kuid <kuid:5:4> kind scenery mesh-table {", "kuid <kuid2:1:2:128> kind scenery",
                     "kuid <kuid:12:34x> kind scenery", "kuid <kuid:1:2> kind \"scenery", "kind scenery",
                     "kuid <kuid:1:2>", "kuid <kuid:1:2> kind scenery trainz-build 3.8",
                     "kuid <kuid:1:2> kind mesh mesh-table { default { mesh \"../cab.im\" } }"}) {
        Write(text, bad);
        assert(!ReadLocalConfig(dir, config) && !config.errors.empty());
    }
    Write(text, "kuid <kuid:1:2> kind library username Test category-class YL trainz-build 3.4");
    assert(!ReadLocalConfig(dir, config) && config.parsed && config.errors.front() == "Missing thumbnails");
    Write(text, "kuid <kuid:1:2> kind library username Test category-class YL trainz-build 3.3");
    assert(ReadLocalConfig(dir, config) && config.parsed && !config.warnings.empty());
    Write(text, "kuid <kuid:7:8> kind profile map-kuid <kuid:9:1> trainz-build 2.4\n"
                "name \"Old_session\" category-region-0 \"RU\" category-region-1 \"SU\" category-era-0 2010");
    assert(ReadLocalConfig(dir, config) && !config.warnings.empty() && (config.record.flags[5] & 0x10));
    assert(config.script.empty() && config.scriptIncludes.empty() && config.record.text50 == "Old session");
    assert((config.record.linked == KUID{9, 1, 0} && config.record.text6c == "SS"));
    assert(config.record.text70 == "RU;SU" && config.record.text74 == "2010");
    assert(fs::remove(text));
    Write(text, "kuid 100399 kind bridge trainz-build 2.4");
    assert(ReadLocalConfig(dir, config) && (config.record.id == KUID{-1, 100399, 127}));
    assert(fs::remove(text));
    // Older installed assets store null properties, zero-byte text and inline thumbnail data.
    auto legacy = compiled;
    legacy.append("\x0a\0\0\0\x08license\0\x05", 14);
    legacy.append("\x09\0\0\0\x07" "author\0\x03", 13);
    Acs::FinishTag(legacy, 12);
    Write(binary, legacy);
    check();
    assert(ExportLocalConfig(dir, exported) && exported.find("license\r\nauthor \"\"") != exported.npos);
    for (const auto name : {";icense", "#icense", "//cense"}) {
        auto oldName = legacy;
        oldName.replace(oldName.find("license"), 7, name);
        Write(binary, oldName);
        check();
        assert(!ExportLocalConfig(dir, exported) && exported.empty());
    }
    legacy.append("\x10\0\0\0\x0athumbnail\0\x04\xff\xd8\xff\xd9", 20);
    Acs::FinishTag(legacy, 12);
    Write(binary, legacy);
    check();
    assert(!ExportLocalConfig(dir, exported) && exported.empty());
    compiled[16] = '\xff';
    compiled[19] = '\xff';
    Write(binary, compiled);
    assert(!ReadLocalConfig(dir, config) && !config.errors.empty());
    assert(!ExportLocalConfig(dir, exported) && exported.empty());
    Write(text, "kuid <kuid:1:2>\nkind library\nstring-table\r\n{\n suffix  \r\n label \"Text\"\n empty \n}\n");
    assert(CompileLocalConfig(dir, compiled));
    assert(compiled.find(std::string("suffix\0\5", 8)) != compiled.npos);
    Write(binary, compiled);
    assert(fs::remove(text));
    assert(ExportLocalConfig(dir, exported));
    assert(exported.find("\tsuffix\r\n\tlabel \"Text\"\r\n\tempty\r\n") != exported.npos);
    Write(text, exported);
    assert(CompileLocalConfig(dir, roundtrip) && roundtrip == compiled);

    assert(LocalAsset::ParseText("binding \"alt \\\"\r\ncontext \"driver-cab\"", roundtrip));
    assert(roundtrip.find(std::string("alt \\\0", 6)) != roundtrip.npos);
}

void Resources(const fs::path& dir)
{
    LocalConfig config;
    const auto validate = [&](const std::string& body) {
        Write(dir / "config.txt", "kuid <kuid:1:2> username Test category-class JC trainz-build 3.7 "
              "thumbnails { 0 { image \"cab.bmp\" width 4 height 2 } } " + body);
        return ReadLocalConfig(dir, config);
    };
    assert(!validate("kind mesh mesh-table { default 1 }"));
    assert(!validate("kind mesh mesh-table { default { mesh cab.im } Default { mesh cab.im } }"));
    assert(validate("kind mesh mesh-table { default { mesh outside.im mesh-asset <kuid:2:1> } }"));
    assert(!validate("kind texture"));
    assert(!validate("kind groundtexture texture face.texture"));
    assert(validate("kind groundtexture texture face.texture normal-texture face.texture"));
    assert(!validate("kind groundtexture texture face.texture normal-texture face.texture "
                     "texture-variants { 0 { diffuse-texture face.texture } }"));
    assert(fs::create_directory(dir / "maps"));
    WriteTestResources(dir / "maps", "diffuse");
    const std::string texture = "kind texture texture maps/face.texture";
    assert(validate(texture));
    const auto descriptor = dir / "maps" / "face.texture.txt";
    Write(descriptor, "version 1.00\r\nTexture\r\n{\r\n  Primary = \"diffuse.bmp\";\r\n}\r\n");
    assert(validate(texture));
    Write(dir / "maps" / "face.texture", "stale");
    assert(!validate(texture) && config.errors.front().find("Duplicate texture") != std::string::npos);
    assert(fs::remove(dir / "maps" / "face.texture"));
    for (auto bad : {"Alpha=diffuse.bmp", "Primary=missing.bmp", "Primary=../cab.bmp",
                     "Primary=diffuse.bmp\nAlpha=missing.bmp"}) {
        Write(descriptor, bad);
        assert(!validate(texture) && config.parsed && (config.record.flags[5] & 8));
    }
    Write(descriptor, "Primary=diffuse.bmp\r\nAlpha=diffuse.bmp\r\n");
    assert(validate(texture));
    Write(descriptor, "Primary=diffuse.bmp\nAlpha=alpha.tga");
    // 4x1 has power-of-two dimensions but does not match the primary's height.
    std::string tga(18 + 4 * 3, '\0');
    tga[2] = 2;
    tga[12] = 4;
    tga[14] = 1;
    tga[16] = 24;
    Write(dir / "maps" / "alpha.tga", tga);
    assert(!validate(texture));
    tga[12] = 3;
    Write(dir / "maps" / "alpha.tga", tga);
    Write(descriptor, "Primary=alpha.tga");
    assert(!validate(texture));
    Write(descriptor, "Primary=diffuse.bmp");
    Write(dir / "maps" / "diffuse.bmp", "BM");
    assert(!validate(texture));
    assert(!validate("kind mesh mesh-table { default { mesh cab.im } }"));
    fs::remove_all(dir / "maps");
    Write(dir / "broken.texture", "JIRF");
    assert(!validate("kind texture texture broken.texture"));
    assert(fs::remove(dir / "broken.texture"));
    const std::string lod = "kind mesh mesh-table { default { mesh cab.lm } }";
    Write(dir / "cab.lm.txt", "version 1.0\r\nmesh(\"0.10\") { name = \"cab.im\"; }\r\n");
    assert(validate(lod));
    Write(dir / "cab.lm.txt", "version 1.0\r\nmesh(\"0.10\") { name = \"absent.im\"; }\r\n");
    assert(!validate(lod));
    fs::resize_file(dir / "cab.im", 88);
    assert(!validate("kind mesh mesh-table { default { mesh cab.im } }"));
    Write(dir / "cab.bmp", "thumbnail");
    assert(!validate("kind library"));
}

void Installed(const fs::path& path)
{
    LocalConfig config;
    if (fs::exists(path / "config.chump")) {
        assert(ReadLocalConfig(path, config));
        std::printf("%s: %s\n", config.record.text50.c_str(), config.record.text6c.c_str());
        return;
    }
    // Matched against the copied build 61388 TDX, not the text encoder above.
    assert(ReadLocalConfig(path / "kuid2 236443 102803 1", config));
    const auto& r = config.record;
    assert((r.id == KUID{236443, 102803, 1} && r.text50 == "z7_linz_lk_yel_o-40"));
    assert(r.build == 3.605f && r.text6c == "CMP;MESH" && r.text70 == "RU" && r.text74 == "2000s;2010s");
    assert(ReadLocalConfig(path / "kuid 573856 100833", config));
    assert((config.dependencies == std::vector<KUID>{{573856, 100698, 0}}));
    assert(ReadLocalConfig(path / "kuid2 236443 102546 1", config)); // .lm resolves to .lm.txt
}
} // namespace

int main(int argc, char** argv)
{
    const auto dir = fs::temp_directory_path() / ("Trainz-config-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(dir));
    Fixtures(dir);
    Resources(dir);
    fs::remove_all(dir);
    if (argc > 1) Installed(argv[1]);
}
