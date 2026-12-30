#include "ShadowScene.h"

#include "ShadowInfluenceMesh.h"
#include "ShadowPass.h"
#include "VolumeMesh.h"

#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreLights.h>
#include <jet/Render3DCoreMaterials.h>
#include <jet/RenderSystem.h>

#include <cfloat>
#include <climits>
#include <cstring>

namespace Jet {
namespace {

const Vector3& Position(const Light* source) { return VCall<const Vector3&>(source, 0x0c); }
const Vector3& Direction(const Light* source) { return VCall<const Vector3&>(source, 0x14); }

Vector3 Scale(const Vector3& v, float scale) { return {v.x * scale, v.y * scale, v.z * scale}; }
Vector3 Difference(const Vector3& p, const Vector3& q) { return {p.x - q.x, p.y - q.y, p.z - q.z}; }
float LengthSquared(const Vector3& v) { return (v.x * v.x + v.y * v.y) + v.z * v.z; }
float Absolute(float v) { return v < 0 ? -v : v; }

void Store(float& destination, float value)
{
#if defined(_M_IX86)
    __asm {
        mov eax, destination
        fld value
        fstp dword ptr [eax]
    }
#else
    destination = value;
#endif
}

void CopyTransform(Matrix4& destination, const Matrix4& source)
{
    for (unsigned i = 0; i < 16; ++i) Store(destination.m[i], source.m[i]);
}

// 0x271a3 subtracts the unrounded x87 return, then compares before popping the stored length.
bool InRange(float range, float squaredDistance, float radius, float& length)
{
#if defined(_M_IX86)
    float (__cdecl* root)(float) = StdMath::Sqrt;
    float* output = &length;
    bool result;
    __asm {
        push squaredDistance
        call dword ptr [root]
        add esp, 4
        fsubr range
        fadd radius
        mov eax, output
        fst dword ptr [eax]
        fldz
        fcomip st, st(1)
        fstp st(0)
        setb result
    }
    return result;
#else
    const double extent = (range - StdMath::Sqrt(static_cast<double>(squaredDistance))) + radius;
    length = static_cast<float>(extent);
    return !(extent <= 0);
#endif
}

template <class T>
T* Allocate(unsigned count)
{
    return static_cast<T*>(Alloc::New(count > UINT_MAX / sizeof(T) ? UINT_MAX : count * sizeof(T)));
}

template <class T, class Base>
const T& Item(const VertexItemPtr<T, Base>& stream, unsigned index)
{
    return *reinterpret_cast<const T*>(reinterpret_cast<const unsigned char*>(stream.data) + index * stream.stride);
}

bool Opaque(Material* material)
{
    if (!material) return false;
    const Texture* texture = material->GetTexture(1);
    return !texture || !texture->GetAlphaHint();
}

void AttachInfluences(ShadowVolumeGeom* geometry, InfluenceMesh* influence)
{
    auto* mesh = new ShadowInfluenceMesh;
    mesh->SetInfluenceMesh(influence, false);
    geometry->SetInfluenceMesh(mesh);
}

}

// The height parameter and SetMinimumHeight are both ignored in 61388 (0x24ef0, 0x21cf0).
ShadowVolume::ShadowVolume(RenderKernel* renderer, Light* source, float)
    : Shadow(source), kernel(renderer), geometry(nullptr), mesh(nullptr), minimumHeight(-FLT_MAX), length(200),
      visibleFrame(0), directional(true), visible(true), checkedFrame(0), checkedCamera(nullptr) {}

ShadowVolume::ShadowVolume(const ShadowVolume& other)
    : Shadow(other), kernel(other.kernel), geometry(other.geometry), mesh(other.mesh), transform(other.transform),
      visibleFrame(other.visibleFrame), directional(other.directional), visible(other.visible),
      checkedFrame(other.checkedFrame), checkedCamera(other.checkedCamera)
{
    Store(minimumHeight, other.minimumHeight);
    Store(length, other.length);
}

ShadowVolume& ShadowVolume::operator=(const ShadowVolume& other)
{
    Shadow::operator=(other);
    kernel = other.kernel;
    geometry = other.geometry;
    mesh = other.mesh;
    CopyTransform(transform, other.transform);
    Store(minimumHeight, other.minimumHeight);
    Store(length, other.length);
    visibleFrame = other.visibleFrame;
    directional = other.directional;
    visible = other.visible;
    checkedFrame = other.checkedFrame;
    checkedCamera = other.checkedCamera;
    return *this;
}

ShadowVolume::~ShadowVolume()
{
    delete mesh;
    mesh = nullptr;
    if (geometry) geometry->ReleaseReference();
}

void __cdecl ShadowVolume::SetMinimumHeight(float) {}
float __cdecl ShadowVolume::GetMinimumHeight() const { return minimumHeight; }
float __cdecl ShadowVolume::GetShadowLength() const { return length; }

void __cdecl ShadowVolume::SetShadowVolume(ShadowVolumeGeom* value, ShadowType type)
{
    if (type != 0) {
        delete mesh;
        mesh = nullptr;
        mesh = new VolumeMesh(kernel, type, value->GetAnimatedShadowType());
    }
    if (geometry) geometry->ReleaseReference();
    geometry = value;
    if (value) value->AddReference();
}

void __cdecl ShadowVolume::SetMesh(ShadowVolumeGeom* value, ShadowType type) { SetShadowVolume(value, type); }

ShadowVolumeGeom* __cdecl ShadowVolume::InitShadowFromGeometry(
    const PString& name, ShadowType type, unsigned count, ShadowChunks& chunks, ShadowMaterials& materials,
    InfluenceMesh* influence, const ObsoleteDynamicIndexedMeshInstance*, AnimatedShadow animation, bool forceZFail)
{
    animation = ShadowTypes::CheckHWAnimation(animation, nullptr);
    if (geometry) {
        geometry->ReleaseReference();
        geometry = nullptr;
    }
    unsigned vertexCount = 0, indexCount = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (!Opaque(materials.Data()[i].Get())) continue;
        const auto* chunk = chunks.Data()[i].Get();
        vertexCount += chunk->GetNumVertices();
        indexCount += chunk->GetNumIndices();
    }
    if (!vertexCount) return nullptr;

    const unsigned faceCount = indexCount / 3;
    auto* vertices = Allocate<Vector3>(vertexCount);
    auto* indices = Allocate<unsigned short>(indexCount);
    auto* faceNormals = Allocate<Vector3>(faceCount);
    auto* weights = animation == 2 ? Allocate<ShadowInfluenceData>(vertexCount) : nullptr;
    const bool software = animation == 1 && influence;
    float low = FLT_MAX, high = -FLT_MAX;
    unsigned vertex = 0, index = 0, face = 0;
    bool haveNormals = true;
    for (unsigned i = 0; i < count; ++i) {
        if (!Opaque(materials.Data()[i].Get())) continue;
        auto* chunk = chunks.Data()[i].Get();
        const auto positions = chunk->GetVector3Array(VIT_POSITION, 0);
        const auto normals = chunk->GetVector3Array(static_cast<VertexItemType>(4), 0);
        const auto boneWeights = chunk->GetUDwordArray(static_cast<VertexItemType>(9), 0);
        const auto boneIndices = chunk->GetUDwordArray(static_cast<VertexItemType>(10), 0);
        const auto* faces = chunk->GetFaceNormalArray();
        const auto* sourceIndices = chunk->GetIndexArray();
        const unsigned numVertices = chunk->GetNumVertices();
        const unsigned numIndices = chunk->GetNumIndices();
        const unsigned numFaces = chunk->GetNumFaceNormals();
        if (positions.data && sourceIndices) {
            const unsigned base = vertex;
            for (unsigned j = 0; j < numVertices; ++j, ++vertex) {
                if (weights) weights[vertex] = {Item(boneWeights, j), Item(boneIndices, j), Item(normals, j)};
                vertices[vertex] = Scale(Item(positions, j), 0.995f);
                const float z = vertices[vertex].z;
                if (z < low) low = z;
                if (z > high) high = z;
            }
            for (unsigned j = 0; j < numIndices; ++j)
                indices[index++] = static_cast<unsigned short>(sourceIndices[j] + base);
        }
        if (!faces) haveNormals = false;
        if (haveNormals) {
            std::memcpy(faceNormals + face, faces, numFaces * sizeof(Vector3));
            face += numFaces;
        }
    }

    auto* result = new ShadowVolumeGeom(name);
    if (!haveNormals) {
        if (faceNormals) Alloc::Delete(faceNormals);
        faceNormals = nullptr;
    }
    // Hardware needs the mesh during Init. Software attaches it afterwards to the final vertex array.
    if (animation == 2) AttachInfluences(result, influence);
    result->Init(kernel, vertices, vertexCount, weights, indices, indexCount, faceNormals, faceCount,
                 animation, forceZFail, true);
    if (software) AttachInfluences(result, influence);
    SetShadowVolume(result, type);
    result->SetHeight(low == FLT_MAX || low == high ? 5.0f : (high - low) + 0.1f);
    return result;
}

bool __cdecl ShadowVolume::CheckVisibility(const Camera* camera, const Sphere& bounds, unsigned long frame) const
{
    if (camera == checkedCamera && frame == checkedFrame) return visible;
    checkedFrame = frame;
    checkedCamera = camera;
    const float radius = bounds.radius;
    const float range = light->GetRange();
    const Vector3 offset = Difference(Position(light), bounds.center);
    if (!InRange(range, LengthSquared(offset), radius, length)) return visible = false;
    if (!(length < 500.0f)) length = 500.0f;
    Vector3 extrusion = Scale(Direction(light), length);
    const bool vertical = !(Absolute(Direction(light).z) < 0.99f);
    const float y = vertical ? 1.0f : 0.0f;
    const float z = vertical ? 0.0f : 1.0f;
    const auto& d = Direction(light);
    Vector3 side{d.y * z - d.z * y, d.z * 0.0f - d.x * z, d.x * y - d.y * 0.0f};
    const volatile float inverse = StdMath::InvSqrt(LengthSquared(side));
    side = Scale(side, inverse);
    const auto& axis = Direction(light);
    const float top = Absolute(axis.y * side.x - axis.x * side.y) * radius + bounds.center.z;
    if (top + extrusion.z < minimumHeight) {
        const float distance = (minimumHeight - top) / Direction(light).z;
        if (distance > 0) {
            length = distance + radius;
            extrusion = Scale(Direction(light), distance);
        }
    }
    const Plane* frustum = camera->GetFrustum();
    const auto& center = bounds.center;
    for (int i = 0; i < 6; ++i) {
        const Vector3& n = frustum[i].normal;
        const float start = ((n.z * center.z + n.x * center.x) + n.y * center.y) - frustum[i].d;
        if (start <= -radius) {
            const float end = ((n.z * extrusion.z + n.y * extrusion.y) + n.x * extrusion.x) + start;
            if (end <= -radius) return visible = false;
        }
    }
    visibleFrame = frame;
    return visible = true;
}

bool __cdecl ShadowVolume::Clip3D(Plane* planes, int count, const Vector3& center, float radius) const
{
    int i = 0;
    do {
        if (planes[i].WhichSideSphere(center, radius) == BACK) return false;
    } while (++i < count);
    return true;
}

bool __cdecl ShadowVolume::DetermineAlgorithm(ViewPort& port, const Sphere& bounds) const
{
    if (geometry->GetForceZFail()) return false;
    Camera* camera = port.GetCamera();
    const auto& position = camera->GetPosition();
    const auto& rotation = camera->GetCachedOrientation();
    const float depth = -camera->GetNearClipDistance();
    const float width = camera->GetNearClipWidth() * 0.5f;
    const float height = camera->GetNearClipHeight() * 0.5f;
    Vector3 corners[4];
    // The four near-plane corners use different SSE groupings; keep the translation in its original place.
    auto component = [&](int column, float translation, float& tl, float& tr, float& br, float& bl) {
        const float left = rotation.m[column] * -width;
        const float right = rotation.m[column] * width + translation;
        const float top = rotation.m[column + 3] * height;
        const float bottom = -height * rotation.m[column + 3];
        const float forward = depth * rotation.m[column + 6];
        tl = ((left + forward) + top) + translation;
        tr = (forward + right) + top;
        br = (forward + bottom) + right;
        bl = ((left + forward) + bottom) + translation;
    };
    component(0, position.x, corners[0].x, corners[1].x, corners[2].x, corners[3].x);
    component(1, position.y, corners[0].y, corners[1].y, corners[2].y, corners[3].y);
    component(2, position.z, corners[0].z, corners[1].z, corners[2].z, corners[3].z);

    Plane sides[4];
    const auto& nearPlane = camera->GetFrustum()[0];
    const Vector3 direction = light->GetLightType() == 3 ? Direction(light) : Difference(position, Position(light));
    const auto side = nearPlane.WhichSideSphere(bounds.center, bounds.radius);
    const Vector3& n = nearPlane.normal;
    const float facing = (n.y * direction.y + n.z * direction.z) + n.x * direction.x;
    if ((facing > 0 && side == FRONT) || (facing < 0 && side == BACK)) return true;

    const Vector3* point = light->GetLightType() == 3 ? nullptr : &Position(light);
    for (int i = 0; i < 4; ++i) {
        const Vector3& v = corners[i];
        const Vector3 apex = point ? *point : Vector3{v.x + direction.x, direction.y + v.y, direction.z + v.z};
        sides[i] = Plane(v, corners[(i + 1) & 3], apex);
    }
    for (auto& plane : sides) plane.Normalize();
    return !Clip3D(sides, 4, bounds.center, bounds.radius);
}

void __cdecl ShadowVolume::UpdateShadow(Display*, ViewPort& port, const Sphere& bounds, const Matrix4& matrix,
                                       unsigned count, ShadowChunks&, ShadowMaterials&, float distance, bool pass)
{
    if (!count || !geometry) return;
    auto* parallel = dynamic_cast<ParallelLight*>(light);
    if (!parallel) return;
    const auto& view = port.GetCamera()->GetViewTransform();
    const auto& direction = Direction(parallel);
    Matrix3 local;
    for (int i = 0; i < 3; ++i) {
        const float* row = view.m + 4 * i;
        for (int j = 0; j < 3; ++j) {
            const float* axis = matrix.m + 4 * j;
            local.m[3 * i + j] = (row[0] * axis[0] + row[1] * axis[1]) + row[2] * axis[2];
        }
    }
    const auto* m = local.m;
    const Vector3 transformed{(m[3] * direction.y + m[6] * direction.z) + m[0] * direction.x,
                              (m[1] * direction.x + m[4] * direction.y) + m[7] * direction.z,
                              (m[2] * direction.x + m[5] * direction.y) + m[8] * direction.z};
    geometry->CalcShadowVolume(*mesh, bounds, transformed, Direction(parallel), minimumHeight, distance,
                               pass, directional);
}

void __cdecl ShadowVolume::Render(Display* display, ViewPort& port, const Sphere& bounds, const Matrix4& matrix,
                                 unsigned count, ShadowChunks& chunks, ShadowMaterials& materials, bool update)
{
    if (!geometry || (visibleFrame && visibleFrame != display->GetCurrentFrame())) return;
    const bool pass = DetermineAlgorithm(port, bounds);
    if (update) mesh->ClearIndexDataValid();
    if (update || !mesh->GetRenderDataValid(pass))
        UpdateShadow(display, port, bounds, matrix, count, chunks, materials, length, pass);
    else mesh->UseAlgorithm(pass);
    viewport = &port;
    if (mesh) {
        CopyTransform(transform, matrix);
        ShadowCache::AddToCache(this);
    }
}

void __cdecl ShadowVolume::RenderShadowFromCache(Display* display, ViewPort& port)
{
    if (mesh) mesh->Render(display, port, transform, geometry);
}

}
