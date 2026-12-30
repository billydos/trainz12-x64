#include "ShadowVolumeGeom.h"

#include <jet/Render3DCoreSplines.h>

#include <climits>
#include <cstring>
#include <new>

namespace Jet {

StaticShadowArray<unsigned char> ShadowVolumeGeom::faceVisFlags;
StaticShadowArray<SVOrigExtIndices> ShadowVolumeGeom::volumeOrigExtIndices;
StaticShadowArray<SVEdge> ShadowVolumeGeom::tempEdges;
int ShadowVolumeGeom::numUniqueEdges;

template <class Element>
void StaticShadowArray<Element>::Resize(int size)
{
    if (size == count) return;
    Element* replacement = nullptr;
    if (size > 0) {
        const auto elements = static_cast<unsigned int>(size);
        const auto bytes = elements > UINT_MAX / sizeof(Element) ? UINT_MAX
                                                                : static_cast<unsigned int>(elements * sizeof(Element));
        if (void* storage = Alloc::New(bytes)) replacement = ::new (storage) Element[size];
    }
    if (data) Alloc::Delete(data);
    data = replacement;
    count = size;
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

}
