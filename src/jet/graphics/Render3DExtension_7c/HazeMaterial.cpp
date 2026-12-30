#include "HazeMaterial.h"
#include "HazeCache.h"

#include <jet/Render3DCoreGeometry.h>
#include <jet/VCall.h>

// Core declares the named constructor public for its own use, but exports it protected.
#pragma comment(linker, "/alternatename:??0OneTextureMaterialPlugin@Jet@@QAE@ABVPString@1@ABVUId@1@@Z=??0OneTextureMaterialPlugin@Jet@@IAE@ABVPString@1@ABVUId@1@@Z")

namespace Jet {

const PString HazeMaterial::DECORATED_TYPE("m.haze");
const PString HazeMaterial::UNDECORATED_TYPE("haze");
const UId HazeMaterial::UID("F1ACDB98-FDF1-459b-BBD4-B4BD2FD43486");
const PString HazeOneTextureMaterial::DECORATED_TYPE("m.onetexhaze");
const PString HazeOneTextureMaterial::UNDECORATED_TYPE("onetexhaze");
const UId HazeOneTextureMaterial::UID("245BFE90-76E6-47EE-B37F-A3F0AB71E068");

HazeMaterial::HazeMaterial(MaterialManager* manager, HazeChunkCache* haze) : Material(manager), cache(haze)
{
    if (cache) cache->AddReference();
}

HazeMaterial::~HazeMaterial()
{
    if (cache) cache->ReleaseReference();
}

Material* __cdecl HazeMaterial::CreateInstance() const
{
    auto* material = static_cast<HazeMaterial*>(Material::CreateInstance(UNDECORATED_TYPE, materialManager));
    InitInstance(*material);
    return material;
}

void __cdecl HazeMaterial::InitInstance(HazeMaterial& instance) const
{
    Material::InitInstance(instance);
}

bool __cdecl HazeMaterial::operator==(const Material& other) const
{
    const auto* haze = dynamic_cast<const HazeMaterial*>(&other);
    return haze && Equals(*haze);
}

bool __cdecl HazeMaterial::Equals(const HazeMaterial& other) const
{
    return Material::Equals(other);
}

const PString& __cdecl HazeMaterial::GetType() const { return UNDECORATED_TYPE; }

bool __cdecl HazeMaterial::IsSupported(Display* display)
{
    return VCall<bool>(display, 0x1c, 0x12) && VCall<bool>(display, 0x1c, 0x17);
}

GeometryChunk* __cdecl HazeMaterial::CreateGeometryChunk(unsigned vertices, unsigned primitives, unsigned indices,
                                                         unsigned faceNormals, GeometryType type,
                                                         GeometryChunkCreateHint* hint) const
{
    const auto flags = MakeGeometryChunkFlags(type, hint);
    using Chunk = GeometryChunkNmlTemplate<PackedVertexPT, GeometryChunkSingleStream>;
    auto* chunk = new Chunk(vertices, primitives, indices, faceNormals, flags);
    chunk->SetVertexDataDynamic(0, -2, true);
    chunk->SetIndexDataDynamic();
    chunk->SetVertexDataShared(0, 0, false);
    return chunk;
}

Material::Result __cdecl HazeMaterial::SetTexture(int, const ResourceDatabase*, const PString&, float, const String&)
{
    return 0;
}

Material::Result __cdecl HazeMaterial::SetTexture(int, const AutoReference<Texture>&, float) { return 0; }
Texture* __cdecl HazeMaterial::GetTexture(int) { return nullptr; }
const Texture* __cdecl HazeMaterial::GetTexture(int) const { return nullptr; }
Material::Result __cdecl HazeMaterial::DuplicateTexture(int) { return RES_UNSUPPORTED_TEX; }

void __cdecl HazeMaterial::CacheChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                     const DisplayLightPtrList* lights, const Matrix4* modelView) const
{
    cache->Add(display, view, this, chunk, lights, modelView);
}

// Rendering belongs to the cache. All of these exports share the single RET at RVA 0x7a20.
void __cdecl HazeMaterial::Activate(int) {}
void __cdecl HazeMaterial::SetDisplayState(Display*) const {}
void __cdecl HazeMaterial::ClearDisplayState(Display*) const {}
void __cdecl HazeMaterial::Bind(Display*, ViewPort*, unsigned) {}
void __cdecl HazeMaterial::Unbind(Display*, ViewPort*, unsigned) {}
void __cdecl HazeMaterial::RenderChunk(Display*, ViewPort*, GeometryChunk*, const DisplayLightPtrList*,
                                      const Matrix4*, int) const {}
void __cdecl HazeMaterial::RenderNumChunks(Display*, ViewPort*, GeometryChunk**, const DisplayLightPtrList**,
                                          const Matrix4**, unsigned, int) const {}
void __cdecl HazeMaterial::RenderPrimitives(Display*, ViewPort*, GeometryChunk*, const DisplayLightPtrList*,
                                           const Matrix4*, unsigned, const unsigned short*, unsigned,
                                           DPrimitive, int) const {}

HazeOneTextureMaterial::HazeOneTextureMaterial(MaterialManager* manager, PreHazeChunkCache* haze,
                                               AlphaBlendCache* blend)
    : OneTextureMaterial(manager, nullptr, nullptr, blend), cache(haze)
{
    if (cache) cache->AddReference();
}

HazeOneTextureMaterial::~HazeOneTextureMaterial()
{
    if (cache) cache->ReleaseReference();
}

Material* __cdecl HazeOneTextureMaterial::CreateInstance() const
{
    auto* material = static_cast<HazeOneTextureMaterial*>(Material::CreateInstance(UNDECORATED_TYPE, materialManager));
    InitInstance(*material);
    return material;
}

const PString& __cdecl HazeOneTextureMaterial::GetType() const { return UNDECORATED_TYPE; }

void __cdecl HazeOneTextureMaterial::CacheChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                               const DisplayLightPtrList* lights, const Matrix4* modelView) const
{
    OneTextureMaterial::CacheAlphaHint();
    if (alphaHint == 1 || opacity * chunk->GetOpacity() < 1.0f)
        OneTextureMaterial::CacheChunk(display, view, chunk, lights, modelView);
    else
        cache->Add(display, view, this, chunk, lights, modelView);
}

namespace {

template <class Cache, class... Args>
void AcquireCache(Cache*& cache, RenderKernel* kernel, const PString& id, Args... args)
{
    auto& caches = *reinterpret_cast<RenderingCacheManager*>(reinterpret_cast<char*>(kernel) + 0x6c);
    cache = static_cast<Cache*>(caches.FindCache(id));
    if (cache) {
        cache->AddReference();
    } else {
        cache = new Cache(args...);
        caches.AddCache(cache);
    }
}

}  // namespace

HazeMaterialPlugin::HazeMaterialPlugin() : MaterialPlugin(HazeMaterial::UNDECORATED_TYPE, HazeMaterial::UID) {}

// Both plugins copy the cache pointer without taking another reference.
HazeMaterialPlugin::HazeMaterialPlugin(const HazeMaterialPlugin&) = default;
HazeMaterialPlugin& HazeMaterialPlugin::operator=(const HazeMaterialPlugin&) = default;

HazeMaterialPlugin::~HazeMaterialPlugin()
{
    if (cache) cache->ReleaseReference();
}

bool __cdecl HazeMaterialPlugin::IsSupported(Display* display, PString& reason)
{
    if (HazeMaterial::IsSupported(display)) return true;
    reason.~PString();
    ::new (&reason) PString("");
    return false;
}

Material* __cdecl HazeMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel* kernel) const
{
    if (kernel && !cache) AcquireCache(cache, kernel, HazeChunkCache::HazeChunkCacheID, kernel);
    auto* material = new HazeMaterial(manager, cache);
    AssignFactory(material);
    return material;
}

HazeOneTextureMaterialPlugin::HazeOneTextureMaterialPlugin()
    : HazeOneTextureMaterialPlugin(HazeOneTextureMaterial::UNDECORATED_TYPE, HazeOneTextureMaterial::UID) {}

HazeOneTextureMaterialPlugin::HazeOneTextureMaterialPlugin(const PString& name, const UId& id)
    : OneTextureMaterialPlugin(name, id) {}

HazeOneTextureMaterialPlugin::HazeOneTextureMaterialPlugin(const HazeOneTextureMaterialPlugin& other)
    : OneTextureMaterialPlugin(other), cache(other.cache) {}

HazeOneTextureMaterialPlugin& HazeOneTextureMaterialPlugin::operator=(const HazeOneTextureMaterialPlugin& other)
{
    OneTextureMaterialPlugin::operator=(other);
    cache = other.cache;
    return *this;
}

HazeOneTextureMaterialPlugin::~HazeOneTextureMaterialPlugin()
{
    if (cache) cache->ReleaseReference();
}

Material* __cdecl HazeOneTextureMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel* kernel) const
{
    CreatePluginResources(kernel);
    if (!cache) AcquireCache(cache, kernel, PreHazeChunkCache::PreHazeChunkCacheID);
    auto* material = new HazeOneTextureMaterial(manager, cache, blend);
    AssignFactory(material);
    return material;
}

extern "C" void __cdecl JetGetPluginsRender3DExtension()
{
    new HazeMaterialPlugin;
}

}  // namespace Jet
