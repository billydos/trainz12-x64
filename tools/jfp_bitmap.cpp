// KernelResources: real TGA, bitmap-frame and colour factories through a mounted database.
#include <jet/KernelResources.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Jet;
static_assert(sizeof(void*) == 4);

static void check(bool result, const char* stage)
{
    if (!result) {
        std::fprintf(stderr, "FAIL %s\n", stage);
        std::exit(2);
    }
}

static void write(const char* path, const void* data, size_t size)
{
    FILE* f = nullptr;
    check(!fopen_s(&f, path, "wb") && std::fwrite(data, 1, size, f) == size && !std::fclose(f), path);
}

static void tga(const char* path, unsigned char width)
{
    unsigned char data[18 + 4 * 4 * 4]{};
    data[2] = 2;
    data[12] = width;
    data[14] = 4;
    data[16] = 32;
    data[17] = 0x28;
    for (int i = 0; i < width * 4; ++i) {
        unsigned pixel = 0xff102030 + i * 0x020202;
        std::memcpy(data + 18 + i * 4, &pixel, 4);
    }
    write(path, data, 18 + width * 16);
}

static BitmapBaseResource* get(ResourceDatabase& db, const char* name)
{
    auto* r = db.Get(PString(name), 2);
    check(r && r->GetOwner() == &db && r->GetReferenceCount() == 1 && r->GetStatus() == Resource::STATUS_READY, name);
    return static_cast<BitmapBaseResource*>(const_cast<Resource*>(r));
}

int main()
{
    check(CreateDirectoryA("pictures", nullptr), "directory");
    tga("pictures/grid.tga", 4);
    tga("pictures/odd.tga", 3);
    const char frame[] = "version 1.00\r\nFrame\r\n{\r\n Image = \"grid.tga\";\r\n Area = 1,0,1,2;\r\n}\r\n";
    const char tint[] = "version 1.00\r\nColor\r\n{\r\n Red=17;\r\n Green=34;\r\n Blue=51;\r\n Alpha=255;\r\n Blend=0;\r\n}\r\n";
    write("pictures/crop.bmframe.txt", frame, sizeof frame - 1);
    write("pictures/tint.colour.txt", tint, sizeof tint - 1);
    {
        PluginCollection keep(UId(0));
        Options options;
        options.ProcessRaw("-ResourceCaching=0");
        bool caching = true;
        check(options.Get("ResourceCaching", caching, true) && !caching, "synchronous load");
        ResourceSystem system;
        system.Init(&options);
        ResourceDatabase db(PString("pictures"), PString("."));
        BitmapResource::SetMaxSizeTextureStreaming(2);
        auto* grid = get(db, "grid.tga");
        check(grid->Lock().code == 0, "grid lock");
        auto* pixels = grid->GetBitmap();
        const unsigned expected[] = {0xff152535, 0xff192939, 0xff253545, 0xff293949};
        check(pixels && pixels->GetNumBytes() == sizeof expected && pixels->GetPitch() == 8 &&
              pixels->GetFormat() == Bitmap::ARGB && !std::memcmp(pixels->GetPtr(), expected, sizeof expected), "filtered pixels");
        auto area = grid->GetArea();
        check(area.w == 2 && area.h == 2, "scaled bounds");
        std::printf("scaled %dx%d bytes=%lu first=%08x last=%08x\n", area.w, area.h, pixels->GetNumBytes(),
                    expected[0], expected[3]);
        grid->Unlock();
        auto* crop = get(db, "crop.bmframe");
        check(!crop->Lock().code, "frame lock");
        check(grid->IsLocked() && crop->GetBitmap() == pixels, "linked frame");
        area = crop->GetArea();
        check(area.x == 1 && area.y == 0 && area.w == 1 && area.h == 2, "crop area");
        crop->Unlock();
        check(!grid->IsLocked() && !crop->IsLocked(), "nested unlock");
        std::printf("frame %d,%d %dx%d shared=1 locks=0\n", area.x, area.y, area.w, area.h);
        auto* tintResource = get(db, "tint.colour");
        unsigned buffer[4]{};
        Bitmap dest(Size{2, 2}, Bitmap::ARGB, reinterpret_cast<unsigned char*>(buffer));
        tintResource->Render(&db, dest, Rect{0, 0, 2, 2}, Rect{1, 0, 1, 2});
        check(!buffer[0] && !buffer[2] && buffer[1] == 0xff112233 && buffer[3] == buffer[1] &&
              !tintResource->IsLocked(), "colour clip");
        std::printf("colour right=%08x left=%08x\n", buffer[1], buffer[0]);
        auto* odd = get(db, "odd.tga");
        int result = odd->Lock().code;
        std::printf("odd result=%d bitmap=%d locked=%d\n", result, odd->GetBitmap() != nullptr, odd->IsLocked());
        check(result == 0 && !odd->GetBitmap() && odd->IsLocked(), "retail non-power-of-two result");
        odd->Unlock();
        odd->ReleaseReference();
        tintResource->ReleaseReference();
        crop->ReleaseReference();
        grid->ReleaseReference();
        BitmapResource::SetMaxSizeTextureStreaming(2048);
    }
    std::puts("complete");
}
