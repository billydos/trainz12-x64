#include "ShadowVolumeGeom.h"
#include "ShadowInfluenceMesh.h"
#include "ShadowPass.h"
#include "VolumeMesh.h"

#include <jet/Render3DCoreGeometry.h>
#include <jet/Render3DCoreSplines.h>
#include <jet/RenderSystem.h>

namespace Jet {

bool ShadowVolumeGeom::supportChecked;
bool ShadowVolumeGeom::vertexProgramSupport;
unsigned int ShadowVolumeGeom::tempReferenceCount;
FastDynamicArray<ShadowVolumeGeomObserver*> ShadowVolumeGeom::observers;
StaticShadowArray<unsigned int> ShadowVolumeGeom::tempIndexes;
StaticShadowArray<unsigned int> ShadowVolumeGeom::tempRemap;
StaticShadowArray<unsigned char> ShadowVolumeGeom::faceVisFlags;
StaticShadowArray<SVOrigExtIndices> ShadowVolumeGeom::volumeOrigExtIndices;
StaticShadowArray<SVEdge> ShadowVolumeGeom::tempEdges;
StaticShadowArray<SVFace> ShadowVolumeGeom::tempFaces;
StaticShadowArray<SVFaceEdge> ShadowVolumeGeom::faceEdges;
StaticShadowArray<SVFaceRemap> ShadowVolumeGeom::faceRemaps;
StaticShadowArray<unsigned int> ShadowVolumeGeom::tempFaceMap;
StaticShadowArray<Vector3> ShadowVolumeGeom::tempVerts;
StaticShadowArray<ShadowInfluenceData> ShadowVolumeGeom::tempWeights;
int ShadowVolumeGeom::numUniqueEdges;

StaticBufferData::~StaticBufferData()
{
    if (data) Alloc::Delete(data);
    data = nullptr;
    if (handle) handle->ReleaseReference();
}

ShadowVolumeGeom::ShadowVolumeGeom(const PString& shadowName)
    : name(shadowName), kernel(nullptr), buffer(nullptr), influenceMesh(nullptr), animation(),
      splitCount(0), height(0), forceZFail(false)
{
    ++tempReferenceCount;
    for (auto it = observers.First(); it != observers.End(); ++it) (*it)->Created(this);
}

ShadowVolumeGeom::~ShadowVolumeGeom()
{
    for (auto it = observers.First(); it != observers.End(); ++it) (*it)->Destroyed(this);
    Destroy();
}

void ShadowVolumeGeom::ClearGeometry()
{
    vertices.Resize(0);
    weights.Resize(0);
    faces.Resize(0);
    edges.Resize(0);
    normals.Resize(0);
}

void __cdecl ShadowVolumeGeom::Destroy()
{
    if (buffer) buffer->ReleaseReference();
    ClearGeometry();
    origin = {0, 0, 0};
    if (influenceMesh) influenceMesh->ReleaseReference();
    if (!--tempReferenceCount) {
        tempVerts.Resize(0);
        tempWeights.Resize(0);
        tempIndexes.Resize(0);
        tempRemap.Resize(0);
    }
}

void __cdecl ShadowVolumeGeom::AddObserver(ShadowVolumeGeomObserver* observer)
{
    observers.AddUnique(observer);
}

void __cdecl ShadowVolumeGeom::RemoveObserver(ShadowVolumeGeomObserver* observer)
{
    auto it = observers.Find(observer);
    if (it != observers.End()) observers.Remove(it);
}

void __cdecl ShadowVolumeGeom::SetInfluenceMesh(ShadowInfluenceMesh* mesh)
{
    influenceMesh = mesh;
    if (vertices.count) mesh->SetGeometryChunk(new ShadowSWChunk(vertices.data, vertices.count));
}

StaticShadowArray<unsigned int>& __cdecl ShadowVolumeGeom::GetRemapArray() { return tempRemap; }

const PString& __cdecl ShadowVolumeGeom::GetShadowName() const { return name; }
AnimatedShadow __cdecl ShadowVolumeGeom::GetAnimatedShadowType() const { return animation; }
ShadowInfluenceMesh* __cdecl ShadowVolumeGeom::GetInfluenceMesh() const { return influenceMesh; }
void __cdecl ShadowVolumeGeom::SetForceZFail(bool value) { forceZFail = value; }
bool __cdecl ShadowVolumeGeom::GetForceZFail() const { return forceZFail; }
void __cdecl ShadowVolumeGeom::SetHeight(float value) { height = value; }
float __cdecl ShadowVolumeGeom::GetHeight() const { return height; }

void __cdecl ShadowVolumeGeom::CalcOrigin()
{
    using namespace SplinesDetail;
    origin = {0, 0, 0};
    for (int index = 0; index < vertices.count; ++index) {
        const Vector3& vertex = vertices.data[index];
        origin.x = Add(origin.x, vertex.x);
        origin.y = Add(vertex.y, origin.y);
        origin.z = Add(vertex.z, origin.z);
    }
    const float scale = Div(1.0f, static_cast<float>(vertices.count));
    origin = {Mul(scale, origin.x), Mul(origin.y, scale), Mul(origin.z, scale)};
}

void __cdecl ShadowVolumeGeom::CalcTriNormalNotUnitLength(const Vector3& first, const Vector3& second,
                                                        const Vector3& third, Vector3& normal)
{
    using namespace SplinesDetail;
    const Vector3 left{Sub(second.x, first.x), Sub(second.y, first.y), Sub(second.z, first.z)};
    const Vector3 right{Sub(third.x, first.x), Sub(third.y, first.y), Sub(third.z, first.z)};
    normal = {Sub(Mul(right.z, left.y), Mul(right.y, left.z)),
              Sub(Mul(right.x, left.z), Mul(right.z, left.x)),
              Sub(Mul(right.y, left.x), Mul(right.x, left.y))};
}

void __cdecl ShadowVolumeGeom::CalcFaceNormals()
{
    for (int index = 0; index < faces.count; ++index) {
        const auto* triangle = faces.data[index].vertices;
        CalcTriNormalNotUnitLength(vertices.data[triangle[0]], vertices.data[triangle[1]],
                                   vertices.data[triangle[2]], normals.data[index]);
    }
}

void __cdecl ShadowVolumeGeom::CalcFaceVisFlags(bool directional, int count, const Vector3& position,
                                             const Vector3& direction)
{
    if (count > faceVisFlags.count) faceVisFlags.Resize(count);
    for (int index = 0; index < faces.count; ++index) {
        const Vector3& normal = normals.data[index];
        if (directional) {
            const float dot = (normal.y * direction.y + normal.z * direction.z) + normal.x * direction.x;
            faceVisFlags.data[index] = !(dot >= 0.0f);
        } else {
            const Vector3& start = vertices.data[faces.data[index].vertices[0]];
            const float dot = (normal.z * (position.z - start.z) + normal.y * (position.y - start.y))
                            + normal.x * (position.x - start.x);
            faceVisFlags.data[index] = !(0.0f >= dot);
        }
    }
}

void __cdecl ShadowVolumeGeom::CalcExtensionVec(const Vector3& light, const Vector3& vertex,
                                             Vector3& extension, float distance)
{
    using namespace SplinesDetail;
    extension = {Sub(vertex.x, light.x), Sub(vertex.y, light.y), Sub(vertex.z, light.z)};
    const float squared = Add(Add(Mul(extension.x, extension.x), Mul(extension.y, extension.y)),
                              Mul(extension.z, extension.z));
    const volatile float inverse = StdMath::InvSqrt(squared);
    extension.x = Mul(Mul(extension.x, inverse), distance);
    extension.y = Mul(Mul(extension.y, inverse), distance);
    extension.z = Mul(Mul(extension.z, inverse), distance);
}

void __cdecl ShadowVolumeGeom::ResetVolumeOrigExtIndexArray(int count)
{
    if (count > volumeOrigExtIndices.count) volumeOrigExtIndices.Resize(count);
    for (int index = 0; index < count; ++index) volumeOrigExtIndices.data[index].index = -1;
}

void __cdecl ShadowVolumeGeom::BeginEdgeConstruction()
{
    numUniqueEdges = 0;
    tempEdges.Resize(3 * faces.count);
    splitCount = 0;
}

int __cdecl ShadowVolumeGeom::AddUniqueEdge(unsigned short start, unsigned short end, int face, bool split)
{
    for (int index = 0; index < numUniqueEdges; ++index) {
        SVEdge& edge = tempEdges.data[index];
        if (!(edge.start == start && edge.end == end) && !(edge.start == end && edge.end == start)) continue;
        if (edge.secondFace < 0 && !edge.split) {
            edge.secondFace = face;
            return index;
        }
        if (!split) return -1;
        edge.split = true;
        ++splitCount;
        if (edge.secondFace >= 0) {
            const auto* triangle = faces.data[edge.secondFace].vertices;
            SVEdge& previous = tempEdges.data[numUniqueEdges++];
            previous.split = true;
            previous.firstFace = edge.secondFace;
            previous.start = previous.end = 0;
            for (int corner = 0; corner < 3; ++corner) {
                if (triangle[corner] != start) continue;
                const bool forward = triangle[(corner + 1) % 3] == end;
                previous.start = forward ? start : end;
                previous.end = forward ? end : start;
                break;
            }
            ++splitCount;
            edge.secondFace = -1;
        }
        SVEdge& current = tempEdges.data[numUniqueEdges++];
        current.split = true;
        current.start = start;
        current.end = end;
        current.firstFace = face;
        return -1;
    }
    SVEdge& edge = tempEdges.data[numUniqueEdges];
    edge.start = start;
    edge.end = end;
    edge.firstFace = face;
    return numUniqueEdges++;
}

void __cdecl ShadowVolumeGeom::EndEdgeConstruction()
{
    edges.Resize(numUniqueEdges);
    if (numUniqueEdges) std::memcpy(edges.data, tempEdges.data, numUniqueEdges * sizeof(SVEdge));
    numUniqueEdges = 0;
    tempEdges.Resize(0);
}

void __cdecl ShadowVolumeGeom::ConstructEdgeList(StaticShadowArray<SVFaceEdge>* mapping)
{
    BeginEdgeConstruction();
    for (int index = 0; index < faces.count; ++index) {
        const auto* triangle = faces.data[index].vertices;
        SVFaceEdge links;
        for (int corner = 0; corner < 3; ++corner) {
            links.edges[corner] = AddUniqueEdge(triangle[corner], triangle[(corner + 1) % 3], index, !mapping);
        }
        if (mapping) mapping->data[index] = links;
    }
    EndEdgeConstruction();
}

namespace {

void CopyShadowVector(Vector3& destination, const Vector3& source)
{
    GeometryChunkDetail::CopyNormalX87(&destination, reinterpret_cast<const unsigned char*>(&source));
}

void CopyInfluence(ShadowInfluenceData& destination, const ShadowInfluenceData& source)
{
    destination.packedWeights = source.packedWeights;
    destination.packedIndices = source.packedIndices;
    CopyShadowVector(destination.normal, source.normal);
}

Vector3 ExtrusionNormal(const Vector3& first, const Vector3& second, const Vector3& third)
{
    using namespace SplinesDetail;
    const Vector3 left{Sub(second.x, first.x), Sub(second.y, first.y), Sub(second.z, first.z)};
    const Vector3 right{Sub(third.x, first.x), Sub(third.y, first.y), Sub(third.z, first.z)};
    const Vector3 normal{Sub(Mul(left.y, right.z), Mul(left.z, right.y)),
                         Sub(Mul(left.z, right.x), Mul(right.z, left.x)),
                         Sub(Mul(right.y, left.x), Mul(left.y, right.x))};
    const float squared = Add(Add(Mul(normal.x, normal.x), Mul(normal.z, normal.z)), Mul(normal.y, normal.y));
    const volatile float inverse = StdMath::InvSqrt(squared);
    return {Mul(normal.x, inverse), Mul(normal.y, inverse), Mul(normal.z, inverse)};
}

int ExtrusionCorner(const SVFace& face, const SVEdge& edge)
{
    if (edge.start == face.vertices[0]) return edge.end == face.vertices[1] ? 0 : 2;
    if (edge.start == face.vertices[1]) return edge.end == face.vertices[0] ? 0 : 1;
    return edge.end == face.vertices[0] ? 2 : 1;
}

}

void __cdecl ShadowVolumeGeom::BuildDegenerateExtrusionTriangles(int count)
{
    tempVerts.Resize(3 * count);
    tempWeights.Resize(3 * count);
    tempFaces.Resize(4 * count);
    faceEdges.Resize(count);
    faceRemaps.Resize(4 * count);
    tempFaceMap.Resize(count);
    ConstructEdgeList(&faceEdges);

    int outputCount = 0;
    int remapCount = 0;
    for (int index = 0; index < count; ++index) {
        const SVFace& face = faces.data[index];
        tempFaceMap.data[index] = outputCount;
        SVFace& cap = tempFaces.data[outputCount++];
        const int base = 3 * index;
        for (int corner = 0; corner < 3; ++corner) {
            const int source = face.vertices[corner];
            const int target = base + corner;
            cap.vertices[corner] = static_cast<unsigned short>(target);
            CopyInfluence(tempWeights.data[target], weights.data[source]);
            CopyShadowVector(tempVerts.data[target], vertices.data[source]);
        }
        const Vector3* triangle = tempVerts.data + base;
        const Vector3 normal = ExtrusionNormal(triangle[0], triangle[1], triangle[2]);
        for (int corner = 0; corner < 3; ++corner) tempWeights.data[base + corner].normal = normal;

        for (int edgeIndex : faceEdges.data[index].edges) {
            if (edgeIndex < 0) continue;
            const SVEdge& edge = edges.data[edgeIndex];
            const int adjacent = edge.firstFace == index ? edge.secondFace : edge.firstFace;
            if (adjacent < 0) continue;
            const int corner = ExtrusionCorner(face, edge);
            const auto* neighbor = faces.data[adjacent].vertices;
            const auto vertex = face.vertices[corner];
            const int match = neighbor[0] == vertex ? 0 : neighbor[1] == vertex ? 1 : 2;
            faceRemaps.data[remapCount++] = {outputCount, adjacent, match};
            tempFaces.data[outputCount++] = {{cap.vertices[(corner + 1) % 3], cap.vertices[corner], 0}};
        }
    }

    for (int index = 0; index < remapCount; ++index) {
        const SVFaceRemap& remap = faceRemaps.data[index];
        const SVFace& neighbor = tempFaces.data[tempFaceMap.data[remap.adjacentFace]];
        tempFaces.data[remap.outputFace].vertices[2] = neighbor.vertices[remap.adjacentCorner];
    }

    vertices.Take(tempVerts, 3 * count);
    weights.Take(tempWeights, 3 * count);
    faces.Take(tempFaces, outputCount);
    edges.Resize(0);
    faceEdges.Resize(0);
    faceRemaps.Resize(0);
    tempFaceMap.Resize(0);
}

namespace {

int ComparePosition(const Vector3& a, const Vector3& b)
{
    const auto compare = [](float delta) { return delta < -0.001f ? -1 : delta > 0.001f ? 1 : 0; };
    if (int x = compare(a.x - b.x)) return x;
    if (int y = compare(a.y - b.y)) return y;
    return compare(a.z - b.z);
}

// The tolerance does not define a strict ordering. Preserve Jet's partitioning and tie order:
// the first vertex of each welded group supplies its skin weights.
void SortPositions(unsigned* order, const Vector3* positions, int first, int last)
{
    const auto less = [positions](unsigned a, unsigned b) {
        return ComparePosition(positions[a], positions[b]) < 0;
    };
    while (last - first >= 10) {
        const int middle = (first + last) / 2;
        const unsigned a = order[first], b = order[middle], c = order[last];
        const unsigned pivot = less(a, b) ? (less(b, c) ? b : less(a, c) ? c : a)
                                           : (less(a, c) ? a : less(b, c) ? c : b);
        int left = first, right = last;
        for (;;) {
            while (less(order[left], pivot)) ++left;
            while (less(pivot, order[right])) --right;
            if (left >= right) break;
            std::swap(order[left++], order[right--]);
        }
        if (middle < left) {
            SortPositions(order, positions, left, last);
            last = left - 1;
        } else {
            SortPositions(order, positions, first, right);
            first = right + 1;
        }
    }
    for (int i = first + 1; i <= last; ++i) {
        const unsigned value = order[i];
        int j = i;
        while (j > first && less(value, order[j - 1])) {
            order[j] = order[j - 1];
            --j;
        }
        order[j] = value;
    }
}

void ReplaceWithBounds(Vector3* points, int count, unsigned short* indices)
{
    Vector3 low = points[0], high = low;
    for (int i = 1; i < count; ++i) {
        const auto& p = points[i];
        if (p.x < low.x) low.x = p.x;
        if (p.y < low.y) low.y = p.y;
        if (p.z < low.z) low.z = p.z;
        if (p.x > high.x) high.x = p.x;
        if (p.y > high.y) high.y = p.y;
        if (p.z > high.z) high.z = p.z;
    }
    for (int i = 0; i < 8; ++i)
        points[i] = {i & 4 ? high.x : low.x, i & 2 ? high.y : low.y, i & 1 ? high.z : low.z};
    constexpr unsigned short box[] = {1,0,2, 1,2,3, 4,5,7, 4,7,6, 2,0,4, 2,4,6,
                                       1,3,7, 1,7,5, 3,2,6, 3,6,7, 0,1,5, 0,5,4};
    std::memcpy(indices, box, sizeof(box));
}

}

void ShadowVolumeGeom::WeldVertices(bool withWeights)
{
    const int count = vertices.count;
    tempIndexes.Resize(count);
    for (int i = 0; i < count; ++i) tempIndexes.data[i] = i;
    SortPositions(tempIndexes.data, vertices.data, 0, count - 1);
    tempRemap.Resize(count);
    tempVerts.Resize(count);
    if (withWeights) tempWeights.Resize(count);
    int used = 0;
    for (int i = 0; i < count; ++i) {
        const unsigned source = tempIndexes.data[i];
        const auto& point = vertices.data[source];
        if (!used || ComparePosition(tempVerts.data[used - 1], point)) {
            CopyShadowVector(tempVerts.data[used], point);
            if (withWeights) CopyInfluence(tempWeights.data[used], weights.data[source]);
            ++used;
        }
        tempRemap.data[source] = used - 1;
    }
    vertices.Resize(used);
    if (used) std::memcpy(vertices.data, tempVerts.data, used * sizeof(Vector3));
    if (withWeights) {
        weights.Resize(used);
        if (used) std::memcpy(weights.data, tempWeights.data, used * sizeof(ShadowInfluenceData));
    }
}

void __cdecl ShadowVolumeGeom::Init(RenderKernel* renderKernel, Vector3* points, int vertexCount,
    ShadowInfluenceData* influences, unsigned short* indices, int indexCount, Vector3* faceNormals,
    int faceCount, AnimatedShadow animated, bool force, bool forward)
{
    if (indexCount > 12288 || vertexCount > 4096 || faceCount > 4096) {
        if (vertexCount < 8 || faceCount < 12 || indexCount < 36) return;
        ReplaceWithBounds(points, vertexCount, indices);
        vertexCount = 8;
        indexCount = 36;
        faceCount = 12;
    }
    if (!supportChecked) {
        vertexProgramSupport = ShadowTypes::GetShadowVertexProgramSupport(nullptr);
        supportChecked = true;
    }
    kernel = renderKernel;
    forceZFail = force;
    animation = ShadowTypes::CheckHWAnimation(animated, nullptr);
    vertices.Resize(0);
    vertices.data = points;
    vertices.count = vertexCount;
    if (influences) {
        weights.Resize(0);
        weights.data = influences;
        weights.count = vertexCount;
    }
    CalcOrigin();
    faces.Resize(indexCount / 3, true);
    if (animation != 1) WeldVertices(influences != nullptr);
    const int triangles = animation == 1 ? faceCount : indexCount / 3;
    for (int i = 0; i < triangles; ++i) {
        for (int j = 0; j < 3; ++j) {
            const auto v = indices[3 * i + j];
            faces.data[i].vertices[forward ? j : 2 - j] =
                animation == 1 ? v : static_cast<unsigned short>(tempRemap.data[v]);
        }
    }
    if (faceNormals) Alloc::Delete(faceNormals);
    if (animation == 2) {
        BuildDegenerateExtrusionTriangles(faceCount);
    } else {
        normals.Resize(faces.count);
        CalcFaceNormals();
        ConstructEdgeList(nullptr);
    }
    if (vertexProgramSupport) BuildBuffer();
    if (indices) Alloc::Delete(indices);
    for (auto it = observers.First(); it != observers.End(); ++it) (*it)->Initialized(this);
}

void ShadowVolumeGeom::BuildBuffer()
{
    buffer = new StaticBufferData;
    buffer->display = kernel->GetDisplay();
    const int count = animation == 2 ? vertices.count : 2 * vertices.count + 1;
    buffer->vertexCount = count;
    const int stride = animation == 2 ? 32 : 16;
    if (animation != 1) buffer->handle = VCall<StaticBuffer*>(buffer->display, 0x104, count, stride);
    buffer->data = Alloc::New(count * stride);
    if (animation == 2) {
        auto* packed = static_cast<PackedVertexPWb4IN*>(buffer->data);
        for (int i = 0; i < count; ++i) {
            struct PackedShadowVertex {
                Vector3 position;
                ShadowInfluenceData influence;
            } vertex;
            static_assert(sizeof(vertex) == sizeof(PackedVertexPWb4IN));
            CopyInfluence(vertex.influence, weights.data[i]);
            CopyShadowVector(vertex.position, vertices.data[i]);
            std::memcpy(packed[i].v, &vertex, sizeof(vertex));
        }
        auto* chunk = new ShadowHWChunk(packed, count);
        AutoReferenceArray<unsigned short> indices;
        indices.block = indices.Make(3 * faces.count);
        if (faces.count) std::memcpy(indices.Data(), faces.data, faces.count * sizeof(SVFace));
        chunk->SetIndexArray(indices);
        influenceMesh->SetGeometryChunk(chunk);
        ClearGeometry();
    } else {
        auto* pairs = static_cast<Vector4*>(buffer->data);
        for (int i = 0; i < vertices.count; ++i) {
            Vector3 p;
            CopyShadowVector(p, vertices.data[i]);
            pairs[2 * i] = {p.x, p.y, p.z, 1};
            pairs[2 * i + 1] = {p.x, p.y, p.z, 0};
        }
        pairs[count - 1] = {0, 0, 0, 0};
    }
}

namespace {

Vector3 Scale(const Vector3& v, float scale)
{
    return {v.x * scale, v.y * scale, v.z * scale};
}

Vector3 UnitDirection(Vector3 v, bool cap = false)
{
    // The inlined cap loop sums the squares in reverse order.
    const float squared = cap ? (v.z * v.z + v.y * v.y) + v.x * v.x
                              : (v.x * v.x + v.y * v.y) + v.z * v.z;
    const volatile float inverse = StdMath::InvSqrt(squared);
    return Scale(v, inverse);
}

template <class Emit>
void Silhouette(const StaticShadowArray<SVEdge>& edges, const unsigned char* visible, Emit emit)
{
    for (int i = 0; i < edges.count; ++i) {
        const auto& edge = edges.data[i];
        if (visible[edge.firstFace]) {
            if (edge.secondFace < 0 || !visible[edge.secondFace]) emit(edge.start, edge.end);
        } else if (edge.secondFace >= 0 && visible[edge.secondFace]) {
            emit(edge.end, edge.start);
        }
    }
}

}

void __cdecl ShadowVolumeGeom::CalcShadowVolume(VolumeMesh& mesh, const Sphere& sphere, const Vector3& light,
    const Vector3& apex, float minimumHeight, float distance, bool pass, bool cap)
{
    const bool directional = mesh.shadowType == 4 || mesh.shadowType == 3;
    const Vector3 direction = UnitDirection(directional ? light :
        Vector3{origin.x - light.x, origin.y - light.y, origin.z - light.z});
    if (influenceMesh && animation == 1) influenceMesh->UpdateInfluences(kernel->GetDisplay());
    if (animation == 2) {
        mesh.SetRenderData(pass, light, sphere, apex, buffer, minimumHeight, distance);
        return;
    }
    CalcFaceVisFlags(directional, faces.count, light, direction);
    if (vertexProgramSupport) {
        CalculateHardwareShadow(mesh, light, sphere, direction, apex, minimumHeight, distance, directional, pass, cap);
    } else {
        ResetVolumeOrigExtIndexArray(vertices.count);
        CalculateSoftwareShadow(mesh, light, sphere, direction, apex, minimumHeight, distance, directional, pass);
    }
}

void __cdecl ShadowVolumeGeom::CalculateHardwareShadow(VolumeMesh& mesh, const Vector3& light,
    const Sphere& sphere, const Vector3& direction, const Vector3& apex, float minimumHeight,
    float distance, bool directional, bool pass, bool cap)
{
    auto& indices = mesh.GetIndexArray(pass);
    indices.count = 0;
    const auto tip = static_cast<unsigned short>(buffer->vertexCount - 1);
    Silhouette(edges, faceVisFlags.data, [&](int first, int second) {
        const auto a = static_cast<unsigned short>(first * 2);
        const auto b = static_cast<unsigned short>(second * 2);
        if (!pass && !directional) {
            indices.Add(a);
            indices.Add(static_cast<unsigned short>(a + 1));
            indices.Add(static_cast<unsigned short>(b + 1));
            indices.Add(static_cast<unsigned short>(b + 1));
        } else {
            indices.Add(tip);
        }
        indices.Add(b);
        indices.Add(a);
    });
    if (!pass || cap) {
        for (int i = 0; i < faces.count; ++i) {
            if (!faceVisFlags.data[i]) continue;
            for (auto v : faces.data[i].vertices) indices.Add(static_cast<unsigned short>(2 * v));
        }
    }
    mesh.SetRenderData(pass, directional ? Scale(direction, 1000) : light,
                       sphere, apex, buffer, minimumHeight, distance);
}

void __cdecl ShadowVolumeGeom::CalculateSoftwareShadow(VolumeMesh& mesh, const Vector3& light,
    const Sphere& sphere, const Vector3& direction, const Vector3& apex, float minimumHeight,
    float distance, bool directional, bool pass)
{
    const Vector3 offset = Scale(apex, distance);
    mesh.vertices.Resize(2 * vertices.count, true);
    mesh.faces.Resize(2 * (edges.count + faces.count), true);
    mesh.vertexCount = mesh.faceCount = 0;
    const auto vertex = [&](unsigned short source, bool cap) {
        int& index = volumeOrigExtIndices.data[source].index;
        if (index < 0) {
            const auto& v = vertices.data[source];
            index = mesh.vertexCount;
            mesh.vertices.data[mesh.vertexCount++] = v;
            const auto delta = directional ? offset :
                Scale(UnitDirection({v.x - light.x, v.y - light.y, v.z - light.z}, cap), distance);
            mesh.vertices.data[mesh.vertexCount++] = {v.x + delta.x, v.y + delta.y, v.z + delta.z};
        }
        return static_cast<unsigned short>(index);
    };
    Silhouette(edges, faceVisFlags.data, [&](unsigned short first, unsigned short second) {
        const auto a = vertex(first, false);
        const auto b = vertex(second, false);
        const auto extended = static_cast<unsigned short>(b + 1);
        mesh.faces.data[mesh.faceCount++] = {{a, static_cast<unsigned short>(a + 1), extended}};
        mesh.faces.data[mesh.faceCount++] = {{extended, b, a}};
    });
    mesh.capVertexCount = mesh.vertexCount;
    mesh.capCount = mesh.faceCount;
    for (int i = 0; i < faces.count; ++i) {
        if (faceVisFlags.data[i]) continue;
        auto& face = mesh.faces.data[mesh.faceCount++];
        for (int j = 0; j < 3; ++j)
            face.vertices[j] = static_cast<unsigned short>(vertex(faces.data[i].vertices[j], true) + 1);
    }
    mesh.SetRenderData(pass, directional ? Scale(direction, 9999999) : light,
                       sphere, apex, buffer, minimumHeight, distance);
}

}
