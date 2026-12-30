#include "Decal.h"

namespace Jet {
namespace {

template <class T, class Base>
T& At(VertexItemPtr<T, Base> view, unsigned i)
{
    return *reinterpret_cast<T*>(reinterpret_cast<char*>(view.data) + view.stride * i);
}

Vector3 Difference(const Vector3& a, const Vector3& b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

Vector3 Cross(const Vector3& a, const Vector3& b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

Vector3 Scale(const Vector3& v, float scale)
{
    return {v.x * scale, v.y * scale, v.z * scale};
}

Vector3 Unit(const Vector3& v)
{
    // 0x2e10 rounds the two x87 Newton iterations before the three SSE products.
    volatile float inverse = StdMath::InvSqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return Scale(v, inverse);
}

void SetQuadUV(GeometryChunk& chunk)
{
    auto uv = chunk.GetVector2Array(static_cast<VertexItemType>(15), 0);
    if (!uv.data) return;
    At(uv, 3) = {0, 0};
    At(uv, 2) = {1, 0};
    At(uv, 1) = {1, 1};
    At(uv, 0) = {0, 1};
}

// Slot 41 returns a nullable address even though the exported type is a reference.
__declspec(noinline) VertexType* StreamType(GeometryChunk* chunk)
{
    return const_cast<VertexType*>(&chunk->GetVertexType(0));
}

void SetFormat(GeometryChunk* chunk, Display* display, GeometryChunk* source)
{
    chunk->SetVertexType(display, chunk->GetVertexTypeID(0), 0);
    if (!StreamType(chunk) && StreamType(source)) chunk->SetVertexType(StreamType(source), 0);
}

}  // namespace

void __cdecl Decal::AlignGeometryToPoints(const Vector3& a, const Vector3& b, const Vector3& c)
{
    if (!geometry.Get()) return;
    const Vector3 edge = Difference(a, b);
    const Vector3 normal = Unit(Cross(edge, Difference(b, c)));
    const Vector3 tangent = Unit(edge);
    AlignGeometryToNormals(tangent, Unit(Cross(normal, tangent)), normal);
}

void __cdecl Decal::AlignGeometryToNormals(const Vector3& a, const Vector3& b, const Vector3& c)
{
    GeometryChunk* chunk = geometry.Get();
    if (!chunk) return;
    const Vector3 x = b, y = a, z = c;
    auto vertices = chunk->GetVector3Array(VIT_POSITION, 0);
    const unsigned count = chunk->GetNumVertices();
    for (unsigned i = 0; i < count; ++i) {
        Vector3& v = At(vertices, i);
        v = {v.z * z.x + v.y * y.x + v.x * x.x,
             v.z * z.y + v.x * x.y + v.y * y.y,
             v.x * x.z + v.z * z.z + v.y * y.z};
    }
    chunk->SetVertexDataDirty(true, 0, 0);
}

void __cdecl Decal::MoveGeometry(const Vector3& delta)
{
    GeometryChunk* chunk = geometry.Get();
    if (!chunk) return;
    auto vertices = chunk->GetVector3Array(VIT_POSITION, 0);
    const unsigned count = chunk->GetNumVertices();
    for (unsigned i = 0; i < count; ++i) {
        Vector3& v = At(vertices, i);
        v.x = delta.x + v.x;
        v.y = delta.y + v.y;
        v.z += delta.z;
    }
    chunk->SetVertexDataDirty(true, 0, 0);
}

void __cdecl Decal::NormalizeChunk(GeometryChunk* chunk) const
{
    auto normals = chunk->GetVector3Array(static_cast<VertexItemType>(4), 0);
    if (!normals.data) return;
    const unsigned count = chunk->GetNumVertices();
    for (unsigned i = 0; i < count; ++i) {
        Vector3& v = At(normals, i);
        const float x = v.x * v.x, y = v.y * v.y, z = v.z * v.z;
        // 0x2791 unrolls four at a time; the scalar tail at 0x2b54 sums y,z first.
        volatile float length = StdMath::Sqrt(i < (count & ~3u) ? x + y + z : y + z + x);
        v = length == 0 ? Vector3(1, 0, 0) : Scale(v, 1.0f / length);
    }
    geometry.Get()->SetVertexDataDirty(true, 0, 0);
}

void __cdecl Decal::SetupGeometryIndices(GeometryChunk* chunk) const
{
    auto* indices = chunk->GetIndexArray();
    if (!indices) return;
    const auto flags = chunk->GetFlags();
    if (!(flags & 4)) return;
    const unsigned count = chunk->GetNumIndices();
    unsigned short edge = 1;
    for (unsigned i = 0; i < count; i += 3) {
        indices[i] = 0;
        indices[i + 1] = edge;
        indices[i + 2] = ++edge;
    }
    if (!(flags & 0x100)) chunk->SetFlags(flags | 0x200);
}

bool __cdecl Decal::ClipGeometryToPlane(Plane plane, bool upload, GeometryChunkCreateHint* hint)
{
    GeometryChunk* source = geometry.Get();
    if (!source) return false;
    const unsigned count = source->GetNumVertices();
    auto* sides = static_cast<ClipResult*>(Alloc::New(count * sizeof(ClipResult)));
    auto vertices = source->GetVector3Array(VIT_POSITION, 0);
    unsigned inside = 0, crossings = 0;
    for (unsigned i = 0; i < count; ++i) {
        sides[i] = plane.WhichSide(At(vertices, i));
        if (sides[i] == COINCIDENT) sides[i] = FRONT;
        if (sides[i] == FRONT) ++inside;
        if (i && sides[i] != sides[i - 1]) ++crossings;
    }
    if (crossings > 2 || !inside || inside == count) {
        if (crossings > 2 || !inside) geometry = nullptr;
        if (sides) Alloc::Delete(sides);
        return false;
    }

    GeometryChunk::ItemTypes types;
    source->GetVertexType(0).GetVertexItemTypes(types);
    AutoReference<GeometryChunk> result;
    result = material.Get()->CreateGeometryChunk(inside + 2, inside, inside * 3, 0, Material::GEOMETRY_TRIANGLES, hint);
    GeometryChunk* chunk = result.Get();
    if (!chunk) {
        Alloc::Delete(sides);
        return false;
    }
    SetFormat(chunk, kernel->GetDisplay(), source);
    unsigned dst = 0;
    for (unsigned i = 0, prev = count - 1; i < count; prev = i++) {
        if (sides[i] != sides[prev]) {
            const Vector3& start = At(vertices, prev);
            const Vector3& end = At(vertices, i);
            const Line line(Difference(end, start), start);
            const Vector3 point = line.TestCollision(plane) ? plane.Intersect(line) : end;
            chunk->InterpolateChunkData(source, prev, i, dst++, point, types, 0);
        }
        if (sides[i] == FRONT) chunk->CopyChunkData(source, i, dst++, 1, types, 0);
    }
    SetupGeometryIndices(chunk);
    if (upload) chunk->InitializeBuffers(kernel->GetDisplay(), true);
    geometry = result;
    Alloc::Delete(sides);
    return true;
}

unsigned __cdecl Decal::ClipGeometryToPolygon(unsigned count, const Vector3* points, unsigned skip,
                                              bool upload, GeometryChunkCreateHint* hint)
{
    if (!geometry.Get()) return 0;
    const Vector3 normal = Unit(Cross(Difference(points[0], points[1]), Difference(points[1], points[2])));
    unsigned clipped = 0;
    for (unsigned i = 0, bit = 1; i < count; ++i, bit <<= 1) {
        if (skip & bit) continue;
        const Vector3 n = Cross(normal, Difference(points[(i + 1) % count], points[i]));
        if (n.z * n.z + n.y * n.y + n.x * n.x > 1e-6f) {
            if (ClipGeometryToPlane(Plane(Unit(n), points[i]), false, hint)) clipped |= bit;
            if (!geometry.Get()) return clipped;
        }
    }
    if (upload && clipped) geometry.Get()->InitializeBuffers(kernel->GetDisplay(), true);
    return clipped;
}

bool __cdecl Decal::MergeDecalGeometry(unsigned count, Decal** decals, bool upload, GeometryChunkCreateHint* hint)
{
    unsigned vertices = 0, primitives = 0, indices = 0;
    for (unsigned i = 0; i < count; ++i) {
        GeometryChunk* source = decals[i]->geometry.Get();
        if (!source) continue;
        vertices += source->GetNumVertices();
        primitives += source->GetNumPrimitives();
        indices += source->GetNumIndices();
    }
    AutoReference<GeometryChunk> result;
    if (vertices && primitives && indices)
        result = material.Get()->CreateGeometryChunk(vertices, primitives, indices, 0, Material::GEOMETRY_TRIANGLES, hint);
    GeometryChunk* chunk = result.Get();
    if (!chunk) {
        geometry = nullptr;
        return false;
    }
    SetFormat(chunk, kernel->GetDisplay(), geometry.Get());
    GeometryChunk::ItemTypes types;
    chunk->GetVertexType(0).GetVertexItemTypes(types);
    auto* output = chunk->GetIndexArray();
    unsigned base = 0;
    for (unsigned i = 0; i < count; ++i) {
        GeometryChunk* source = decals[i]->geometry.Get();
        if (!source) continue;
        const unsigned n = source->GetNumVertices();
        const unsigned m = source->GetNumIndices();
        auto* input = source->GetIndexArray();
        for (unsigned j = 0; j < m; ++j) *output++ = static_cast<unsigned short>(base + input[j]);
        chunk->CopyChunkData(source, 0, base, n, types, 0);
        base += n;
    }
    if (upload) chunk->InitializeBuffers(kernel->GetDisplay(), true);
    geometry = result;
    return true;
}

bool __cdecl PointDecal::Init(const Vector3* const basis, const Vector3& center, Material* value, float radius,
                              bool normals, bool upload, GeometryChunkCreateHint* hint)
{
    GeometryChunk* chunk = value->CreateGeometryChunk(4, 2, 6, 0, Material::GEOMETRY_TRIANGLES, hint);
    if (!chunk) return false;
    AutoReference<Material> held;
    value->AddReference();
    held = value;
    material = held;
    AutoReference<GeometryChunk> result;
    result = chunk;
    geometry = result;
    auto positions = chunk->GetVector3Array(VIT_POSITION, 0);
    const float negative = -0.0f - radius;
    At(positions, 0) = {negative, negative, 0};
    At(positions, 1) = {radius, negative, 0};
    At(positions, 2) = {radius, radius, 0};
    At(positions, 3) = {negative, radius, 0};
    auto* indices = chunk->GetIndexArray();
    indices[0] = 0;
    indices[1] = indices[3] = 1;
    indices[2] = indices[5] = 3;
    indices[4] = 2;
    SetQuadUV(*chunk);
    if (normals)
        AlignGeometryToNormals(basis[0], basis[1], basis[2]);
    else
        AlignGeometryToPoints(basis[0], basis[1], basis[2]);
    MoveGeometry(center);
    if (upload) geometry.Get()->InitializeBuffers(kernel->GetDisplay(), true);
    return true;
}

bool __cdecl ProjectedDecal::Init(const Line* const lines, const Vector3* const triangle, Material* value,
                                  unsigned count, const Plane* planes, const Vector3& direction,
                                  bool upload, GeometryChunkCreateHint* hint)
{
    AutoReference<Material> held;
    value->AddReference();
    held = value;
    material = held;
    Plane plane(triangle[0], triangle[1], triangle[2]);
    const Vector3& n = plane.GetNormal();
    if (n.y * n.y + n.z * n.z + n.x * n.x < 1e-9f) return false;
    plane.Normalize();
    if (direction.y * n.y + direction.z * n.z + direction.x * n.x > 0) return false;
    for (unsigned i = 0; i < count; ++i)
        if (planes[i].WhichSide(3, triangle) == BACK) return false;

    AutoReference<GeometryChunk> result;
    result = material.Get()->CreateGeometryChunk(4, 2, 6, 0, Material::GEOMETRY_TRIANGLES, hint);
    GeometryChunk* chunk = result.Get();
    if (!chunk) return false;
    chunk->SetVertexType(kernel->GetDisplay(), chunk->GetVertexTypeID(0), 0);
    geometry = result;
    auto positions = chunk->GetVector3Array(VIT_POSITION, 0);
    for (unsigned i = 0; i < 4; ++i)
        if (!lines[i].TestCollision(plane)) return false;
    for (unsigned i = 0; i < 4; ++i) At(positions, i) = plane.Intersect(lines[i]);
    SetupGeometryIndices(chunk);
    SetQuadUV(*chunk);
    if (upload) geometry.Get()->InitializeBuffers(kernel->GetDisplay(), true);
    return true;
}

}  // namespace Jet
