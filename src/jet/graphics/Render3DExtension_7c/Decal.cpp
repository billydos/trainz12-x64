#include "Decal.h"

#include <jet/Render3DCoreCamera.h>

namespace Jet {

PString DecalCache::DecalCacheID("DecalCache");

// The shared cache header also builds the owner DLL, where this data is not dllimport.
extern "C" PString* DecalAlphaBlendCacheID;
#pragma comment(linker, "/alternatename:_DecalAlphaBlendCacheID=__imp_?AlphaBlendCacheID@AlphaBlendCache@Jet@@2VPString@2@A")

DecalCache::DecalCache() : RenderingCache(DecalCacheID, 15.0f) {}
DecalCache::~DecalCache() = default;

void __cdecl DecalCache::AddDecal(Decal* decal, const Matrix4* matrix)
{
    decals.Add(decal);
    matrices.Add(matrix);
}

void __cdecl DecalCache::Reset()
{
    decals.RemoveAll();
    matrices.RemoveAll();
}

void __cdecl DecalCache::Begin(Display*, ViewPort*) {}  // 0x7a20: ret

void __cdecl DecalCache::End(Display* display, ViewPort* port)
{
    const bool depthWrite = display->GetDepthWriteMode();
    display->SetDepthWriteMode(false);
    display->SetPolygonOffset(-1.0f, -2.0f);
    const auto fill = static_cast<DPolygonOffsetMode>(2);
    display->EnablePolygonOffset(fill, true);
    auto matrix = matrices.First();
    for (auto it = decals.First(); it != decals.End(); ++it, ++matrix) {
        Decal* decal = *it;
        decal->GetMaterial().Get()->RenderChunk(display, port, decal->GetGeometryChunk().Get(),
                                                decal->GetDecalLights(), *matrix, -1);
    }
    display->SetDepthWriteMode(depthWrite);
    display->EnablePolygonOffset(fill, false);
    Reset();
}

namespace {

template <class T>
T* AcquireCache(RenderingCacheManager& manager, const PString& name)
{
    auto* cache = static_cast<T*>(manager.FindCache(name));
    if (cache) {
        cache->AddReference();
    } else {
        cache = new T;
        manager.AddCache(cache);
    }
    return cache;
}

}  // namespace

Decal::Decal(RenderKernel* owner) : transparent(false), kernel(owner)
{
    auto& manager = *reinterpret_cast<RenderingCacheManager*>(reinterpret_cast<char*>(kernel) + 0x6c);
    cache = AcquireCache<DecalCache>(manager, DecalCache::DecalCacheID);
    alpha = AcquireCache<AlphaBlendCache>(manager, *DecalAlphaBlendCacheID);
}

// 0x1000/0x10d0: copy the cache pointers verbatim, unlike construction from a kernel.
Decal::Decal(const Decal& o)
    : Element(o), material(o.material), geometry(o.geometry), transparent(o.transparent),
      cache(o.cache), alpha(o.alpha), kernel(o.kernel)
{
    lights.AppendChunks(o.lights);
}

Decal& Decal::operator=(const Decal& o)
{
    Element::operator=(o);
    material = o.material;
    geometry = o.geometry;
    Decal::SetDecalLights(o.lights);
    transparent = o.transparent;
    cache = o.cache;
    alpha = o.alpha;
    kernel = o.kernel;
    return *this;
}

Decal::~Decal()
{
    if (cache) cache->ReleaseReference();
    if (alpha) alpha->ReleaseReference();
}

const AutoReference<Material>& __cdecl Decal::GetMaterial() const { return material; }
void __cdecl Decal::SetMaterial(const AutoReference<Material>& value) { material = value; }
AutoReference<GeometryChunk>& __cdecl Decal::GetGeometryChunk() { return geometry; }
void __cdecl Decal::SetGeometryChunk(const AutoReference<GeometryChunk>& value) { geometry = value; }
bool __cdecl Decal::GetTargetTransparent() { return transparent; }
void __cdecl Decal::SetTargetTransparent(bool value) { transparent = value; }
DisplayLightPtrList* __cdecl Decal::GetDecalLights() { return &lights; }

void __cdecl Decal::SetDecalLights(const DisplayLightPtrList& value)
{
    lights.RemoveAll();
    lights.AppendChunks(value);
}

void __cdecl Decal::Cull(ViewPoint& view, const Matrix4& matrix)
{
    material.Get()->Activate(-1);
    view.Add(this, matrix);
}

void __cdecl Decal::Render(Display* display, ViewPort& port, Matrix4& matrix)
{
    if (!geometry.Get()) return;
    if (transparent)
        alpha->Add(display, &port, material.Get(), geometry.Get(), GetDecalLights(), &matrix);
    else
        cache->AddDecal(this, &matrix);
}

void __cdecl Decal::InitInstance(Decal& instance) const
{
    instance.material = material;
    instance.geometry = geometry;
    instance.Decal::SetDecalLights(lights);
    instance.cache = cache;
    instance.alpha = alpha;
    instance.kernel = kernel;
    instance.transparent = transparent;
    instance.geometry.Get()->DuplicateUnsharedArrays(kernel->GetDisplay());
    if (instance.geometry.Get()->GetIndexDataDynamic())
        instance.geometry.Get()->DuplicateIndexArray(kernel->GetDisplay());
}

DecalParticle::DecalParticle(RenderKernel* owner) : Decal(owner)
{
    Particle::SetName(PString("Decal"));
    auto* volume = new ParticleVisibleBoundingBox(this);
    if (!Particle::SetBoundingVolume(volume)) delete volume;
}

DecalParticle::DecalParticle(const DecalParticle&) = default;
DecalParticle& DecalParticle::operator=(const DecalParticle&) = default;
DecalParticle::~DecalParticle() = default;
int __cdecl DecalParticle::GetID() const { return 28; }
bool __cdecl DecalParticle::IsOfType(int id) const { return id == 28 || id == 1; }

void __cdecl DecalParticle::Cull(ViewPoint& view, const Matrix4& matrix)
{
    Decal::SetLastCulledFrame(Particle::GetLastCulledFrame());
    Decal::Cull(view, matrix);
}

void __cdecl DecalParticle::Render(Display* display, ViewPort& port, Matrix4& matrix)
{
    Decal::Render(display, port, matrix);
}

float __cdecl DecalParticle::GetOpacity() const { return geometry.Get() ? geometry.Get()->GetOpacity() : 1.0f; }

void __cdecl DecalParticle::SetOpacity(float opacity)
{
    if (geometry.Get()) geometry.Get()->SetOpacity(kernel->GetDisplay(), opacity);
}

void __cdecl DecalParticle::InitInstance(DecalParticle& instance) const
{
    Particle::InitInstance(instance);
    Decal::InitInstance(instance);
}

Particle* __cdecl DecalParticle::CreateInstance() const
{
    auto* instance = new DecalParticle(kernel);
    InitInstance(*instance);
    return instance;
}

PointDecal::PointDecal(RenderKernel* owner) : DecalParticle(owner) {}
PointDecal::PointDecal(const PointDecal&) = default;
PointDecal& PointDecal::operator=(const PointDecal&) = default;
PointDecal::~PointDecal() = default;
void __cdecl PointDecal::InitInstance(PointDecal& instance) const { DecalParticle::InitInstance(instance); }

Particle* __cdecl PointDecal::CreateInstance() const
{
    auto* instance = new PointDecal(kernel);
    InitInstance(*instance);
    return instance;
}

ProjectedDecal::ProjectedDecal(RenderKernel* owner) : DecalParticle(owner) {}
ProjectedDecal::ProjectedDecal(const ProjectedDecal&) = default;
ProjectedDecal& ProjectedDecal::operator=(const ProjectedDecal&) = default;
ProjectedDecal::~ProjectedDecal() = default;
void __cdecl ProjectedDecal::InitInstance(ProjectedDecal& instance) const { DecalParticle::InitInstance(instance); }

Particle* __cdecl ProjectedDecal::CreateInstance() const
{
    auto* instance = new ProjectedDecal(kernel);
    InitInstance(*instance);
    return instance;
}

}  // namespace Jet
