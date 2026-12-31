#pragma once

#include <cassert>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>

namespace Trainz {

inline void WriteTestResources(const std::filesystem::path& dir, const std::string& stem)
{
    const auto write = [&](const std::string& name, const std::string& bytes) {
        std::ofstream out(dir / name, std::ios::binary);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.close();
        assert(out);
    };
    const auto words = [](std::initializer_list<unsigned> values) {
        return std::string(reinterpret_cast<const char*>(values.begin()), values.size() * 4);
    };
    const auto chunk = [&](const char* id, const std::string& body) {
        return id + words({static_cast<unsigned>(body.size())}) + body;
    };
    // Four 24-bit pixels per row, no BMP row padding.
    write(stem + ".bmp", "BM" + words({78, 0, 54, 40, 4, 2, 0x180001, 0, 24, 0, 0, 0, 0,
                                       0xff, 0xff00, 0xff0000, 0xffffff, 0, 0xff}));
    write("face.texture.txt", "Primary=" + stem + ".bmp\r\nTile=st\r\n");

    // JIRF indexed quad: one material, four XYZ/UV vertices, two triangles and their normals.
    constexpr unsigned f = 0x3f800000; // 1.0f
    const auto info = words({104, 0, 0, 0, f, 0, 0, 0, 1, 0, 0, 0, 0, 0, f, f, 0});
    const auto material = words({103, 16}) + std::string("quad.m.onetex\0\0", 16) +
        words({0, 0, f, f, f, f, f, f, f, f, f, f, 0, 0, 0, 0, 1, 1, 16}) +
        std::string("face.texture\0\0\0", 16) + words({f});
    const auto geometry = words({201, 4, 0, f, 4, 2, 6, 2, 0, 0,
        0,0,0,0,0, f,0,0,f,0, f,f,0,f,f, 0,f,0,0,f,
        0x10000, 2, 0x30002, 0,0,f, 0,0,f, 0,0,f, 0,0,f, 0,0,f, 0,0,f});
    write(stem + ".im", chunk("JIRF", "IDXM" + chunk("INFO", info) +
        chunk("CHNK", words({100, 0}) + chunk("MATL", material) + chunk("GEOM", geometry)) +
        chunk("INFL", words({100, 0}))));
}

} // namespace Trainz
