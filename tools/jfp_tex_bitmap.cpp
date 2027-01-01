// JFP4.1 D017: real bitmap and ASCII texture factories in a fresh ordinary-name Win32 bin.
#include <jet/KernelResources.h>
#include <jet/Task.h>
#include <jet/Texture.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <direct.h>

using namespace Jet;
static_assert(sizeof(void*) == 4);
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "tex_bitmap:%d: %s\n", __LINE__, #x); std::exit(2); } } while (0)

static void write(const char* path, const void* data, size_t bytes)
{
    FILE* f;
    CHECK(!fopen_s(&f, path, "wb"));
    CHECK(std::fwrite(data, 1, bytes, f) == bytes && !std::fclose(f));
}

static void tga(const char* path, unsigned char width, unsigned pixel)
{
    unsigned char data[18 + 64]{};
    data[2] = 2;
    data[12] = width;
    data[14] = 4;
    data[16] = 32;
    data[17] = 0x28;
    for (int i = 0; i < width * 4; ++i) std::memcpy(data + 18 + i * 4, &pixel, 4);
    write(path, data, 18 + width * 16);
}

static const BitmapBaseResource* pin(ResourceDatabase& db, const char* name, bool empty)
{
    auto* r = dynamic_cast<const BitmapBaseResource*>(db.Get(PString(name), 2));
    CHECK(r && r->GetOwner() == &db && r->GetStatus() == Resource::STATUS_READY && r->GetReferenceCount() == 1);
    CHECK(!r->Lock().code && r->IsLocked() && r->DebugGetObserversNotified());
    const Bitmap* b = r->GetBitmap();
    CHECK((!b) == empty && r->GetStatus() == Resource::STATUS_AVAILABLE);
    if (b) CHECK(b->width == 2 && b->height == 2 && b->GetNumBytes() == 16);
    std::printf("%s lock=0 status=%d bitmap=%d bytes=%u\n", name, int(r->GetStatus()), !!b, r->GetDataSize());
    r->Unlock();
    return r;
}

static void drop(ResourceDatabase& db, const Resource* r)
{
    const PString name(r->GetName());
    CHECK(!r->IsLocked() && r->GetReferenceCount() == 1 && r->ReleaseReference());
    db.Remove(name);
}

// A cold -tex observer reads the format unconditionally (RS 899e/8ada). Rebind a published
// wrapper through its public virtual Load instead: no new observer, real Lock and IsAvailable.
static void rebind(TextureResource* wrapper, const BitmapBaseResource* grid, const BitmapBaseResource* tail)
{
    const int loaded = wrapper->Load("tail.tga-tex").code;
    CHECK(loaded == !tail && grid->GetReferenceCount() == 1);
    const int locked = wrapper->Lock().code;
    CHECK(locked == !tail && wrapper->IsLocked() == !!tail && wrapper->IsAvailable() == !!tail);
    CHECK(wrapper->GetStatus() == Resource::STATUS_AVAILABLE && wrapper->DebugGetObserversNotified());
    std::printf("rebind load=%d lock=%d status=%d available=%d refs=%d\n", loaded, locked,
                int(wrapper->GetStatus()), wrapper->IsAvailable(), tail ? tail->GetReferenceCount() : 0);
    if (tail) {
        CHECK(tail->GetReferenceCount() == 2 && !tail->IsLocked() && !wrapper->IsAllLoaded().code);
        wrapper->Unlock(); // GetSize and GetMipLock also assume a non-null image (8909/8700).
    }
    CHECK(!wrapper->Load("grid.tga-tex").code && !wrapper->Lock().code && wrapper->IsAvailable());
    const Size size = wrapper->GetSize();
    CHECK(size.w == 2 && size.h == 2 && grid->GetReferenceCount() == 2 && !grid->IsLocked());
    wrapper->Unlock();
    CHECK(!tail || tail->GetReferenceCount() == 1);
}

static void ascii(ResourceDatabase& db, const BitmapBaseResource* grid, const BitmapBaseResource* tail,
                  bool cube, unsigned width)
{
    const char* name = cube ? "cube.texture" : "mask.texture";
    auto* t = dynamic_cast<const AsciiTextureResource*>(db.Get(PString(name), 2));
    CHECK(t && t->GetOwner() == &db && t->GetStatus() == Resource::STATUS_READY);
    const int result = static_cast<const Resource*>(t)->Lock().code;
    CHECK(grid->GetReferenceCount() == (cube ? 7 : 3));
    if (!tail) {
        CHECK(result == 1 && t->GetStatus() == Resource::STATUS_INVALID && !t->DebugGetObserversNotified());
        const int retry = static_cast<const Resource*>(t)->Lock().code;
        CHECK(retry == 7 && !t->IsLocked() && !t->IsAvailable());
        std::printf("%s missing lock=%d retry=%d status=%d grid-refs=%d\n", name, result, retry,
                    int(t->GetStatus()), grid->GetReferenceCount());
    } else {
        CHECK(!result && t->IsLocked() && t->IsAvailable() && !t->IsAllLoaded().code && t->DebugGetObserversNotified());
        CHECK(tail->GetReferenceCount() == 2 && !tail->IsLocked() && !grid->IsLocked());
        CHECK(t->GetAlphaHint() == (cube ? 0 : 1));
        const Size size = t->GetSize();
        CHECK(size.w == 2 && size.h == 2 && t->GetDepth() == (cube ? 6u : 1u) && t->GetNumMipLevels() == 1);
        // Save checks GetMipLock; retail GetBitmap (1440) passes a failed mip to DetachAlias instead.
        const char* path = "tiles/out.texture";
        const bool saved = t->Save(path, nullptr);
        CHECK(saved == (!cube || width == 4) && !tail->IsLocked() && !grid->IsLocked());
        FILE* f;
        CHECK(!fopen_s(&f, path, "rb"));
        unsigned words[56]{};
        const size_t bytes = std::fread(words, 1, sizeof words, f);
        CHECK(std::feof(f) && !std::fclose(f) && !std::remove(path));
        CHECK(words[0] == 0x4652494a && words[2] == 0x46544d4d);
        unsigned last = 0;
        if (saved) {
            CHECK(bytes == 124 + 16 * t->GetDepth() && words[29] == 0x50414d4d && words[30] == bytes - 124);
            last = words[bytes / 4 - 1];
            CHECK(last == (cube ? 0x80405060u : width == 3 ? 0xff102030u : 0x80102030u));
        } else CHECK(bytes == 12);
        std::printf("%s %ux4 status=%d refs=%d/%d size=%dx%dx%u save=%d bytes=%zu last=%08x\n", name, width,
                    int(t->GetStatus()), grid->GetReferenceCount(), tail->GetReferenceCount(), size.w, size.h,
                    t->GetDepth(), saved, bytes, last);
        t->Unlock();
    }
    drop(db, t);
    CHECK(grid->GetReferenceCount() == 2 && (!tail || tail->GetReferenceCount() == 1));
}

static void exercise()
{
    Options options;
    options.ProcessRaw("-ResourceCaching=0");
    bool caching;
    CHECK(options.Get("ResourceCaching", caching, true) && !caching && GetTaskManager());
    ResourceSystem system;
    system.Init(&options);
    ResourceDatabase db(PString("tiles"), PString("."));
    BitmapResource::SetMaxSizeTextureStreaming(2);
    const auto* grid = pin(db, "grid.tga", false);
    auto* wrapper = dynamic_cast<TextureResource*>(const_cast<Resource*>(db.Get(PString("grid.tga-tex"), 2)));
    CHECK(wrapper && !wrapper->Lock().code && wrapper->IsAvailable() && grid->GetReferenceCount() == 2);
    wrapper->Unlock();
    CHECK(!db.Get(PString("tail.tga-tex"), 4));
    const unsigned widths[] = {0, 3, 4};
    for (unsigned w : widths) {
        if (w) tga("tiles/tail.tga", static_cast<unsigned char>(w), 0x80405060);
        const auto* tail = w ? pin(db, "tail.tga", w == 3) : nullptr;
        rebind(wrapper, grid, tail);
        ascii(db, grid, tail, true, w);
        // Disable the unchecked alpha scan at 7580 only for the mask fixture.
        const auto hint = TextureResource::GetDefaultAlphaHint();
        TextureResource::SetDefaultAlphaHint(static_cast<TextureAlpha>(1));
        CHECK(TextureResource::GetDefaultAlphaHint() == 1);
        ascii(db, grid, tail, false, w);
        TextureResource::SetDefaultAlphaHint(hint);
        if (tail) {
            drop(db, tail);
            CHECK(!std::remove("tiles/tail.tga"));
        } else db.Remove(PString("tail.tga")); // discard the negative lookup before creating the file
    }
    drop(db, wrapper);
    CHECK(grid->GetReferenceCount() == 1 && !grid->IsLocked());
    drop(db, grid);
    BitmapResource::SetMaxSizeTextureStreaming(2048);
    std::puts("wrapper removed; grid refs=1 locks=0 then removed");
}

int main()
{
    CHECK(!_mkdir("tiles"));
    tga("tiles/grid.tga", 4, 0xff102030);
    // Face zero supplies the average (7935) and size (6a59). Only the final face may be empty.
    const char cube[] = "version 1.00\r\nTexture\r\n{\r\n Dimension=\"cube\"; Compression=\"none\"; MipFilter=\"none\";\r\n"
                        " Primary=\"grid.tga\"; Primary=\"grid.tga\"; Primary=\"grid.tga\";\r\n"
                        " Primary=\"grid.tga\"; Primary=\"grid.tga\"; Primary=\"tail.tga\";\r\n}\r\n";
    const char mask[] = "Primary=grid.tga\r\nAlpha=tail.tga\r\nCompression=none\r\nMipFilter=none\r\n";
    write("tiles/cube.texture.txt", cube, sizeof cube - 1);
    write("tiles/mask.texture.txt", mask, sizeof mask - 1);
    exercise();
    CHECK(!std::remove("tiles/grid.tga") && !std::remove("tiles/cube.texture.txt") && !std::remove("tiles/mask.texture.txt"));
    CHECK(!_rmdir("tiles"));
    std::puts("complete");
}
