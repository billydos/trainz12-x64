// Win32 61388: ordinary-name Extension, real cache and modifier hosts, NullRender textures.
#include "../src/jet/graphics/Render3DExtension_7c/HazeCache.h"
#include <jet/Task.h>
#include <jet/VCall.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

using namespace Jet;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "haze:%d: %s\n", __LINE__, #x); std::exit(2); } } while (0)

// Both retail setters (533e, 53e1) copy an uninitialized stack result on empty.
// Give their shared evaluator an initialized destination instead (EBX track, EAX result).
static void retailSample(HazeChunkCache::ScaleTrack& track, Vector2& destination)
{
    auto module = GetModuleHandleA("Render3DExtension_7c.dll");
    const auto* base = reinterpret_cast<const unsigned char*>(module);
    CHECK(module && GetProcAddress(module, "?SetScaleTime@HazeChunkCache@Jet@@QAAXM@Z") ==
          reinterpret_cast<FARPROC>(base + 0x53c0));
    const auto* entry = base + 0x6b70;
    CHECK(!std::memcmp(entry, "\xf3\x0f\x10\x4c\x24\x04\x83\xec\x20", 9));
    CHECK(!std::memcmp(base + 0x6bcc, "\x0f\x84\x23\x01\x00\x00", 6));
    CHECK(!std::memcmp(base + 0x6cf5, "\x5f\x8b\xc6\x5e\x83\xc4\x20\xc3", 8));
    Vector2* result;
    __asm {
        mov ebx, track
        mov eax, destination
        push 03f000000h
        call entry
        add esp, 4
        mov result, eax
    }
    CHECK(result == &destination);
}

static void tracks(HazeChunkCache& cache, bool local)
{
    HazeChunkCache::ScaleTrack track;
    track.flags = 0x1357;
    track.keys.Add({0.25f, {2, -8}});
    track.keys.Add({0.5f, {6, 4}});
    track.keys.Add({0.5f, {14, 8}});
    track.keys.Add({0.75f, {18, 12}});
    cache.SetOffsetScaling(track);
    CHECK(cache.scaling.flags == track.flags && cache.scaling.keys.head != track.keys.head);
    track.keys.RemoveAll();
    CHECK(cache.scale.x == 6 && cache.scale.y == 4 && cache.scaling.keys.Count() == 4);
    std::printf("duplicate=%g,%g", cache.scale.x, cache.scale.y);
    auto sample = [&](float t, float x, float y) {
        cache.scale = {91, -92};
        cache.SetScaleTime(t);
        CHECK(cache.scale.x == x && cache.scale.y == y);
        std::printf(" %g:%g,%g", t, cache.scale.x, cache.scale.y);
    };
    sample(0.375f, 4, -2);
    sample(0.625f, 16, 10);
    sample(-0.125f, 14, 7);
    sample(1.125f, 6, -3);
    sample(1, 10, 2);
    cache.scale = {91, -92};
    if (local) {
        cache.SetOffsetScaling(track);
        CHECK(cache.scale.x == 91 && cache.scale.y == -92);
        cache.SetScaleTime(0.5f);
    } else {
        Vector2 control{91, -92};
        retailSample(cache.scaling, control);
        CHECK(control.x == 6 && control.y == 4);
        cache.scaling.keys.RemoveAll();
        retailSample(cache.scaling, cache.scale);
    }
    CHECK(cache.scaling.keys.IsEmpty() && cache.scale.x == 91 && cache.scale.y == -92);
    std::printf(" empty-destination=%g,%g\n", cache.scale.x, cache.scale.y);
    track.keys.Add({0.25f, {-3, 5}});
    cache.SetOffsetScaling(track);
    CHECK(cache.scale.x == -3 && cache.scale.y == 5);
}

static void exercise(RenderKernel* kernel, bool local)
{
    ResourceDatabase db(PString("jfphaze"), PString("."));
    auto* manager = kernel->GetTextureManager();
    CHECK(manager);
    const int refs = manager->GetReferenceCount();
    const PString key("jfphaze:mist.texture"), name("mist.texture"), id("HazeCache");
    auto* texture = new Texture(key, manager, new DisplayTextureNull(kernel->GetDisplay()), TextureAlpha{});
    CHECK(manager->Find(key) == texture && manager->GetReferenceCount() == refs + 1);
    RenderingCacheManager caches;
    ModifierList modifiers;
    // Modifier's frame stamp is untouched by its constructor.
    alignas(HazeChunkCache) unsigned char storage[sizeof(HazeChunkCache)]{};
    auto* cache = ::new (storage) HazeChunkCache(kernel);
    caches.AddCache(cache);
    Modifier* modifier = cache;
    CHECK(!modifier->SetHost(&modifiers).code && modifiers.Find(id) == modifier && caches.FindCache(id) == cache);
    CHECK(cache->GetReferenceCount() == 1 && cache->kernel == kernel && modifier->GetPriority() == 0.5f);
    tracks(*cache, local);
    cache->SetScrollSpeed(0.5f);
    CHECK(!modifiers.UpdateModifiers(2).code && cache->scroll == 1);
    CHECK(!modifiers.UpdateModifiers(5).code && cache->scroll == 2.5f);
    CHECK(modifier->SetHost(static_cast<ModifierHost*>(nullptr)).code == 4 && !modifiers.Find(id));
    CHECK(!modifiers.UpdateModifiers(1).code && cache->scroll == 2.5f && caches.FindCache(id) == cache);
    cache->SetHazeTexture(&db, name);
    CHECK(cache->hazeTexture == texture && texture->GetReferenceCount() == 2);
    cache->SetHazeTexture(nullptr, name);
    CHECK(!cache->hazeTexture && texture->GetReferenceCount() == 1);
    cache->SetHazeTexture(&db, name);
    cache->ReleaseHazeTexture();
    cache->ReleaseHazeTexture();
    CHECK(!cache->hazeTexture && texture->GetReferenceCount() == 1);
    cache->SetHazeTexture(&db, name);
    CHECK(cache->hazeTexture == texture && !texture->ReleaseReference() && texture->GetReferenceCount() == 1);
    std::printf("detached-scroll=%g last-owner=%d", cache->scroll, texture->GetReferenceCount());
    cache->~HazeChunkCache();
    CHECK(!caches.FindCache(id) && !manager->Find(key) && manager->GetReferenceCount() == refs);
    std::printf(" texture-ref-delta=%d\n", manager->GetReferenceCount() - refs);
}

int main(int argc, char** argv)
{
    CHECK(argc == 1 || (argc == 2 && !std::strcmp(argv[1], "local")));
    OS os("jfphaze", "", nullptr, nullptr);
    os.GetOptions()->ProcessRaw("-NullRender -ResourceCaching=0");
    CHECK(GetTaskManager());
    ResourceSystem system;
    system.Init(os.GetOptions());
    auto rs = GetModuleHandleA("RenderSystem_7c.dll");
    auto ctor = reinterpret_cast<RenderKernel*(__thiscall*)(void*, SceneGraph*, float)>(
        GetProcAddress(rs, "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z"));
    auto dtor = reinterpret_cast<void(__thiscall*)(RenderKernel*)>(GetProcAddress(rs, "??1RenderKernel@Jet@@UAE@XZ"));
    CHECK(ctor && dtor);
    alignas(void*) unsigned char storage[0xe8]{};
    auto* kernel = ctor(storage, nullptr, 0);
    CHECK(VCall<bool>(kernel, 0x14, &os, nullptr));
    exercise(kernel, argc == 2);
    dtor(kernel);
    std::puts("complete");
}
