#include "ShadowScene.h"

#include "ShadowPass.h"

#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreLights.h>
#include <jet/Render3DCoreMaterials.h>
#include <jet/RenderSystem.h>

#include <cmath>

namespace Jet {
namespace {

float CopyFloat(float value)
{
#if defined(_M_IX86)
    __asm {
        fld value
        fstp value
    }
#endif
    return value;
}

float ProjectExtent(const Camera* camera, float (__cdecl Camera::*getFov)() const, float distance)
{
#if defined(_M_IX86)
    // 0x223cc/0x223df: FPTAN consumes ST(0) directly, without rounding the camera's FOV to float.
    float result;
    __asm {
        push camera
        call dword ptr [getFov]
        add esp, 4
        fptan
        fstp st(0)
        fmul distance
        fstp result
    }
    return result;
#else
    return static_cast<float>(std::tan(static_cast<double>((camera->*getFov)())) * distance);
#endif
}

bool CastsShadow(const Light* light)
{
    const int type = light->GetLightType();
    return type >= 1 && type <= 3;
}

}

Shadow::Shadow(Light* source) : light(source) {}
Shadow::Shadow(const Shadow&) = default;
Shadow& Shadow::operator=(const Shadow&) = default;
Shadow::~Shadow() = default;
Camera* __cdecl Shadow::GetCamera() { return viewport->GetCamera(); }
Light* __cdecl Shadow::GetLight() { return light; }

// 0x21cf0: the base and blob hooks share a bare return. Volume's longer UpdateShadow is a separate slot.
void __cdecl Shadow::Render(Display*, ViewPort&, const Sphere&, const Matrix4&, unsigned,
                           ShadowChunks&, ShadowMaterials&, bool) {}
void __cdecl Shadow::RenderShadowFromCache(Display*, ViewPort&) {}
void __cdecl Shadow::UpdateShadow(Display*, ViewPort&, const Sphere&, const Matrix4&, unsigned,
                                 ShadowChunks&, ShadowMaterials&) {}
void __cdecl ShadowBlobGenerator::UpdateSingleLight(Light*, IndexedMeshInstance*) {}

ShadowBlob::ShadowBlob(Light* source) : Shadow(source) {}
ShadowBlob::ShadowBlob(const ShadowBlob&) = default;
ShadowBlob& ShadowBlob::operator=(const ShadowBlob&) = default;
ShadowBlob::~ShadowBlob() = default;

ShadowDarkLayer::ShadowDarkLayer() : declaration(0), color{0.7f, 0.7f, 0.7f, 1.0f} {}
ShadowDarkLayer::ShadowDarkLayer(const ShadowDarkLayer& other) { *this = other; }
ShadowDarkLayer& ShadowDarkLayer::operator=(const ShadowDarkLayer& other)
{
    declaration = other.declaration;
    color = {CopyFloat(other.color.r), CopyFloat(other.color.g), CopyFloat(other.color.b), CopyFloat(other.color.a)};
    return *this;
}

void __cdecl ShadowDarkLayer::SetColor(Color value) { color = value; }
const Color& __cdecl ShadowDarkLayer::GetColor() const { return color; }

void __cdecl ShadowDarkLayer::RenderShadowsOverScreen(Display* display, Camera* camera)
{
    struct Vertex { Vector3 position; unsigned long color; };
    static Vertex vertices[4];
    static unsigned short indices[] = {0, 1, 2, 2, 3, 0};
    unsigned long packed = Display::ConvertColor(color);
    if (!(packed >> 24)) packed |= 0xff000000;
    const float distance = (camera->GetFarClipDistance() + camera->GetNearClipDistance()) * 0.5f;
    const float x = ProjectExtent(camera, &Camera::GetHorizontalFOV, distance);
    const float y = ProjectExtent(camera, &Camera::GetVerticalFOV, distance);
    vertices[0] = {{-x, -y, -distance}, packed};
    vertices[1] = {{-x,  y, -distance}, packed};
    vertices[2] = {{ x,  y, -distance}, packed};
    vertices[3] = {{ x, -y, -distance}, packed};

    const bool alphaTest = display->GetAlphaTestMode();
    const bool writeDepth = display->GetDepthWriteMode();
    const bool blend = display->GetAlphaBlendMode();
    const bool lighting = display->GetLightingMode();
    const auto cull = display->GetCullMode();
    const auto fog = display->GetFogMode();
    display->SetFogMode(DFOG_NONE);
    VCall<void>(display, 0xac, false);
    display->SetLightingMode(false);
    display->SetAlphaTestMode(false);
    display->SetAlphaBlendMode(true);
    display->SetAlphaBlendFunction(Src::SRC_DST_COLOR, Dst::DST_ZERO);
    display->SetCullMode(DCULL_NONE);
    display->SetDepthWriteMode(false);
    display->SetDepthTestMode(false);
    display->SetStencilTestMode(true, false);
    const auto keep = static_cast<DOperation>(1);
    display->SetStencilSetup(DFUNCTION_LESS_EQUAL, 1, ~0ul, keep, keep, keep, static_cast<DFace>(0));
    if (!declaration) declaration = display->GetDeclaration(3);
    VCall<void>(display, 0x50);
    VCall<void>(display, 0xf0, declaration, 3, 2, vertices, 4, indices, 6);
    display->SetStencilTestMode(false, false);
    display->SetCullMode(cull);
    display->SetDepthTestMode(true);
    display->SetDepthWriteMode(writeDepth);
    VCall<void>(display, 0xac, true);
    display->SetAlphaTestMode(alphaTest);
    display->SetAlphaBlendMode(blend);
    display->SetLightingMode(lighting);
    display->SetFogMode(fog);
}

ShadowGenerator::ShadowGenerator(RenderKernel* kernel)
{
    ShadowCache::Init(kernel, nullptr);
    ShadowCache::SetShadowMode(static_cast<ShadowCache::Mode>(1));
}

// Copying duplicates the ring, not its owning pointers or its cache registration.
ShadowGenerator::ShadowGenerator(const ShadowGenerator& other) { shadows.AppendChunks(other.shadows); }
ShadowGenerator& ShadowGenerator::operator=(const ShadowGenerator& other)
{
    shadows.RemoveAll();
    shadows.AppendChunks(other.shadows);
    return *this;
}

ShadowGenerator::~ShadowGenerator()
{
    for (auto i = shadows.First(); i != shadows.End(); ++i) {
        delete *i;
        *i = nullptr;
    }
    shadows.RemoveAll();
    ShadowCache::Unref();
}

Shadow* __cdecl ShadowGenerator::GetShadow(int index) const
{
    auto i = shadows.First();
    i += index;
    return *i;
}

void __cdecl ShadowGenerator::Remove(Light* source)
{
    for (auto i = shadows.First(); i != shadows.End();) {
        auto current = i;
        ++i;
        Shadow* shadow = *current;
        if (shadow->GetLight() == source) {
            shadows.Remove(current);
            delete shadow;
        }
    }
}

void __cdecl ShadowGenerator::Render(Display* display, ViewPort& port, const Sphere& bounds, const Matrix4& matrix,
                                    unsigned count, ShadowChunks& chunks, ShadowMaterials& materials, bool update)
{
    for (auto i = shadows.First(); i != shadows.End(); ++i)
        (*i)->Render(display, port, bounds, matrix, count, chunks, materials, update);
}

void __cdecl ShadowGenerator::UpdateSingleLight(Display* display, ViewPort& port, const Sphere& bounds,
                                               const Matrix4& matrix, Light* source, unsigned count,
                                               ShadowChunks& chunks, ShadowMaterials& materials)
{
    for (auto i = shadows.First(); i != shadows.End(); ++i)
        if ((*i)->GetLight() == source) (*i)->UpdateShadow(display, port, bounds, matrix, count, chunks, materials);
}

ShadowBlobGenerator::ShadowBlobGenerator(RenderKernel* kernel) : ShadowGenerator(kernel) {}
ShadowBlobGenerator::ShadowBlobGenerator(const ShadowBlobGenerator&) = default;
ShadowBlobGenerator& ShadowBlobGenerator::operator=(const ShadowBlobGenerator&) = default;
ShadowBlobGenerator::~ShadowBlobGenerator() = default;
void __cdecl ShadowBlobGenerator::Add(IndexedMeshInstance*, Light* source) { shadows.Add(new ShadowBlob(source)); }

bool ShadowVolumeGenerator::supportChecked;
bool ShadowVolumeGenerator::volumeShadowsSupported;

ShadowVolumeGenerator::ShadowVolumeGenerator(RenderKernel* renderer)
    : ShadowGenerator(renderer), kernel(renderer), geometry(nullptr), length(0)
{
    if (kernel && !supportChecked) {
        volumeShadowsSupported = ShadowTypes::GetVolumeShadowsAvailable(kernel);
        supportChecked = true;
    }
}

ShadowVolumeGenerator::ShadowVolumeGenerator(const ShadowVolumeGenerator& other)
    : ShadowGenerator(other), kernel(other.kernel), geometry(other.geometry), length(CopyFloat(other.length)) {}

ShadowVolumeGenerator& __cdecl ShadowVolumeGenerator::operator=(const ShadowVolumeGenerator& other)
{
    // Unlike copy construction, assignment keeps the existing shadow list and acquires a geometry reference.
    kernel = other.kernel;
    geometry = other.geometry;
    length = CopyFloat(other.length);
    if (geometry) geometry->AddReference();
    return *this;
}

ShadowVolumeGenerator::~ShadowVolumeGenerator()
{
    if (geometry) geometry->ReleaseReference();
}

ShadowType __cdecl ShadowVolumeGenerator::GetShadowType(Light* source, bool capped) const
{
    return static_cast<ShadowType>((source->GetLightType() == 3 ? 3 : 1) + capped);
}

void __cdecl ShadowVolumeGenerator::Add(Light* source, const PString& name, unsigned count, ShadowChunks& chunks,
                                       ShadowMaterials& materials, InfluenceMesh* influence,
                                       const ObsoleteDynamicIndexedMeshInstance* instance, float height,
                                       AnimatedShadow animation, bool capped, bool forceZFail)
{
    animation = ShadowTypes::CheckHWAnimation(animation, nullptr);
    if (!volumeShadowsSupported) return;
    auto* volume = new ShadowVolume(kernel, source, height);
    shadows.Add(volume);
    const auto type = GetShadowType(source, capped);
    if (geometry) volume->SetMesh(geometry, type);
    else geometry = volume->InitShadowFromGeometry(name, type, count, chunks, materials, influence, instance,
                                                   animation, forceZFail);
}

void __cdecl ShadowVolumeGenerator::Remove(Light* source)
{
    ShadowGenerator::Remove(source);
    if (shadows.First() == shadows.End() && geometry) {
        geometry->ReleaseReference();
        geometry = nullptr;
    }
}

void __cdecl ShadowVolumeGenerator::Render(Display* display, ViewPort& port, const Sphere& bounds,
                                          const Matrix4& matrix, unsigned count, ShadowChunks& chunks,
                                          ShadowMaterials& materials, bool update)
{
    const auto frame = kernel->GetDisplay()->GetCurrentFrame();
    for (auto i = shadows.First(); i != shadows.End(); ++i) {
        auto* volume = static_cast<ShadowVolume*>(*i);
        if (volume->CheckVisibility(port.GetCamera(), bounds, frame))
            volume->Render(display, port, bounds, matrix, count, chunks, materials, update);
    }
}

void __cdecl ShadowVolumeGenerator::UpdateGeometry(const PString& name, unsigned count, ShadowChunks& chunks,
                                                  ShadowMaterials& materials, InfluenceMesh* influence,
                                                  const ObsoleteDynamicIndexedMeshInstance* instance,
                                                  AnimatedShadow animation, bool capped, bool forceZFail)
{
    animation = ShadowTypes::CheckHWAnimation(animation, nullptr);
    if (geometry) {
        geometry->ReleaseReference();
        geometry = nullptr;
    }
    auto i = shadows.First();
    if (i == shadows.End()) return;
    auto* first = static_cast<ShadowVolume*>(*i);
    geometry = first->InitShadowFromGeometry(name, GetShadowType(first->GetLight(), capped), count, chunks,
                                             materials, influence, instance, animation, forceZFail);
    for (++i; i != shadows.End(); ++i)
        static_cast<ShadowVolume*>(*i)->SetMesh(geometry, GetShadowType((*i)->GetLight(), capped));
}

void __cdecl ShadowVolumeGenerator::SetShadowVolumeGeom(ShadowVolumeGeom* value, bool capped)
{
    if (geometry) geometry->ReleaseReference();
    geometry = value;
    geometry->AddReference();
    for (auto i = shadows.First(); i != shadows.End(); ++i)
        static_cast<ShadowVolume*>(*i)->SetMesh(value, GetShadowType((*i)->GetLight(), capped));
}

ShadowVolumeGeom* __cdecl ShadowVolumeGenerator::GetShadowVolumeGeom() const { return geometry; }

ShadowVolumeGeom* __cdecl ShadowVolumeGenerator::BuildShadowVolumeGeom(
    const PString& name, unsigned count, ShadowChunks& chunks, ShadowMaterials& materials, InfluenceMesh* influence,
    const ObsoleteDynamicIndexedMeshInstance* instance, float height, AnimatedShadow animation, bool forceZFail,
    bool forceBuild)
{
    if (!volumeShadowsSupported && !forceBuild) return nullptr;
    ShadowVolume volume(kernel, nullptr, height);
    return volume.InitShadowFromGeometry(name, static_cast<ShadowType>(0), count, chunks, materials, influence,
                                         instance, animation, forceZFail);
}

bool __cdecl ShadowVolumeGenerator::UpdateVisibility(const Camera* camera, const Sphere& bounds) const
{
    const auto frame = kernel->GetDisplay()->GetCurrentFrame();
    length = 0;
    bool visible = false;
    for (auto i = shadows.First(); i != shadows.End(); ++i) {
        auto* volume = static_cast<ShadowVolume*>(*i);
        visible |= volume->CheckVisibility(camera, bounds, frame);
        const float distance = volume->GetShadowLength();
        if (distance > length) length = distance;
    }
    return visible;
}

void __cdecl ShadowVolumeGenerator::SetMinimumHeight(float value)
{
    for (auto i = shadows.First(); i != shadows.End(); ++i) static_cast<ShadowVolume*>(*i)->SetMinimumHeight(value);
}

float __cdecl ShadowVolumeGenerator::GetShadowLength() const { return length; }

template <class T>
static void DropReferences(AutoReferenceArray<AutoReference<T>>& array)
{
    auto* block = array.block;
    if (block && !--block->refs) {
        for (unsigned i = 0; i < block->count; ++i) block->data[i].~AutoReference<T>();
        Alloc::Delete(block);
    }
    array.block = nullptr;
}

template <class T>
ShadowReferences<T>::~ShadowReferences() { DropReferences<T>(*this); }

template <class T>
void ShadowReferences<T>::Share(const AutoReferenceArray<AutoReference<T>>& other)
{
    if (this->block == other.block) return;
    DropReferences<T>(*this);
    this->block = other.block;
    if (this->block) ++this->block->refs;
}

ShadowCaster::ShadowCaster(const PString& shadowName, float height, RenderKernel* kernel, const Particle* particle,
                           bool lighting, AnimatedShadow mode, bool cap)
    : name(shadowName), occluder(particle), count(0), minimumHeight(height),
      animation(ShadowTypes::CheckHWAnimation(mode, kernel)), influence(nullptr), calculateLighting(lighting),
      capped(cap), forceZFail(false), generator(kernel) {}

ShadowCaster::ShadowCaster(const ShadowCaster& other)
    : LightTarget(other), name(other.name), occluder(other.occluder), count(other.count), chunks(other.chunks),
      materials(other.materials), minimumHeight(CopyFloat(other.minimumHeight)), animation(other.animation),
      influence(other.influence), calculateLighting(other.calculateLighting), capped(other.capped),
      forceZFail(other.forceZFail), generator(other.generator) {}

ShadowCaster& ShadowCaster::operator=(const ShadowCaster& other)
{
    LightTarget::operator=(other);
    name = other.name;
    occluder = other.occluder;
    count = other.count;
    chunks.Share(other.chunks);
    materials.Share(other.materials);
    minimumHeight = CopyFloat(other.minimumHeight);
    animation = other.animation;
    influence = other.influence;
    calculateLighting = other.calculateLighting;
    capped = other.capped;
    forceZFail = other.forceZFail;
    generator = other.generator;
    return *this;
}

ShadowCaster::~ShadowCaster() = default;
LightTarget* __cdecl ShadowCaster::CreateInstance(const Particle* particle) const
{
    auto* instance = new ShadowCaster(name, minimumHeight, nullptr, particle, calculateLighting, animation, false);
    InitInstance(*instance);
    return instance;
}

void __cdecl ShadowCaster::InitInstance(ShadowCaster& instance) const
{
    if (!instance.occluder) instance.occluder = occluder;
    instance.name = name;
    instance.count = count;
    instance.chunks.Share(chunks);
    instance.materials.Share(materials);
    instance.generator = generator;
    instance.calculateLighting = calculateLighting;
    instance.minimumHeight = CopyFloat(minimumHeight);
    instance.animation = animation;
    instance.capped = capped;
    instance.forceZFail = forceZFail;
}

void __cdecl ShadowCaster::SetGeometry(unsigned size, ShadowChunks& geometry, ShadowMaterials& surfaces,
                                      InfluenceMesh* mesh, bool force)
{
    count = size;
    chunks.Share(geometry);
    materials.Share(surfaces);
    influence = mesh;
    forceZFail = force;
}

void __cdecl ShadowCaster::UpdateGeometry(unsigned size, ShadowChunks& geometry, ShadowMaterials& surfaces, bool force)
{
    ShadowCaster::SetGeometry(size, geometry, surfaces, influence, force);
    generator.UpdateGeometry(name, size, geometry, surfaces, influence, nullptr, animation, capped, force);
}

void __cdecl ShadowCaster::AddLight(Light* source)
{
    LightTarget::AddLight(source);
    if (CastsShadow(source))
        generator.Add(source, name, count, chunks, materials, influence, nullptr, minimumHeight, animation, capped,
                      forceZFail);
}

void __cdecl ShadowCaster::RemoveLight(Light* source)
{
    LightTarget::RemoveLight(source);
    if (CastsShadow(source)) generator.Remove(source);
}

void __cdecl ShadowCaster::UpdateLighting(Display* display, ViewPort& port, const Matrix4& matrix, bool force)
{
    if (calculateLighting && (updateLighting || force))
        CalculateLighting(display, port, matrix, count, chunks, materials);
    UpdateShadows(display, port, matrix, lights.First() != lights.End() && (updateLighting || force));
    updateLighting = false;
}

void __cdecl ShadowCaster::UpdateShadows(Display* display, ViewPort& port, const Matrix4& matrix, bool update)
{
    if (count) generator.Render(display, port, occluder->GetGlobalBoundingSphere(true), matrix, count, chunks,
                                materials, update);
}

void __cdecl ShadowCaster::UpdateSingleLight(Display* display, ViewPort& port, const Matrix4& matrix, Light* source)
{
    if (count) generator.UpdateSingleLight(display, port, occluder->GetGlobalBoundingSphere(true), matrix, source,
                                          count, chunks, materials);
}

bool __cdecl ShadowCaster::UpdateVisibility(const Camera* camera) const
{
    return generator.UpdateVisibility(camera, occluder->GetGlobalBoundingSphere(true));
}

ShadowVolumeGenerator* __cdecl ShadowCaster::GetShadowVolumeGenerator() { return &generator; }
const PString& __cdecl ShadowCaster::GetShadowName() const { return name; }
const Particle* __cdecl ShadowCaster::GetOccluder() const { return occluder; }
void __cdecl ShadowCaster::SetOccluder(const Particle* particle) { occluder = particle; }
void __cdecl ShadowCaster::SetMinimumHeight(float value) { minimumHeight = value; }
float __cdecl ShadowCaster::GetMinimumHeight() const { return minimumHeight; }
float __cdecl ShadowCaster::GetShadowLength() const { return generator.GetShadowLength(); }

}
