// Run the same executable twice with plugins.ini and either build under its normal name.
// A process owns one Jet plugin registry; comparing two DLLs in one registry would alias the factories.
#include "../ui/InterfaceResources_7c/Border.h"
#include "../ui/InterfaceResources_7c/Cursor.h"
#include "../ui/InterfaceResources_7c/Icon.h"
#include "LocalVtable.h"
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace Jet;

static void Check(bool ok, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        std::exit(1);
    }
}

struct Registry : PluginBase {
    using PluginBase::LookupPluginType;
};

static void Factories()
{
    const UId group("4C414E80-BBDA-11d4-9AD7-0001025364B8");
    struct Factory { const char* name; unsigned bytes; };
    for (Factory f : {Factory{"cursor.txt", 0x70}, {"icon.txt", 0x94}, {"bmborder.txt", 0x6c}, {"font", 0x70}}) {
        PluginType* type = nullptr;
        Check(!Registry::LookupPluginType(&type, group, PString(f.name)).code && type, f.name);
        auto* factory = static_cast<ResourceTypeBase*>(type);
        Check(factory->GetResourceSize() == f.bytes, "factory virtual size");
        Check(VtableOwner(*reinterpret_cast<void**>(type), GetModuleHandleA("InterfaceResources_7c.dll")),
              "registered factory belongs to this DLL");
        type->ReleaseReference();
    }
}

static void Render(const ResourceDatabase& db)
{
    CursorInstance cursor;
    cursor.Init(&db, PString("arrow.cursor"));
    Check(cursor && !cursor.Lock().code, "cursor and relative bitmap path");
    const auto offset = cursor.GetOffset();
    const auto rect = cursor.GetArea();
    std::printf("cursor %d,%d %dx%d\n", offset.x, offset.y, rect.w, rect.h);
    Check(offset.x == 2 && offset.y == -3 && rect.w == 8 && rect.h == 5, "hotspot and bitmap extent");
    Check(cursor.GetBitmap() && !cursor.IsAllLoaded().code, "cursor dependent load");
    CursorInstance copy(cursor), assigned;
    assigned = copy;
    cursor.Reset();
    copy.Reset();
    Check(assigned.GetOffset().y == -3, "copied cursor owns a reference");
    CursorInstance invalid;
    invalid.Init(&db, PString("bad.cursor"));
    Check(invalid && invalid.Lock().code != 0, "missing File rejected");

    const Rect clip{3, 2, 35, 18};
    Bitmap dest({40, 22}, Bitmap::ARGB, nullptr);
    dest.Clear(0);
    const auto* border = static_cast<const BorderResource*>(db.Get(PString("frame.bmborder"), 0));
    Check(border && !border->Lock().code, "load grouped border");
    border->Render(&db, dest, {1, 1, 37, 19}, clip);
    border->Unlock();
    border->ReleaseReference();
    unsigned drawn = 0;
    for (int y = 0; y < 22; ++y) for (int x = 0; x < 40; ++x) {
        if (!dest.Pixel({x, y}).argb) continue;
        Check(x >= 3 && x < 38 && y >= 2 && y < 20, "border clipping");
        ++drawn;
    }
    Check(drawn != 0, "painted border");
    std::printf("border %u %08lx\n", drawn, Crc::Calc(dest.GetPtr(), dest.GetNumBytes(), 0));

    IconInstance icon;
    icon.Init(&db, PString("label.icon"));
    const Size size = icon.GetAutoSize(nullptr, false);
    Check(size.w == 19 && size.h == 13 && icon.GetAutoHeight(0, nullptr, 40) == 13, "icon minimum extent");
    dest.Clear(0);
    icon.Render(dest, {0, 0, 40, 22}, clip, nullptr, nullptr);
    Check(dest.Pixel({19, 10}).argb != 0, "centered icon");
    std::printf("icon %08lx\n", Crc::Calc(dest.GetPtr(), dest.GetNumBytes(), 0));

    FontInstance font;
    font.Init(&db, PString("Arial,14,ffcc7733,1.font"));
    Check(font && font.GetPoints() == 14 && font.GetFlags() == Font::Bold, "on-demand font");
    const char* text = "A\xd0\x91\xd0\xaf";
    const int w = font.GetW(text), h = font.GetH();
    Check(w > 0 && h > 0, "Cyrillic text dimensions");
    dest.Clear(0);
    font.Print(dest, clip, clip, nullptr, JustLeft, text);
    std::printf("font %d %d %08x %08lx\n", w, h, font.GetColor().argb, Crc::Calc(dest.GetPtr(), dest.GetNumBytes(), 0));
}

int main()
{
    const std::string name = "ui" + std::to_string(GetCurrentProcessId());
    Check(CreateDirectoryA(name.c_str(), nullptr) != 0, "new fixture directory");
    const std::string dir = name + '/';
    auto config = [&](const char* name, const char* data) {
        FILE* file = std::fopen((dir + name).c_str(), "wb");
        Check(file && std::fputs(data, file) >= 0 && !std::fclose(file), name);
    };
    config("arrow.cursor.txt", "version 1.00\r\nCursor { HotSpot = 2,-3; File = \"tile.bmp\"; }\r\n");
    config("bad.cursor.txt", "version 1.00\r\nCursor { HotSpot = 1,2; }\r\n");
    config("frame.bmborder.txt", "version 1.00\r\nGroup { Image { Image = \"tile.bmp\"; Just = left; }\r\n"
                                 " Image { Image = \"tile.bmp\"; Just = right; } }\r\n");
    config("label.icon.txt", "version 1.00\r\nIcon { MinSize = 19,13; Image { Bitmap = \"tile.bmp\"; "
                             "Just = Center; Just = Middle; } }\r\n");
    {
        Bitmap image({8, 5}, Bitmap::ARGB, nullptr);  // Jet's BMP reader requires a multiple of four pixels.
        image.Clear(0xff2671cd);
        Check(image.Save((dir + "tile.bmp").c_str()), "save test bitmap");
        PluginCollection keep(UId("4C414E80-BBDA-11d4-9AD7-0001025364B8"));
        Factories();
        Options options;
        options.ProcessRaw("-ResourceCaching-");
        ResourceSystem system;
        system.Init(&options);
        ResourceDatabase db(PString(name.c_str()), PString("."));
        Render(db);
    }
    for (auto file : {"arrow.cursor.txt", "bad.cursor.txt", "frame.bmborder.txt", "label.icon.txt", "tile.bmp"})
        Check(DeleteFileA((dir + file).c_str()) != 0, file);
    Check(RemoveDirectoryA(dir.c_str()) != 0, "remove fixture");
    Check(!GetModuleHandleA("InterfaceResources_7c_orig.dll"), "standalone resources");
    return 0;
}
