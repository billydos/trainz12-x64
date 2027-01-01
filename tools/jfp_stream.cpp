// JFP4.1, Win32 61388: ordinary DLL names, real RenderKernel -NullRender and file-backed worker.
#include <jet/RenderSystem.h>
#include <jet/Task.h>
#include <jet/Texture.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <direct.h>

using namespace Jet;
static_assert(sizeof(void*) == 4);
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "stream:%d: %s\n", __LINE__, #expr); std::_Exit(2); } } while (0)

static constexpr char path[] = "jfpstream/tile.texture";

// JIRF, nine uncompressed ARGB levels, smallest first. Mark each generation and level.
static void writeTile(unsigned generation)
{
    constexpr unsigned pixels = (4 * 256 * 256 - 1) / 3;
    const unsigned header[5] = {0x4652494a, 12 + 96 + 9 * 8 + pixels * 4, 0x46544d4d, 0x4f464e49, 96};
    const unsigned info[24] = {0x108, 0, 9, 1, 1, 256, 256};
    FILE* file;
    CHECK(fopen_s(&file, path, "wb") == 0);
    CHECK(std::fwrite(header, sizeof header, 1, file) == 1);
    CHECK(std::fwrite(info, sizeof info, 1, file) == 1);
    unsigned row[256];
    for (unsigned level = 0; level < 9; ++level) {
        const unsigned side = 1u << level;
        const unsigned block[] = {0x50414d4d, side * side * 4};
        CHECK(std::fwrite(block, sizeof block, 1, file) == 1);
        std::memset(row, generation + level, side * 4);
        for (unsigned y = 0; y < side; ++y) CHECK(std::fwrite(row, 4, side, file) == side);
    }
    CHECK(std::fclose(file) == 0);
}

template<class T> static T rs(const char* name)
{
    void* p = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("RenderSystem_7c.dll"), name));
    CHECK(p);
    return reinterpret_cast<T>(p);
}

// TextureManager.cpp, retail 0x42370 / 0x429f0. Read only while owned by the queue or worker.
struct Request {
    const TextureRes* texture;
    const ResourceDatabase* db;
    volatile bool cancelled;
    int last, first, kind;
};
static_assert(sizeof(Request) == 0x18);

// Gate just one real file lookup (0x4741c), so CancelResizeTexture sees a running worker.
struct Database final : ResourceDatabase {
    Database() : ResourceDatabase(PString("jfpstream"), PString(".")) {}
    const Request* gate = nullptr;
    mutable WEvent entered;
    PString __cdecl GetFileName(const PString& tileName) const override
    {
        if (gate) {
            entered.Set();
            const DWORD start = GetTickCount();
            while (!gate->cancelled) {
                CHECK(GetTickCount() - start < 5000);
                Sleep(1);
            }
        }
        return ResourceDatabase::GetFileName(tileName);
    }
};

// Stock Null's reported format has no fallback. Do not follow its unchecked link at 0x1f9eb.
struct ResizeSource final : DisplayTextureNull {
    using DisplayTextureNull::DisplayTextureNull;
    DFormatId __cdecl GetJetFormat() const override { return static_cast<DFormatId>(formatId); }
};

template<class T> static const T& field(const void* p, unsigned offset)
{
    return *reinterpret_cast<const T*>(static_cast<const unsigned char*>(p) + offset);
}

using Chunk = FastDynamicArray<TextureResizeRequest*, 13>::Chunk;
static const Request* queued(TextureManager* manager, TextureRes* t, int kind)
{
    const auto* request = reinterpret_cast<const Request*>(t->GetAsyncLoadInfo());
    const auto* queue = field<Chunk*>(manager, kind == 2 ? 0x34 : 0xac);
    CHECK(manager->IsTextureBeingResized(t) && request && request->texture == t);
    CHECK(queue && queue->next == queue && queue->count == 1 && static_cast<void*>(queue->data[0]) == request);
    CHECK(request->kind == kind && !request->cancelled);
    return request;
}

static void idle(TextureManager* manager, const TextureRes* t)
{
    CHECK(!field<Chunk*>(manager, 0x34) && !field<Chunk*>(manager, 0xac));
    CHECK(!field<Request*>(manager, 0x38) && !field<TextureResource::TextureInfo>(manager, 0x3c).blocks);
    CHECK(!field<int>(manager, 0xa4) && !field<Thread*>(manager, 0xa8));
    if (t) CHECK(!manager->IsTextureBeingResized(t) && !t->GetAsyncLoadInfo());
}

static void load(TextureManager* manager, TextureRes* t, int state)
{
    manager->UpSizeTexture(t, 256);
    const Request* request = queued(manager, t, 2);
    manager->Begin();
    auto* thread = field<Thread*>(manager, 0xa8);
    CHECK(thread && thread->Wait(5000) && !thread->IsAlive());
    CHECK(field<int>(manager, 0xa4) == state && field<Request*>(manager, 0x38) == request);
    CHECK(!field<Chunk*>(manager, 0x34) && manager->IsTextureBeingResized(t));
    const auto& info = field<TextureResource::TextureInfo>(manager, 0x3c);
    if (state == 2) {
        CHECK(info.mipLevels == 9 && info.depth == 1 && info.blocks && info.blocks[0]);
        CHECK(info.blocks[0][0] == 256 * 256 * 4 && !info.blocks[1]);
    } else CHECK(!info.blocks);
    std::printf("worker state=%d bytes=%u\n", state, info.blocks ? info.blocks[0][0] : 0);
}

static void image(DisplayTexture* texture, unsigned side, unsigned marker)
{
    DisplayFormat format(DFORMAT_DEFAULT);
    const Bitmap* bitmap = texture->GetBitmap(0, 0, format, DFORMAT_DEFAULT);
    CHECK(bitmap && bitmap->IsValid() && bitmap->GetNumBytes() == side * side * 4);
    CHECK(bitmap->GetPtr()[0] == marker && bitmap->GetPtr()[bitmap->GetNumBytes() - 1] == marker);
    std::printf("bound side=%u mips=%u marker=%02x\n", side, texture->GetNumMipLevels(), bitmap->GetPtr()[0]);
}

static void exercise(TextureManager* manager)
{
    TextureManager::SetEnableTextureStreaming(true);
    TextureManager::SetMinSizeTextureStreaming(128);
    TextureManager::SetMaxSizeTextureStreaming(256);
    TextureRes::SetDelayedLoading(false);
    auto& bound = *rs<const DisplayTextureNull***>("?bound@DisplayTextureNull@Jet@@1PAPBV12@A");
    auto& objects = *rs<unsigned*>("?numObjects@DisplayTextureNull@Jet@@1IA");
    CHECK(!objects && !bound);
    const int refs = manager->GetReferenceCount();
    Database db;
    writeTile(0x10);
    const PString name("tile.texture"), key("jfpstream:tile.texture");
    auto* t = dynamic_cast<TextureRes*>(manager->Create(&db, name, String()));
    CHECK(t && manager->Find(key) == t && manager->GetReferenceCount() == refs + 1);
    t->Bind(3);
    auto* original = t->GetDisplayTexture();
    CHECK(original && objects == 1 && bound && bound[3] == original);
    CHECK(t->GetResourceDatabase() == &db && t->GetMipLevelCountOnDisk() == 9);
    CHECK(t->GetMaxSizeOnDisk().w == 256 && original->GetNumMipLevels() == 8);
    image(original, 128, 0x17);
    CHECK(original->GetJetFormat() == DFORMAT_UNKNOWN);
    DisplayFormat reported(original->GetJetFormat());
    const auto checkFormat = rs<void*(__cdecl*)(DisplayTexture*, DisplayFormat&, void*&, int&, int&, int&, int, int)>(
        "?CheckFormat@DisplayTextureNull@Jet@@IAAPAVNULLFormat@2@AAVDisplayFormat@2@AAPAXAAH22HH@Z");
    unsigned pixel = 0xff123456;
    void* data = &pixel;
    int pitch = 4, x = 0, y = 0;
    CHECK(!checkFormat(original, reported, data, pitch, x, y, 1, 1));
    CHECK(reported.id == DFORMAT_CUSTOM && data == &pixel && pixel == 0xff123456);
    std::printf("stock Null format=0 classified=%u rejected\n", unsigned(reported.id));
    manager->UpSizeTexture(t, 128);
    manager->DownSizeTexture(t, 1);
    idle(manager, t);

    manager->Begin();
    t->Activate(-1);
    const Request* request = queued(manager, t, 2);
    CHECK(request->db == &db && request->first == 8 && request->last == 8);
    manager->UpSizeTexture(t, 512);
    TextureManager::SetEnableTextureStreaming(false);
    manager->Begin();
    CHECK(queued(manager, t, 2) == request && !field<Thread*>(manager, 0xa8));
    manager->CancelResizeTexture(t);
    idle(manager, t);
    TextureManager::SetEnableTextureStreaming(true);
    std::puts("128 floor rejected; duplicate suppressed; queued cancel");

    manager->UpSizeTexture(t, 256);
    db.gate = queued(manager, t, 2);
    manager->Begin();
    CHECK(db.entered.Wait(5000) && field<int>(manager, 0xa4) == 1);
    CHECK(field<Request*>(manager, 0x38) == db.gate && !field<Chunk*>(manager, 0x34));
    manager->CancelResizeTexture(t);
    db.gate = nullptr;
    idle(manager, t);
    CHECK(bound[3] == original && t->GetDisplayTexture() == original);
    std::puts("running cancel observed; request, thread and blocks cleared");

    CHECK(std::remove(path) == 0);
    load(manager, t, 3);
    manager->Begin();
    idle(manager, t);
    CHECK(t->IsAvailable() && !t->IsLoadFailure() && bound[3] == original);
    writeTile(0x20);
    load(manager, t, 2);
    manager->CancelResizeTexture(t);
    idle(manager, t);
    CHECK(bound[3] == original && t->GetDisplayTexture() == original);
    image(original, 128, 0x17);

    auto* source = new ResizeSource(original->GetDisplay());
    const TextureResource* resource = static_cast<Texture*>(t)->GetResource();
    CHECK(resource && resource->Lock().code == 0 && resource->Load(source).code == 0);
    resource->Unlock();
    const_cast<TextureResource*>(resource)->UnloadDataOnly();
    CHECK(source->GetJetFormat() == DFORMAT_DEFAULT && source->GetNumMipLevels() == 8);
    t->SetDisplayTexture(source);
    CHECK(objects == 1 && !bound[3]);
    t->Bind(3);
    t->Bind(5);
    CHECK(bound[3] == source && bound[5] == source);
    image(source, 128, 0x27);
    load(manager, t, 2);
    manager->Begin();
    idle(manager, t);
    auto* grown = t->GetDisplayTexture();
    CHECK(grown && objects == 1 && !bound[3] && !bound[5]);
    CHECK(grown->GetNumMipLevels() == 9 && grown->GetSize().w == 256);
    t->Bind(5);
    CHECK(!bound[3] && bound[5] == grown);
    image(grown, 256, 0x28);
    manager->UpSizeTexture(t, 512);
    idle(manager, t);
    manager->DownSizeTexture(t, 1);
    CHECK(queued(manager, t, 1)->last == 7);
    manager->CancelResizeTexture(t);
    idle(manager, t);
    manager->DownSizeTexture(t, 128);
    CHECK(queued(manager, t, 1)->last == 7);
    CHECK(t->ReleaseReference());
    idle(manager, nullptr);
    CHECK(!manager->Find(key) && manager->GetReferenceCount() == refs && !objects && !bound);
    db.Remove(name);
    CHECK(std::remove(path) == 0);
    std::puts("rebind 3,5 -> 5; downsize cancelled then removed on release; queues empty");
}

int main()
{
    CHECK(_mkdir("jfpstream") == 0);
    OS os("jfpstream", "", nullptr, nullptr);
    os.GetOptions()->ProcessRaw("-NullRender -ResourceCaching=0");
    CHECK(GetTaskManager());
    ResourceSystem system;
    system.Init(os.GetOptions());
    // Same opaque RenderKernel lifetime as diff_rs_u9; no OS::Init or window open.
    alignas(void*) unsigned char storage[0xe8]{};
    auto* kernel = rs<RenderKernel*(__thiscall*)(void*, SceneGraph*, float)>(
        "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z")(storage, nullptr, 0.0f);
    auto init = rs<bool(__cdecl*)(RenderKernel*, OS*, DisplaySelector*)>(
        "?Init@RenderKernel@Jet@@UAA_NPAVOS@2@PAVDisplaySelector@2@@Z");
    CHECK(init(kernel, &os, nullptr) && kernel->GetTextureManager());
    exercise(kernel->GetTextureManager());
    rs<void(__thiscall*)(RenderKernel*)>("??1RenderKernel@Jet@@UAE@XZ")(kernel);
    CHECK(_rmdir("jfpstream") == 0);
    std::puts("complete");
}
