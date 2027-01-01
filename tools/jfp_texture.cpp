// JFP3: real KR database -> RenderSystem binary texture -> detached KS bitmaps.
// Win32 only. Run in a fresh writable bin with plugins.ini; no display or manager.
#include <jet/Task.h>
#include <jet/Texture.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <direct.h>

using namespace Jet;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "texture:%d: %s\n", __LINE__, #expr); std::exit(2); } } while (0)

static constexpr char path[] = "jfptex/tile.texture";

// JIRF/MMTF 0x108, ARGB. MMAP records are smallest first, unlike GetBitmap.
struct Tile {
    unsigned header[5] = {0x4652494a, sizeof(Tile) - 8, 0x46544d4d, 0x4f464e49, 0x60};
    unsigned info[24] = {0x108, 0, 2, 1, 1, 2, 2};
    unsigned smallMap[2] = {0x50414d4d, 4};
    unsigned pixel = 0xff132537;
    unsigned largeMap[2] = {0x50414d4d, 16};
    unsigned pixels[4] = {0xff010203, 0x80405060, 0x10708090, 0xffaabbcc};

    void write() const
    {
        FILE* file;
        CHECK(fopen_s(&file, path, "wb") == 0);
        CHECK(std::fwrite(this, sizeof(*this), 1, file) == 1);
        CHECK(std::fclose(file) == 0);
    }
};
static_assert(sizeof(Tile) == 0x98);

struct Observer : ResourceObserver {
    mutable int calls = 0;
    void __cdecl OnLoad(const Resource* r) const override
    {
        CHECK(r->GetStatus() == Resource::STATUS_AVAILABLE && r->GetDataSize() == 28);
        ++calls;
    }
};

static void checkBitmap(const Bitmap* b, const unsigned* expected, unsigned bytes)
{
    CHECK(b && b->IsValid() && b->GetFormat() == Bitmap::ARGB);
    CHECK(b->GetNumBytes() == bytes && b->GetPtr());
    CHECK(std::memcmp(b->GetPtr(), expected, bytes) == 0);
}

static void destroy(const Bitmap* b)
{
    b->~Bitmap();
    Alloc::Delete(const_cast<Bitmap*>(b));
}

static void exercise()
{
    Options options;
    options.ProcessRaw("-ResourceCaching=0");
    bool caching;
    CHECK(options.Get("ResourceCaching", caching, true) && !caching);
    CHECK(GetTaskManager());
    ResourceSystem system;
    system.Init(&options);
    ResourceDatabase db(PString("jfptex"), PString("."));
    const PString name("tile.texture");
    Tile tile;
    tile.write();
    const Resource* r = db.Get(name, 0);
    CHECK(r && r->GetOwner() == &db && r->GetReferenceCount() == 1);
    CHECK(r->GetStatus() == Resource::STATUS_READY && r->GetMustResetWhenFinished());
    auto* texture = dynamic_cast<const TextureResource*>(r);
    CHECK(texture && texture->GetMipLevelCountOnDisk() == 0);
    Observer observer;
    r->AddObserver(&observer);
    CHECK(r->Lock().code == 0 && observer.calls == 1 && r->IsLocked());
    CHECK(texture->IsAvailable() && texture->GetMipLevelCountOnDisk() == 2 && !texture->CanAsyncLoadMips());
    const Size size = texture->GetSize();
    CHECK(size.w == 2 && size.h == 2 && texture->GetDepth() == 1);
    const Bitmap* copy = texture->GetBitmap(0, 0, size);
    checkBitmap(copy, tile.pixels, 16);
    const Bitmap* tiny = texture->GetBitmap(1, 0, Size{1, 1});
    checkBitmap(tiny, &tile.pixel, 4);
    destroy(tiny);
    r->Unlock();
    CHECK(!r->IsLocked() && r->GetHitCount() == 0);
    std::printf("loaded %dx%d levels=%d bytes=%u callbacks=%d\n", size.w, size.h,
                texture->GetMipLevelCountOnDisk(), r->GetDataSize(), observer.calls);

    CHECK(std::remove(path) == 0);
    const Resource* second = db.Get(name, 0);
    CHECK(second == r && r->GetReferenceCount() == 2);
    CHECK(second->Lock().code == 0 && r->GetHitCount() == 1);
    second->Unlock();
    CHECK(!second->ReleaseReference() && r->GetReferenceCount() == 1);
    std::printf("cached without file hits=%d refs=%d\n", r->GetHitCount(), r->GetReferenceCount());

    const_cast<TextureResource*>(texture)->UnloadDataOnly();
    CHECK(texture->GetMipLevelCountOnDisk() == 0 && texture->IsAvailable() && !r->IsLocked());
    const int failed = r->Lock().code;
    CHECK(failed == 1 && r->IsLocked() && texture->IsAvailable() && r->GetHitCount() == 2);
    CHECK(texture->GetMipLevelCountOnDisk() == 0 && observer.calls == 1 && r->GetDataSize() == 28);
    std::printf("missing reload result=%d status=%d locked=%d cached-bytes=%u\n",
                failed, int(r->GetStatus()), r->IsLocked(), r->GetDataSize());
    r->Unlock(); // KR already counted a successful lock before the RS read failed.
    CHECK(!r->IsLocked());

    Tile replacement;
    replacement.pixels[3] = 0xff654321;
    replacement.write();
    CHECK(r->Lock().code == 0 && r->GetHitCount() == 3 && observer.calls == 1);
    CHECK(texture->GetMipLevelCountOnDisk() == 2);
    const Bitmap* fresh = texture->GetBitmap(0, 0, size);
    checkBitmap(fresh, replacement.pixels, 16);
    checkBitmap(copy, tile.pixels, 16);
    std::printf("reload hits=%d callbacks=%d old=%02x new=%02x\n", r->GetHitCount(), observer.calls,
                copy->GetPtr()[12], fresh->GetPtr()[12]);
    destroy(fresh);
    r->Unlock();
    r->RemoveObserver(&observer);
    CHECK(r->ReleaseReference());
    const Resource* again = db.Get(name, 0);
    CHECK(again && again->GetStatus() == Resource::STATUS_READY && again->GetReferenceCount() == 1);
    CHECK(again->GetHitCount() == 3 && again->Lock().code == 0);
    again->Unlock();
    CHECK(again->ReleaseReference());
    db.Remove(name);
    checkBitmap(copy, tile.pixels, 16);
    destroy(copy);
    CHECK(std::remove(path) == 0 && !db.Get(name, 4));
    std::puts("reset ready; removed; detached copy intact");
}

int main()
{
    CHECK(_mkdir("jfptex") == 0);
    // No TextureManager is started to set the initial stream window.
    auto* levels = reinterpret_cast<int*>(GetProcAddress(GetModuleHandleA("RenderSystem_7c.dll"),
        "?MIN_STREAMING_TEXTURE_MIP_COUNT@TextureManager@Jet@@2HA"));
    CHECK(levels);
    *levels = 2;
    exercise();
    CHECK(_rmdir("jfptex") == 0);
    std::puts("complete");
}
