#include "ShadowVolumeGeom.h"

#include <jet/Render3DCoreGeometry.h>
#include <jet/Render3DCoreSplines.h>

#include <climits>
#include <cstring>
#include <new>
#include <utility>

namespace Jet {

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

template <class Element>
void StaticShadowArray<Element>::Resize(int size, bool preserve)
{
    if (size == count) return;
    Element* replacement = nullptr;
    if (size > 0) {
        const auto elements = static_cast<unsigned int>(size);
        const auto bytes = elements > UINT_MAX / sizeof(Element) ? UINT_MAX
                                                                : static_cast<unsigned int>(elements * sizeof(Element));
        if (void* storage = Alloc::New(bytes)) replacement = ::new (storage) Element[size];
    }
    if (preserve && replacement && data)
        std::memcpy(replacement, data, (size < count ? size : count) * sizeof(Element));
    if (data) Alloc::Delete(data);
    data = replacement;
    count = size;
}

template <class Element>
void StaticShadowArray<Element>::Take(StaticShadowArray& source, int used)
{
    if (data) Alloc::Delete(data);
    data = std::exchange(source.data, nullptr);
    count = std::exchange(source.count, 0);
    if (used > 0 && used < count) Resize(used, true);
}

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
            const auto& influence = weights.data[source];
            auto& output = tempWeights.data[target];
            output.packedWeights = influence.packedWeights;
            output.packedIndices = influence.packedIndices;
            CopyShadowVector(output.normal, influence.normal);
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

}
