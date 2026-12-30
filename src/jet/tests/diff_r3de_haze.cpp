#include "../graphics/Render3DExtension_7c/HazeCache.h"
#include "../graphics/Render3DExtension_7c/HazeMaterial.h"

#define NOMINMAX
#include "LocalVtable.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>

namespace {
using namespace Jet;

unsigned checks;

void Check(bool ok, const char* message)
{
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "Haze: %s (check %u)\n", message, checks);
        std::exit(1);
    }
}

template <class T>
T Proc(HMODULE module, const char* name)
{
    const FARPROC address = GetProcAddress(module, name);
    MEMORY_BASIC_INFORMATION info{};
    Check(address && VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) &&
          info.AllocationBase == module, name);
    return reinterpret_cast<T>(address);
}

struct DisplayProbe {
    void** table = slots;
    void* slots[74]{};
    unsigned mask = 0;
    unsigned queries = 0;
    int stages = 0;

    DisplayProbe()
    {
        slots[0x1c / 4] = reinterpret_cast<void*>(&Query);
        slots[0x11c / 4] = reinterpret_cast<void*>(&CreateStage);
        slots[0x124 / 4] = reinterpret_cast<void*>(&FreeStage);
    }
    static bool __cdecl Query(DisplayProbe* self, int feature)
    {
        self->queries = self->queries * 256 + feature;
        return self->mask & (1u << feature);
    }
    static void* __cdecl CreateStage(DisplayProbe* self, int index, const void* color, const void* alpha)
    {
        Check(index == 0 && color && alpha, "texture stage descriptor");
        ++self->stages;
        return self;
    }
    static void __cdecl FreeStage(DisplayProbe* self, void* stage)
    {
        Check(stage == self, "texture stage ownership");
        --self->stages;
    }
};

struct KernelView {
    char prefix[0x6c]{};
    RenderingCacheManager caches;
    Display* display;
    char scene[0x14]{};
    TextureManager* textures;
};
static_assert(offsetof(KernelView, textures) == 0x94);

struct Factory {
    alignas(8) unsigned char storage[sizeof(HazeOneTextureMaterialPlugin)]{};
    int library[6]{0, 0, 1};
    MaterialPlugin* plugin;
    void (__thiscall* destroy)(void*);

    Factory(HMODULE module, const char* cls)
    {
        const std::string type = std::string(cls) + "Plugin@Jet@@";
        auto ctor = Proc<MaterialPlugin*(__thiscall*)(void*)>(module, ("??0" + type + "QAE@XZ").c_str());
        destroy = Proc<decltype(destroy)>(module, ("??1" + type + "UAE@XZ").c_str());
        plugin = ctor(storage);
        auto table = Proc<void**>(module, ("??_7" + type + "6B@").c_str());
        Check(plugin == reinterpret_cast<MaterialPlugin*>(storage) && *reinterpret_cast<void***>(plugin) == table &&
              LocalVtableLength(module, table) == 6, "plugin identity and dispatch");
        // PluginInstance::Assign retains the library; keep a loader reference while testing outside PluginSystem.
        *reinterpret_cast<int**>(storage + 0x18) = library;
    }
    ~Factory()
    {
        Check(library[2] == 1, "all material references returned to factory");
        *reinterpret_cast<int**>(storage + 0x18) = nullptr;
        destroy(plugin);
    }
};

void CheckTypes(HMODULE original, HMODULE local, const char* cls, unsigned slots)
{
    const std::string name = std::string(cls) + "@Jet@@";
    for (const char* prefix : {"?DECORATED_TYPE@", "?UNDECORATED_TYPE@"}) {
        const auto symbol = prefix + name + "2VPString@2@B";
        const auto* expected = Proc<const PString*>(original, symbol.c_str());
        Check(expected->node && *expected == *Proc<const PString*>(local, symbol.c_str()), "interned type");
    }
    const auto id = "?UID@" + name + "2VUId@2@B";
    Check(!std::memcmp(Proc<const UId*>(original, id.c_str()), Proc<const UId*>(local, id.c_str()), sizeof(UId)),
          "material UID");
    const auto vb = "??_8" + name + "7B@";
    Check(!std::memcmp(Proc<int*>(original, vb.c_str()), Proc<int*>(local, vb.c_str()), 2 * sizeof(int)), "vbtable");
    for (auto module : {original, local}) {
        auto table = Proc<void**>(module, ("??_7" + name + "6BMaterial@1@@").c_str());
        auto refs = Proc<void**>(module, ("??_7" + name + "6BPluginInstance@1@@").c_str());
        Check(LocalVtableLength(module, table) == slots && LocalVtableLength(module, refs) == 2,
              "material and reference dispatch");
    }
}

void CheckSupport(HMODULE module, MaterialPlugin* plugin, DisplayProbe& probe, Display* display)
{
    auto supports = Proc<bool(__cdecl*)(Display*)>(module, "?IsSupported@HazeMaterial@Jet@@SA_NPAVDisplay@2@@Z");
    for (unsigned mask = 0; mask < 4; ++mask) {
        probe.mask = ((mask & 1) << 18) | ((mask & 2) << 22);
        const unsigned calls = mask & 1 ? 0x1217 : 0x12;
        probe.queries = 0;
        Check(supports(display) == (mask == 3) && probe.queries == calls, "ordered capability checks");
        probe.queries = 0;
        PString reason("previous");
        Check(plugin->IsSupported(display, reason) == (mask == 3) && probe.queries == calls, "factory support");
        Check(reason == PString(mask == 3 ? "previous" : ""), "unsupported fallback name");
    }
}

GeometryChunk* CheckGeometry(Material* material)
{
    auto* chunk = material->CreateGeometryChunk(4, 2, 6, 2, Material::GEOMETRY_TRIANGLES, nullptr);
    Check(chunk && chunk->GetNumVertices() == 4 && chunk->GetNumPrimitives() == 2 &&
          chunk->GetNumIndices() == 6 && chunk->GetNumFaceNormals() == 2, "chunk dimensions");
    Check(static_cast<int>(chunk->GetVertexTypeID(0)) == 4 && chunk->GetVertexSize(0) == 20 &&
          chunk->GetIndexDataDynamic() && chunk->GetVertexDataDynamic(0, 0) && !chunk->GetVertexDataShared(0, 0),
          "dynamic unshared PT stream and dynamic indices");
    const auto normal = static_cast<VertexItemType>(4);
    auto normals = chunk->GetVector3Array(normal, 0);
    auto* vertices = static_cast<float*>(chunk->GetVertexArray(0, 0));
    Check(normals.data && normals.stride == 12 && vertices, "separate normal stream");
    vertices[2] = 12.5f;
    normals.data[0].y = -9.0f;
    auto* copy = chunk->CreateInstance();
    Check(copy->GetVertexArray(0, 0) == vertices && copy->GetVector3Array(normal, 0).data == normals.data,
          "shared vertex and normal copy");
    copy->DuplicateVertexArray(nullptr, 0, 0);
    copy->ResizeVertexArray(nullptr, 7, 0, 0);
    Check(copy->GetNumVertices() == 7 && copy->GetVector3Array(normal, 0).data != normals.data &&
          copy->GetVector3Array(normal, 0).data[0].y == -9.0f &&
          static_cast<float*>(copy->GetVertexArray(0, 0))[2] == 12.5f, "detached PT and normal resize");
    Check(copy->ReleaseReference(), "chunk copy release");
    return chunk;
}

struct Observation {
    unsigned long flags;
    unsigned routes = 0;
    int hints[5]{};
    bool operator==(const Observation&) const = default;
};

Observation Exercise(HMODULE module)
{
    DisplayProbe probe;
    TextureManager textures;
    MaterialManager manager(&textures);
    KernelView view;
    view.display = reinterpret_cast<Display*>(&probe);
    view.textures = &textures;
    auto* kernel = reinterpret_cast<RenderKernel*>(&view);
    manager.Init(kernel);
    auto set = Proc<bool(__cdecl*)(int, TextureManager*, Texture*)>(GetModuleHandleA("RenderSystem_7c.dll"),
        "?SetTexture@SharedTextureCollection@Jet@@SA_NW4SharedTextureID@2@PAVTextureManager@2@V?$AutoReference@VTexture@Jet@@@2@@Z");
    auto* texture = new Texture(PString("haze.test"), &textures, new DisplayTextureNull(view.display),
                                static_cast<TextureAlpha>(2));
    Check(set(0, &textures, texture), "seed default texture");  // consumes its reference
    Observation result{};
    {
        Factory haze(module, "HazeMaterial"), textured(module, "HazeOneTextureMaterial");
        CheckSupport(module, haze.plugin, probe, view.display);
        auto* plain = haze.plugin->CreateInstance(&manager, kernel);
        auto* other = haze.plugin->CreateInstance(&manager, kernel);
        auto* one = static_cast<OneTextureMaterial*>(textured.plugin->CreateInstance(&manager, kernel));
        Check(plain && other && one && haze.library[2] == 3 && textured.library[2] == 2, "factory references");
        Check(plain->GetType() == haze.plugin->GetName() && one->GetType() == textured.plugin->GetName() &&
              one->texture.Get() == texture && !one->defaultTextureStage && probe.stages == 1, "factory fields");
        auto* cache = view.caches.FindCache(PString("HazeCache"));
        auto* pre = static_cast<PreHazeChunkCache*>(view.caches.FindCache(PString("PreHazeCache")));
        Check(cache && pre && cache->GetReferenceCount() == 3 && pre->GetReferenceCount() == 2, "cache reuse");
        Check(*plain == *other && !(*plain == *one), "equality checks the material class");
        other->opacity = 0.125f;
        Check(!(*plain == *other), "equality checks the base fields");
        auto init = Proc<void(__cdecl*)(const Material*, Material*)>(module, "?InitInstance@HazeMaterial@Jet@@IBAXAAV12@@Z");
        init(plain, other);
        Check(*plain == *other && other->ReleaseReference() && cache->GetReferenceCount() == 2, "instance and release");
        AutoReference<Texture> empty;
        Check(!plain->SetTexture(3, empty, 1).code && !plain->SetTexture(5, nullptr, PString("t"), 1, String()).code &&
              plain->DuplicateTexture(3).code == 2 && !plain->GetTexture(3) &&
              !static_cast<const Material*>(plain)->GetTexture(3) && plain->numTextures == 0, "texture-free material");
        auto* chunk = CheckGeometry(plain);
        result.flags = chunk->GetFlags();
        Matrix4 model{};
        model.m[14] = 1000.0f;  // distant enough to cache the whole chunk without per-face sorting
        struct Path { int hint; float opacity, chunkOpacity; };
        const Path paths[]{{-1, 1, 1}, {1, 1, 1}, {0, 0.5f, 1}, {2, 2, 0.5f},
                           {0, std::numeric_limits<float>::quiet_NaN(), 1}};
        for (int i = 0; i < 5; ++i) {
            one->alphaHint = static_cast<TextureAlpha>(paths[i].hint);
            one->opacity = paths[i].opacity;
            chunk->SetOpacity(nullptr, paths[i].chunkOpacity);
            const int count = pre->pipeCount ? pre->counts[0] : 0;
            one->CacheChunk(view.display, nullptr, chunk, nullptr, &model);
            result.hints[i] = one->alphaHint;
            if (pre->pipeCount && pre->counts[0] > count) {
                result.routes |= 1u << i;
                Check(pre->materials[0] == one && pre->chunks[0][count] == chunk &&
                      pre->matrices[0][count] == &model, "pre-haze record");
            }
        }
        Check(result.hints[0] == 2 && result.routes == 0x19, "texture alpha, opacity boundary and unordered product");
        Check(chunk->ReleaseReference() && plain->ReleaseReference() && one->ReleaseReference(), "material teardown");
        Check(cache->GetReferenceCount() == 1 && pre->GetReferenceCount() == 1, "factory-only cache ownership");
    }
    Check(probe.stages == 0 && !view.caches.FindCache(PString("HazeCache")) &&
          !view.caches.FindCache(PString("PreHazeCache")), "factory releases stage and removes caches");
    Check(set(0, &textures, nullptr) && manager.GetReferenceCount() == 1 && textures.GetReferenceCount() == 2,
          "balanced manager and texture lifetimes");
    return result;
}

// The loader keeps these factories alive. Run registration last, after the temporary factories are gone.
void CheckRegistration(HMODULE module)
{
    Factory keepRegistryLoaded(module, "HazeOneTextureMaterial");
    const PString haze("haze"), textured("onetexhaze");
    const int plainRefs = haze.node->refs;
    const int texturedRefs = textured.node->refs;
    Proc<void(__cdecl*)()>(module, "JetGetPluginsRender3DExtension")();
    Check(haze.node->refs == plainRefs + 1 && textured.node->refs == texturedRefs,
          "extension registers only the plain haze factory");
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 2 || !SetDllDirectoryA(argv[1])) return 2;
    const std::string dir = argv[1];
    HMODULE original = LoadLibraryA((dir + "\\Render3DExtension_7c_orig.dll").c_str());
    HMODULE local = LoadLibraryA((dir + "\\Render3DExtension_7c.dll").c_str());
    Check(original && local && original != local, "load haze pair");
    CheckTypes(original, local, "HazeMaterial", 23);
    CheckTypes(original, local, "HazeOneTextureMaterial", 26);
    const auto expected = Exercise(original);
    Check(Exercise(local) == expected, "retail geometry flags and cache routing");
    CheckRegistration(original);
    CheckRegistration(local);
    std::printf("Haze: %u checks passed\n", checks);
}
