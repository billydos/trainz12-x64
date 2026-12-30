#include "GeometryConfigData.h"
#include "MaterialConfigData.h"

#include <jet/Config.h>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <utility>

namespace Jet {
namespace {
using namespace GeometryConfigDataTokens;

bool Present(const ConfigData& item) { return &item != &ConfigData::unknownItem; }

unsigned* IndicesBlock(unsigned count, bool identity)
{
    auto* block = static_cast<unsigned*>(Alloc::New(count * sizeof(unsigned)));
    for (unsigned i = 0; i < count; ++i) block[i] = identity ? i : ~0u;
    return block;
}

Vector3 ReadVector(const float* stream, unsigned i)
{
    const float* v = stream + i * 3;
    return {v[0], v[1], v[2]};
}

Vector3 Scale(Vector3 v, float scale) { return {v.x * scale, v.y * scale, v.z * scale}; }
Vector3 Delta(Vector3 a, Vector3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Quaternion Conjugate(Quaternion q) { return {-q.x, -q.y, -q.z, q.w}; }

Quaternion Inverse(Quaternion q, bool forPosition = false)
{
    const float x = q.x*q.x, y = q.y*q.y, z = q.z*q.z, w = q.w*q.w;
    const float s = 1 / (forPosition ? w + z + y + x : x + w + z + y);
    return {-q.x*s, -q.y*s, -q.z*s, q.w*s};
}

Quaternion Multiply(Quaternion a, Quaternion b)
{
    return {a.y*b.z - a.z*b.y + b.x*a.w + a.x*b.w,
            a.z*b.x - a.x*b.z + b.y*a.w + a.y*b.w,
            a.x*b.y - a.y*b.x + b.z*a.w + a.z*b.w,
            a.w*b.w - (a.y*b.y + a.z*b.z + a.x*b.x)};
}

struct Rotation {
    Vector3 x, y, z;
    explicit Rotation(Quaternion q)
    {
        const float a = 2*q.x, b = 2*q.y, c = 2*q.z;
        x = {1 - (b*q.y + c*q.z), b*q.x + c*q.w, c*q.x - b*q.w};
        y = {b*q.x - c*q.w, 1 - (a*q.x + c*q.z), c*q.y + a*q.w};
        z = {c*q.x + b*q.w, c*q.y - a*q.w, 1 - (a*q.x + b*q.y)};
    }

    Vector3 Apply(Vector3 v) const
    {
        return {x.x*v.x + y.x*v.y + z.x*v.z, x.y*v.x + y.y*v.y + z.y*v.z,
                x.z*v.x + y.z*v.y + z.z*v.z};
    }
};

// The three inlined inverse transforms have different single-precision summation orders.
Vector3 RelativePosition(Quaternion q, Vector3 v)
{
    Rotation r(q);
    return {r.x.x*v.x + r.z.x*v.z + r.y.x*v.y, r.y.y*v.y + r.z.y*v.z + r.x.y*v.x,
            r.z.z*v.z + r.y.z*v.y + r.x.z*v.x};
}

template<class T>
T& At(const GeometryConfigData::Output<T>& out, unsigned i)
{
    return *reinterpret_cast<T*>(reinterpret_cast<unsigned char*>(out.data) + i * out.stride);
}

unsigned Channel(float v)
{
    return static_cast<unsigned>((v > 0 ? (v > 1 ? 1 : v) : 0) * 255);
}

} // namespace

GeometryConfigData::GeometryConfigData() = default;
// The retail copies clone Array members but share the five separately allocated blocks.
GeometryConfigData::GeometryConfigData(const GeometryConfigData&) = default;
GeometryConfigData& GeometryConfigData::operator=(const GeometryConfigData&) = default;

GeometryConfigData::~GeometryConfigData()
{
    delete[] textures;
    delete[] materials;
    delete[] chunks;
    if (remap) Alloc::Delete(remap);
    if (materialMap) Alloc::Delete(materialMap);
}

bool __cdecl GeometryConfigData::LoadConfigData(const ConfigData& data, bool textureTxt, bool skip,
                                              bool loadXRef, const char* path)
{
    skipDegenerate = skip;
    fileName = path ? path : "";
    const ConfigData& scene = data(SCENES_TOKEN)(SCENE_TOKEN);
    const ConfigData& options = scene(EXPORTEROPTIONS_TOKEN);
    options(BUILDNEIGHBORARRAY_TOKEN) >> buildNeighbors;
    options(DEFAULTMATERIALCOLOR_TOKEN) >> defaultColor;
    options(DISABLEAUTOBILLBOARD_TOKEN) >> disableBillboard;
    options(TEXTURESROOT_TOKEN) >> texturesRoot;
    if (loadXRef) scene(XREFFILENAME_TOKEN) >> xref;
    useRestPose = xref.Length() != 0;

    bool ok = true;
    const ConfigData& textureList = data(TEXTURES_TOKEN);
    textureCount = textureList.Count(TEXTURE_TOKEN);
    textures = new TextureConfigData[textureCount];
    for (unsigned i = 0; i < textureCount; ++i) ok &= textures[i].Init(textureList(TEXTURE_TOKEN, i));
    const ConfigData& materialList = data(MATERIALS_TOKEN);
    materialCount = materialList.Count(MATERIAL_TOKEN);
    materials = new MaterialConfigData[materialCount + 1];
    for (unsigned i = 0; i < materialCount; ++i)
        ok &= materials[i].Init(materialList(MATERIAL_TOKEN, i), textures, textureCount, textureTxt, defaultColor, fileName);
    materials[materialCount].Init(ConfigData::unknownItem, nullptr, 0, false, true, fileName);
    materialMap = IndicesBlock(materialCount + 1, true);
    RemoveDuplicateMaterials();
    texSets = 0;
    chunks = new Chunk[materialCount + 1];

    int start = 0, end = -1;
    scene(ANIMATIONSTARTFRAME_TOKEN) >> start;
    scene(ANIMATIONENDFRAME_TOKEN) >> end;
    if (start <= end) frameCount = static_cast<unsigned>(end) - start + 1;
    scene(ANIMATIONCOMPRESSIONERRORTOLERANCE_TOKEN) >> tolerance;
    scene(ANIMATIONCOMPRESSIONERRORTOLERANCEUSER_TOKEN) >> overrideUser;
    scene(UNITS_TOKEN)(METERS_TOKEN) >> meters;
    ok &= LoadBones(scene);
    ok &= LoadNodes(scene);
    order.Grow(vertices.Count());
    order.SetCount(vertices.Count());
    for (unsigned i = 0; i < order.Count(); ++i) order[i] = i;
    remap = IndicesBlock(vertices.Count(), true);
    ok &= LoadAnimations(data);
    if (faces.Count()) {
        ok &= SortGeometry();
        ok &= OptimiseGeometry();
    }
    ok &= CalculateChunks();
    if (trackCount) MakeFramesRelative(root);
    return ok;
}

void __cdecl GeometryConfigData::RemoveDuplicateMaterials()
{
    for (unsigned i = 0; i < materialCount; ++i)
        for (unsigned j = i + 1; j <= materialCount; ++j)
            if (materialMap[j] == j && materials[i].IsEqual(materials[j])) materialMap[j] = i;
}

bool __cdecl GeometryConfigData::LoadBones(const ConfigData& parent)
{
    bool ok = true;
    for (int i = 0;; ++i) {
        const ConfigData& node = parent(NODE_TOKEN, i);
        if (!Present(node)) return ok;
        if (node.Kind() == ConfigData::PSTRING && node.Value() == BONE_TOKEN) ok &= LoadBone(node);
        else LoadBones(node);
    }
}

bool __cdecl GeometryConfigData::LoadNodes(const ConfigData& parent)
{
    bool ok = true;
    for (int i = 0;; ++i) {
        const ConfigData& node = parent(NODE_TOKEN, i);
        if (!Present(node)) return ok;
        if (node.Kind() == ConfigData::PSTRING && node.Value() == GEOMETRY_TOKEN) ok &= LoadGeometry(node);
        else if (node.Kind() == ConfigData::PSTRING && node.Value() == ATTACHMENT_TOKEN) ok &= LoadAttachment(node);
        else LoadNodes(node);
    }
}

bool __cdecl GeometryConfigData::LoadBone(const ConfigData& node)
{
    int id = -1;
    node(ID_TOKEN) >> id;
    if (id >= 0) {
        PString name;
        node(NAME_TOKEN) >> name;
        if (FindBone(id) == missing) {
            Bone& bone = *bones.Alloc(1);
            bone.chunks.SetCount(materialCount + 1);
            bone.name = name;
            bone.id = id;
            node(PARENTID_TOKEN) >> bone.parent;
            node(POSITION_TOKEN) >> bone.world.position;
            node(ORIENTATION_TOKEN) >> bone.world.orientation;
            bone.rest = {{}, {0, 0, 0, 1}};
            node(RESTPOSITION_TOKEN) >> bone.rest.position;
            node(RESTORIENTATION_TOKEN) >> bone.rest.orientation;
            bone.world.position = Scale(bone.world.position, meters);
            bone.rest.position = Scale(bone.rest.position, meters);
        }
    }
    return LoadBones(node);
}

bool __cdecl GeometryConfigData::LoadAttachment(const ConfigData& node)
{
    Attachment a;
    node(ID_TOKEN) >> a.id;
    if (a.id >= 0) {
        node(NAME_TOKEN) >> a.name;
        node(POSITION_TOKEN) >> a.pose.position;
        node(ORIENTATION_TOKEN) >> a.pose.orientation;
        a.pose.position = Scale(a.pose.position, meters);
        attachments.Add(a);
    }
    return true;
}

bool __cdecl GeometryConfigData::LoadGeometry(const ConfigData& node)
{
    meshId = -1;
    meshPosition = {};
    meshScale = {1, 1, 1};
    meshOrientation = {0, 0, 0, 1};
    const ConfigData& mesh = node(MESH_TOKEN);
    node(NAME_TOKEN) >> meshName;
    node(ID_TOKEN) >> meshId;
    if (meshId < 0 || !Present(mesh)) return LoadNodes(node);
    node(POSITION_TOKEN) >> meshPosition;
    node(SCALE_TOKEN) >> meshScale;
    node(ORIENTATION_TOKEN) >> meshOrientation;
    meshPosition = Scale(meshPosition, meters);
    meshScale = Scale(meshScale, meters);
    PString winding;
    mesh(WINDING_TOKEN) >> winding;
    clockwise = winding.EqualsIgnoreCase(CW_TOKEN);

    const ConfigData& soup = mesh(SOUP_TOKEN);
    const ConfigData& points = soup(VERTICES_TOKEN);
    const ConfigData& triangles = soup(FACES_TOKEN);
    faceCount = 0;
    triangles(NUMFACES_TOKEN) >> faceCount;
    const unsigned corners = faceCount * 3;
    auto stream = [&](const PString& key, int width) -> Stream {
        const ConfigData& item = points(key);
        return {static_cast<unsigned>(item.GetArrayCount() / width), item.GetFloatArray()};
    };
    positions = stream(POSITION_TOKEN, 3);
    normals = stream(NORMAL_TOKEN, 3);
    diffuse = stream(DIFFUSE_TOKEN, 3);
    secondary = stream(SECONDARY_TOKEN, 3);
    alpha = stream(DIFFUSEALPHA_TOKEN, 1);
    secondaryAlpha = stream(SECONDARYALPHA_TOKEN, 1);
    bool ok = faceCount && positions.count;
    uvCount = points.Count(TEXTURE_TOKEN);
    if (uvCount > 16) uvCount = 16;
    uvLength = missing;
    for (unsigned i = 0; i < uvCount; ++i) {
        const ConfigData& item = points(TEXTURE_TOKEN, i);
        unsigned n = item.GetArrayCount();
        if (uvLength == missing) uvLength = n;
        else if (n && n != uvLength) ok = false;
        uvStreams[i] = n ? item.GetFloatArray() : nullptr;
    }
    auto indices = [&](const ConfigData& item, unsigned expected) -> Indices {
        unsigned n = item.GetArrayCount();
        if (n && n != expected) ok = false;
        return {n, n ? item.GetIntArray() : nullptr};
    };
    positionIndices = indices(triangles(POSITION_TOKEN), corners).values;
    if (!positionIndices) ok = false;
    materialIds = indices(triangles(MATERIAL_TOKEN), faceCount).values;
    normalIndices = indices(triangles(NORMAL_TOKEN), corners);
    const ConfigData& fn = triangles(FACENORMAL_TOKEN);
    faceNormals.count = fn.GetArrayCount() / 3;
    if (faceNormals.count && faceNormals.count != faceCount) ok = false;
    faceNormals.values = faceNormals.count ? fn.GetFloatArray() : nullptr;
    diffuseIndices = indices(triangles(DIFFUSE_TOKEN), corners);
    secondaryIndices = indices(triangles(SECONDARY_TOKEN), corners);
    uvIndexCount = triangles.Count(TEXTURE_TOKEN);
    if (uvIndexCount > 16) uvIndexCount = 16;
    for (unsigned i = 0; i < uvIndexCount; ++i)
        uvIndices[i] = indices(triangles(TEXTURE_TOKEN, i), corners).values;
    if (uvIndexCount > uvCount) uvIndexCount = uvCount;
    if (ok) {
        firstVertex = IndicesBlock(positions.count, false);
        nextVertex = IndicesBlock(corners, false);
        ok = MergeGeometry();
        if (ok) ok = LoadInfluences(mesh);
        Alloc::Delete(firstVertex);
        Alloc::Delete(nextVertex);
        firstVertex = nextVertex = nullptr;
    }
    return LoadNodes(node) && ok;
}

bool __cdecl GeometryConfigData::MergeGeometry()
{
    auto near = [](float a, float b) { return std::fabs(double(a) - b) <= FLT_EPSILON; };
    const Quaternion q = meshOrientation;
    bool transform = !(near(q.x, 0) && near(q.y, 0) && near(q.z, 0) && near(q.w, 1) &&
                       near(meshScale.x, 1) && near(meshScale.y, 1) && near(meshScale.z, 1));
    Rotation rotation(q), scaledRotation = rotation;
    scaledRotation.x = Scale(rotation.x, meshScale.x);
    scaledRotation.y = Scale(rotation.y, meshScale.y);
    scaledRotation.z = Scale(rotation.z, meshScale.z);
    auto normal = [&](Vector3 v) {
        if (!transform) return v;
        Vector3 result = rotation.Apply(v);
        result.x = rotation.y.x*v.y + rotation.z.x*v.z + rotation.x.x*v.x;
        return result;
    };
    const unsigned base = vertices.Count(), faceBase = faces.Count(), total = base + 3*faceCount;
    faces.SetCount(faceBase + faceCount);
    vertices.SetCount(total);
    for (unsigned i = 0; i < texSets; ++i) uv[i].SetCount(total);
    while (texSets < uvIndexCount) {
        auto& coords = uv[texSets++];
        coords.SetCount(total);
        for (unsigned i = 0; i < total; ++i) coords[i] = {-FLT_MAX, -FLT_MAX};
    }
    auto rollback = [&] {
        vertices.SetCount(base);
        for (unsigned i = 0; i < texSets; ++i) uv[i].SetCount(base);
        faces.SetCount(faceBase);
        return false;
    };

    int lastId = -1;
    unsigned material = materialCount, sets = 0, used = 0;
    for (unsigned f = 0; f < faceCount; ++f) {
        if (materialIds) {
            int id = materialIds[f];
            sets = uvIndexCount;
            if (id < 0 || (id != lastId && (material = FindMaterial(id)) >= materialCount)) {
                material = materialCount;
                sets = 0;
            } else if (id != lastId && sets < chunks[material].texSets) {
                chunks[material].texSets = sets;
            }
            lastId = id;
        }
        unsigned start = 3*f;
        const int* p = positionIndices + start;
        for (unsigned j = 0; j < 3; ++j)
            if (static_cast<unsigned>(p[j]) >= positions.count) return rollback();
        if (skipDegenerate && (p[0] == p[1] || p[1] == p[2] || p[0] == p[2])) continue;
        Chunk& chunk = chunks[material];
        Face face;
        face.material = material;
        if (!faceNormals.values) chunk.faceNormals = false;
        face.normal = faceNormals.values ? normal(ReadVector(faceNormals.values, f)) : Vector3{};
        for (unsigned j = 0; j < 3; ++j) {
            unsigned index = 3*used + (clockwise ? j : 2-j);
            unsigned* linkIndex = firstVertex + p[j];
            while (*linkIndex != missing) linkIndex = nextVertex + *linkIndex;
            *linkIndex = index;
            face.indices[j] = base + index;
            Vertex& v = vertices[base + index];
            v.material = material;
            Vector3 point = ReadVector(positions.values, p[j]);
            if (transform) {
                Vector3 t = scaledRotation.Apply(point);
                if (j == 2) t.x = scaledRotation.y.x*point.y + scaledRotation.z.x*point.z + scaledRotation.x.x*point.x;
                point = t;
            }
            v.position = {point.x + meshPosition.x, point.y + meshPosition.y, point.z + meshPosition.z};
        }
        for (unsigned j = 0; j < 3; ++j) {
            int n = normalIndices.values ? normalIndices.values[start+j] : -1;
            if (n < -1 || n >= static_cast<int>(normals.count)) return rollback();
            if (n < 0 && !faceNormals.values) chunk.normals = false;
            vertices[face.indices[j]].normal = n < 0 ? face.normal : normal(ReadVector(normals.values, n));
        }
        auto colors = [&](Indices list, Stream rgb, Stream opacity, bool primary) {
            const int* ids = list.values ? list.values + start : nullptr;
            bool all = ids != nullptr;
            if (ids) {
                for (unsigned j = 0; j < 3; ++j) {
                    if (ids[j] < -1 || ids[j] >= static_cast<int>(rgb.count)) return false;
                    if (ids[j] < 0) all = false;
                }
            }
            if (!all) (primary ? chunk.diffuse : chunk.secondary) = false;
            for (unsigned j = 0; j < 3; ++j) {
                Vertex& v = vertices[face.indices[j]];
                (primary ? v.diffuse : v.secondary) = all ? ReadVector(rgb.values, ids[j]) :
                                                          (primary ? Vector3{1,1,1} : Vector3{});
            }
            if (ids && !opacity.count) return true;
            if (ids) {
                for (unsigned j = 0; j < 3; ++j)
                    if (ids[j] >= static_cast<int>(opacity.count)) return false;
            }
            if (!all) (primary ? chunk.alpha : chunk.secondaryAlpha) = false;
            for (unsigned j = 0; j < 3; ++j) {
                Vertex& v = vertices[face.indices[j]];
                (primary ? v.alpha : v.secondaryAlpha) = all ? opacity.values[ids[j]] : 1;
            }
            return true;
        };
        if (!colors(diffuseIndices, diffuse, alpha, true) || !colors(secondaryIndices, secondary, secondaryAlpha, false))
            return rollback();
        for (unsigned s = 0; s < texSets; ++s) {
            for (unsigned j = 0; j < 3; ++j) {
                Vector2& coord = uv[s][face.indices[j]];
                if (s >= sets) coord = {-FLT_MAX, -FLT_MAX};
                else {
                    if (!uvIndices[s] || !uvStreams[s]) return rollback();
                    unsigned id = uvIndices[s][start+j];
                    // The file stores a float count; retail checks it as a pair count and can overread.
                    if (id >= uvLength / 2) return rollback();
                    const float* t = uvStreams[s] + 2*id;
                    coord = {t[0], t[1]};
                }
            }
        }
        faces[faceBase + used++] = face;
    }
    return true;
}

bool __cdecl GeometryConfigData::LoadInfluences(const ConfigData& mesh)
{
    const ConfigData& list = mesh(INFLUENCES_TOKEN);
    if (!Present(list)) return true;
    for (int i = 0;; ++i) {
        const ConfigData& item = list(INFLUENCE_TOKEN, i);
        if (!Present(item)) return true;
        int id = -1;
        item(BONEREF_TOKEN) >> id;
        if (id < 0) continue;
        PString name;
        item(BONEREFNAME_TOKEN) >> name;
        unsigned bone = FindBone(id);
        if (bone == missing) continue;
        const ConfigData& points = item(VERTICES_TOKEN);
        const ConfigData& indices = points(INDEX_TOKEN);
        const ConfigData& pos = points(POSITION_TOKEN);
        const ConfigData& weights = points(WEIGHT_TOKEN);
        int count = indices.GetArrayCount();
        if (!count || pos.GetArrayCount()/3 != count || weights.GetArrayCount() != count) continue;
        auto& influences = bones[bone].chunks;
        const int* ids = indices.GetIntArray();
        const float* values = pos.GetFloatArray();
        const float* weight = weights.GetFloatArray();
        bool valid = true;
        for (int j = 0; j < count; ++j) {
            unsigned point = ids[j];
            // Retail allows the one-past index through to firstVertex when weight is positive.
            if (point > positions.count || (point == positions.count && weight[j] > 0)) { valid = false; break; }
            if (!(weight[j] > 0)) continue;
            Vector3 v = Scale(ReadVector(values, j), meters);
            for (unsigned index = firstVertex[point]; index != missing; index = nextVertex[index])
                influences[vertices[index].material].vertices.Add({index, weight[j], v});
        }
        for (unsigned j = 0; j < influences.Count(); ++j) {
            BoneChunk& c = influences[j];
            if (valid) c.committed = c.vertices.Count();
            else c.vertices.SetCount(c.committed);
        }
    }
}

namespace {
int Compare(Vector3 a, Vector3 b)
{
    if (a.x < b.x || a.x > b.x) return a.x < b.x ? -1 : 1;
    if (a.y < b.y || a.y > b.y) return a.y < b.y ? -1 : 1;
    return (a.z > b.z) - (a.z < b.z);
}

// Jet's median-of-three partition and insertion cutoff determine the representative
// retained for a run of equivalent vertices (which need not share bone weights).
template<class Less>
void Sort(unsigned* data, int first, int last, Less less)
{
    while (last - first >= 10) {
        int mid = (first + last) / 2;
        unsigned a = data[first], b = data[mid], c = data[last];
        unsigned pivot = less(a,b) ? (less(b,c) ? b : less(a,c) ? c : a)
                                   : (less(a,c) ? a : less(b,c) ? c : b);
        int lo = first, hi = last;
        for (;;) {
            while (less(data[lo], pivot)) ++lo;
            while (less(pivot, data[hi])) --hi;
            if (lo >= hi) break;
            std::swap(data[lo++], data[hi--]);
        }
        if (lo <= mid) {
            Sort(data, first, hi, less);
            first = hi + 1;
        } else {
            Sort(data, lo, last, less);
            last = lo - 1;
        }
    }
    for (int i = first + 1; i <= last; ++i) {
        unsigned value = data[i];
        int j = i;
        while (j > first && less(value, data[j-1])) {
            data[j] = data[j-1];
            --j;
        }
        data[j] = value;
    }
}
}

bool __cdecl GeometryConfigData::SortGeometry()
{
    Sort(order.data, 0, static_cast<int>(order.Count()) - 1, [&](unsigned i, unsigned j) {
        const Vertex& a = vertices[i];
        const Vertex& b = vertices[j];
        if (a.material != b.material) return a.material < b.material;
        if (int cmp = Compare(a.position, b.position)) return cmp < 0;
        if (int cmp = Compare(a.normal, b.normal)) return cmp < 0;
        if (int cmp = Compare(a.diffuse, b.diffuse)) return cmp < 0;
        if (a.alpha != b.alpha) return a.alpha < b.alpha;
        if (int cmp = Compare(a.secondary, b.secondary)) return cmp < 0;
        if (a.secondaryAlpha != b.secondaryAlpha) return a.secondaryAlpha < b.secondaryAlpha;
        // Unlike the vector comparisons, a greater UV only advances to the next set.
        for (unsigned s = 0; s < texSets; ++s) {
            Vector2 x = uv[s][i], y = uv[s][j];
            if (x.x < y.x || (!(x.x > y.x) && x.y < y.y)) return true;
        }
        return false;
    });
    return true;
}

bool __cdecl GeometryConfigData::IsEqual(unsigned i, unsigned j) const
{
    const Vertex& a = vertices[i];
    const Vertex& b = vertices[j];
    if (a.material != b.material || a.alpha != b.alpha || a.secondaryAlpha != b.secondaryAlpha ||
        Compare(a.position, b.position) || Compare(a.normal, b.normal) || Compare(a.diffuse, b.diffuse) ||
        Compare(a.secondary, b.secondary)) return false;
    for (unsigned s = 0; s < texSets; ++s) {
        Vector2 x = uv[s][i], y = uv[s][j];
        if (x.x < y.x || x.x > y.x || x.y < y.y || x.y > y.y) return false;
    }
    return true;
}

bool __cdecl GeometryConfigData::OptimiseGeometry()
{
    unsigned retained = 0;
    for (unsigned i = 0; i < order.Count();) {
        unsigned first = i++;
        while (i < order.Count() && IsEqual(order[first], order[i])) ++i;
        if (i != first + 1)
            for (unsigned j = first; j < i; ++j) remap[order[j]] = retained;
        order[retained++] = order[i-1];
    }
    order.SetCount(retained);
    return true;
}

bool __cdecl GeometryConfigData::CalculateChunks()
{
    chunkCount = 0;
    unsigned last = missing;
    for (unsigned i = 0; i < order.Count(); ++i) {
        unsigned index = order[i];
        remap[index] = i;
        unsigned material = vertices[index].material;
        if (last != material) {
            Chunk& c = chunks[chunkCount++];
            c = chunks[material];
            c.material = last = material;
            c.start = i;
            c.vertices = 0;
        }
        ++chunks[chunkCount-1].vertices;
    }
    for (unsigned i = 0; i < chunkCount; ++i) {
        Chunk& c = chunks[i];
        c.indices = 0;
        for (unsigned f = 0; f < faces.Count(); ++f)
            if (faces[f].material == c.material) c.indices += 3;
    }

    bool ok = true;
    for (unsigned i = 0; i < bones.Count(); ++i) {
        Bone& bone = bones[i];
        unsigned parent = FindBone(bone.parent);
        if (parent == missing) {
            if (root < 0) root = i;
            else ok = false;
            bone.relative = bone.world;
        } else {
            Bone& p = bones[parent];
            bone.relative.position = RelativePosition(Inverse(p.world.orientation, true),
                                                     Delta(bone.world.position, p.world.position));
            bone.relative.orientation = Multiply(Inverse(p.world.orientation), bone.world.orientation);
            ++p.children;
        }
        if (!ok) continue;
        for (unsigned j = 0; j < bone.chunks.Count(); ++j) {
            BoneChunk& b = bone.chunks[j];
            if (!b.vertices.Count()) continue;
            b.chunk = FindChunk(j);
            Chunk& c = chunks[b.chunk];
            ++c.influences;
            auto* seen = static_cast<unsigned char*>(Alloc::New(c.vertices));
            std::memset(seen, 0, c.vertices);
            unsigned used = 0;
            for (unsigned k = 0; k < b.vertices.Count(); ++k) {
                unsigned global = remap[b.vertices[k].index];
                unsigned local = global - c.start;
                if (seen[local]) continue;
                seen[local] = 1;
                if (used != k) b.vertices[used] = b.vertices[k];
                ++used;
                ++vertices[global].influences;
            }
            Alloc::Delete(seen);
            b.vertices.SetCount(used);
        }
    }
    maxVertexInfluences = maxChunkInfluences = 0;
    for (unsigned i = 0; i < bones.Count(); ++i) {
        Bone& bone = bones[i];
        for (unsigned j = 0; j < bone.chunks.Count(); ++j) {
            BoneChunk& b = bone.chunks[j];
            if (!b.vertices.Count()) continue;
            b.chunk = FindChunk(j);
            Chunk& c = chunks[b.chunk];
            for (unsigned k = 0; k < b.vertices.Count(); ++k) {
                unsigned n = vertices[remap[b.vertices[k].index]].influences;
                if (n > maxVertexInfluences) maxVertexInfluences = n;
                if (n > c.maxInfluence) c.maxInfluence = n;
            }
        }
    }
    for (unsigned i = 0; i < chunkCount; ++i)
        if (chunks[i].influences > maxChunkInfluences) maxChunkInfluences = chunks[i].influences;
    return ok;
}

bool GeometryConfigData::LoadAnimations(const ConfigData& data)
{
    const ConfigData& animation = data(ANIMATIONS_TOKEN)(ANIMATION_TOKEN);
    if (!Present(animation)) return true;
    animation(NAME_TOKEN) >> animationName;
    animation(TYPE_TOKEN) >> animationType;
    animation(LINKID_TOKEN) >> link;
    animation(NUMBONES_TOKEN) >> trackCount;
    animation(SCALE_TOKEN) >> animationScale;
    animation(DURATION_TOKEN) >> duration;
    animation(RATE_TOKEN) >> rate;
    scaled = true;
    if (!trackCount || !duration || !rate) {
        trackCount = 0;
        return true;
    }

    bool ok = true;
    unsigned tracks = 0;
    for (;; ++tracks) {
        const ConfigData& track = animation(TRACK_TOKEN, tracks);
        if (!Present(track)) break;
        PString name;
        int id = -1;
        track(BONENAME_TOKEN) >> name;
        track(BONEID_TOKEN) >> id;
        unsigned bone = FindBone(id);
        const ConfigData& time = track(TIME_TOKEN);
        const ConfigData& pos = track(POSITION_TOKEN);
        const ConfigData& rot = track(ORIENTATION_TOKEN);
        const ConfigData& scale = track(SCALE_TOKEN);
        if (!Present(scale) || unsigned(scale.GetArrayCount()) != frameCount*3) scaled = false;
        if (bone == missing || !Present(time) || !Present(pos) || !Present(rot) ||
            unsigned(time.GetArrayCount()) != frameCount || unsigned(pos.GetArrayCount()) != frameCount*3 ||
            unsigned(rot.GetArrayCount()) != frameCount*4) {
            ok = false;
            continue;
        }
        auto& frames = bones[bone].frames;
        const float* t = time.GetFloatArray();
        const float* p = pos.GetFloatArray();
        const float* q = rot.GetFloatArray();
        for (unsigned i = 0; i < frameCount; ++i, q += 4) {
            Frame& frame = *frames.Alloc(1);
            frame.time = t[i];
            frame.pose = {Scale(ReadVector(p, i), animationScale), {q[0], q[1], q[2], q[3]}};
        }
        if (scaled) {
            const float* values = scale.GetFloatArray();
            if (values)
                for (unsigned i = 0; i < frameCount; ++i) frames[i].scale = ReadVector(values, i);
        }
    }
    if (ok && tracks < bones.Count()) {
        trackCount = 0;
        return false;
    }
    static constexpr const char* names[] = {"Sound", "SoundSync", "Sync", "3DSys", "Generic", "Effect",
                                             "Attach", "Detach", "Transfer", "AnimComplete", "LoopComplete", "Destroyed"};
    const ConfigData& list = animation(EVENTS_TOKEN);
    for (int i = 0;; ++i) {
        const ConfigData& item = list(EVENT_TOKEN, i);
        if (!Present(item)) break;
        Event event;
        item(NAME_TOKEN) >> event.name;
        item(TIME_TOKEN) >> event.frame;
        const ConfigData& type = item(TYPE_TOKEN);
        if (type.Kind() == ConfigData::PSTRING) {
            const char* text = type.Value().Text();
            for (unsigned j = 0; text && j < sizeof(names)/sizeof(*names); ++j)
                if (!_stricmp(text, names[j])) { event.type = j; break; }
        } else type >> event.type;
        events.Add(event);
    }
    if (!ok) trackCount = 0;
    return ok;
}

void __cdecl GeometryConfigData::MakeFramesRelative(unsigned index)
{
    if (bones.IsEmpty() || index == missing) return;
    Bone& bone = bones[index];
    // Children still need this bone's world frames, so convert them first.
    unsigned child = 0;
    for (unsigned i = 0; i < bone.children; ++i) {
        while (child < bones.Count() && bones[child].parent != bone.id) ++child;
        MakeFramesRelative(child++);
    }
    unsigned parent = FindBone(bone.parent);
    if (parent != missing) {
        for (unsigned i = 0; i < frameCount; ++i) {
            const Placement& p = bones[parent].frames[i].pose;
            Placement& f = bone.frames[i].pose;
            Quaternion inv = Conjugate(p.orientation);
            f.orientation = Multiply(inv, f.orientation);
            f.position = RelativePosition(inv, Delta(f.position, p.position));
        }
    }
    bone.invRefDist = 0;
    if (!useRestPose) return;
    Placement rest = bone.rest;
    if (parent != missing) {
        const Placement& p = bones[parent].rest;
        Quaternion inv = Inverse(p.orientation);
        Vector3 d = Delta(rest.position, p.position);
        Rotation r(inv);
        rest.position = {r.x.x*d.x + r.z.x*d.z + r.y.x*d.y,
                         r.y.y*d.y + r.x.y*d.x + r.z.y*d.z,
                         r.z.z*d.z + r.x.z*d.x + r.y.z*d.y};
        rest.orientation = Multiply(inv, rest.orientation);
        Vector3 v = rest.position;
        float square = v.x*v.x + v.y*v.y + v.z*v.z;
#if defined(_M_IX86)
        // Sqrt(float) leaves the unrounded Newton result in st(0) for the threshold comparison.
        const double length = reinterpret_cast<double(__cdecl*)(float)>(
            static_cast<float(__cdecl*)(float)>(&StdMath::Sqrt))(square);
#else
        const double length = StdMath::Sqrt(square);
#endif
        if (length > 0.0001f) bone.invRefDist = 1 / static_cast<float>(length);
    }
    Quaternion inv = Conjugate(rest.orientation);
    Rotation r(inv);
    for (unsigned i = 0; i < frameCount; ++i) {
        Placement& f = bone.frames[i].pose;
        f.orientation = Multiply(inv, f.orientation);
        Vector3 d = Delta(f.position, rest.position);
        f.position = {r.z.x*d.z + r.y.x*d.y + r.x.x*d.x,
                      r.z.y*d.z + r.y.y*d.y + r.x.y*d.x,
                      r.y.z*d.y + r.z.z*d.z + r.x.z*d.x};
    }
}

unsigned __cdecl GeometryConfigData::FindMaterial(int id) const
{
    unsigned i = 0;
    while (i < materialCount && materials[i].GetId() != id) ++i;
    return materialMap[i];
}

unsigned __cdecl GeometryConfigData::FindBone(int id) const
{
    if (id >= 0)
        for (unsigned i = 0; i < bones.Count(); ++i) if (bones[i].id == id) return i;
    return missing;
}

unsigned __cdecl GeometryConfigData::FindChunk(unsigned material) const
{
    if (material <= materialCount)
        for (unsigned i = 0; i < chunkCount; ++i) if (chunks[i].material == material) return i;
    return missing;
}

unsigned __cdecl GeometryConfigData::FindBoneChunk(const Bone* bone, unsigned n) const
{
    for (unsigned i = 0; i < bone->chunks.Count(); ++i)
        if (bone->chunks[i].chunk != missing && !n--) return i;
    return missing;
}

const char* GeometryConfigData::GetFileName() const { return fileName; }
Vector3 __cdecl GeometryConfigData::GetPosition() const { return position; }
Quaternion __cdecl GeometryConfigData::GetOrientation() const { return orientation; }
unsigned __cdecl GeometryConfigData::GetMaxVertices() const { return vertices.Count(); }
unsigned __cdecl GeometryConfigData::GetNumChunks() const
{
    return chunkCount && chunks[chunkCount-1].material == materialCount ? chunkCount-1 : chunkCount;
}
unsigned __cdecl GeometryConfigData::GetMaxInfluencePerVertex() const { return maxVertexInfluences; }
unsigned __cdecl GeometryConfigData::GetMaxInfluencePerChunk() const { return maxChunkInfluences; }
Material::GeometryType __cdecl GeometryConfigData::GetPrimitiveType(unsigned) const { return Material::GEOMETRY_TRIANGLES; }
unsigned __cdecl GeometryConfigData::GetNumPrimitives(unsigned i) const { return GetNumIndices(i)/3; }
unsigned __cdecl GeometryConfigData::GetNumVertices(unsigned i) const { return chunks[i].vertices; }
unsigned __cdecl GeometryConfigData::GetNumIndices(unsigned i) const { return chunks[i].indices; }
unsigned __cdecl GeometryConfigData::GetNumFaceNormals(unsigned i) const
{
    return chunks[i].faceNormals ? chunks[i].indices/3 : 0;
}
unsigned __cdecl GeometryConfigData::GetNumTexCoordSets(unsigned i) const
{
    return chunks[i].texSets == missing ? 0 : chunks[i].texSets;
}
unsigned __cdecl GeometryConfigData::GetMaxInfluence(unsigned i) const { return chunks[i].maxInfluence; }

void __cdecl GeometryConfigData::GetPositions(unsigned i, const Output<Vector3>& out) const
{
    const Chunk& c = chunks[i];
    for (unsigned j = 0; j < c.vertices; ++j) At(out,j) = vertices[order[c.start+j]].position;
}

void __cdecl GeometryConfigData::GetTexCoords(unsigned i, unsigned set, const Output<Vector2>& out) const
{
    const Chunk& c = chunks[i];
    if (!c.vertices) return;
    const unsigned* indices = order.data + c.start;
    unsigned s = 0;
    for (; s < texSets; ++s) {
        Vector2 v = uv[s][*indices];
        if ((v.x != -FLT_MAX || v.y != -FLT_MAX) && !set--) break;
    }
    materials[c.material].CropUV(uv[s], c.vertices, indices, out);
}

void __cdecl GeometryConfigData::GetIndices(unsigned i, unsigned short* out) const
{
    const Chunk& c = chunks[i];
    unsigned n = 0;
    for (unsigned j = 0; j < faces.Count() && n < c.indices; ++j) {
        if (faces[j].material != c.material) continue;
        for (unsigned index : faces[j].indices) out[n++] = static_cast<unsigned short>(remap[index] - c.start);
    }
}

void __cdecl GeometryConfigData::GetVertexNormals(unsigned i, const Output<Vector3>& out) const
{
    const Chunk& c = chunks[i];
    for (unsigned j = 0; j < c.vertices; ++j) At(out,j) = vertices[order[c.start+j]].normal;
}

void __cdecl GeometryConfigData::GetVertexColors(unsigned i, const Output<unsigned long>& out,
                                               unsigned long fallback, bool primary) const
{
    const Chunk& c = chunks[i];
    if (!(primary ? c.diffuse : c.secondary)) {
        for (unsigned j = 0; j < c.vertices; ++j) At(out,j) = primary ? fallback : 0;
        return;
    }
    for (unsigned j = 0; j < c.vertices; ++j) {
        const Vertex& v = vertices[order[c.start+j]];
        Vector3 color = primary ? v.diffuse : v.secondary;
        float opacity = (primary ? c.alpha : c.secondaryAlpha) ? (primary ? v.alpha : v.secondaryAlpha) : 1;
        At(out,j) = Channel(color.x) | Channel(color.y)<<8 | Channel(color.z)<<16 | Channel(opacity)<<24;
    }
}

void __cdecl GeometryConfigData::GetFaceNormals(unsigned i, Vector3* out) const
{
    const Chunk& c = chunks[i];
    unsigned n = 0;
    for (unsigned j = 0; j < faces.Count() && n < c.indices/3; ++j)
        if (faces[j].material == c.material) out[n++] = faces[j].normal;
}

PString __cdecl GeometryConfigData::GetMaterialName(unsigned i) const { return materials[chunks[i].material].GetName(); }
const GeometryConfigData::TextureList& __cdecl GeometryConfigData::GetMaterialTextureList(unsigned i) const
{
    return materials[chunks[i].material].GetTextureList();
}
bool __cdecl GeometryConfigData::GetMaterialTwoSided(unsigned i) const { return materials[chunks[i].material].GetTwoSided(); }
float __cdecl GeometryConfigData::GetMaterialOpacity(unsigned i) const { return materials[chunks[i].material].GetOpacity(); }
void __cdecl GeometryConfigData::GetDisplayMaterialProperties(unsigned i, DisplayMaterial& out) const
{
    materials[chunks[i].material].GetDisplayMaterialProperties(out);
}
void __cdecl GeometryConfigData::GetTileOptions(unsigned i, unsigned texture, bool& s, bool& t) const
{
    materials[chunks[i].material].GetTileOptions(texture, s, t);
}
// All three constant geometry/property queries share xor eax,eax; ret at RVA 0x1ee00.
unsigned long __cdecl GeometryConfigData::GetMaterialPropertiesCount(unsigned) const { return 0; }
char* __cdecl GeometryConfigData::GetMaterialProperty(unsigned, unsigned, unsigned) const { return nullptr; }
unsigned __cdecl GeometryConfigData::GetNumBones() const { return bones.Count(); }
PString __cdecl GeometryConfigData::GetBoneName(unsigned i) const { return bones[i].name; }
PString __cdecl GeometryConfigData::GetParentBoneName(unsigned i) const
{
    if (bones[i].parent < 0) return {};
    unsigned index = FindBone(bones[i].parent);
    return index == missing ? PString{} : bones[index].name;
}
Vector3 __cdecl GeometryConfigData::GetBonePosition(unsigned i) const { return bones[i].relative.position; }
Quaternion __cdecl GeometryConfigData::GetBoneOrientation(unsigned i) const { return bones[i].relative.orientation; }
float __cdecl GeometryConfigData::GetBoneInvRefDist(unsigned i) const { return bones[i].invRefDist; }
unsigned __cdecl GeometryConfigData::GetBoneChunks(unsigned i) const
{
    unsigned count = 0;
    for (unsigned j = 0; j < bones[i].chunks.Count(); ++j) count += bones[i].chunks[j].chunk != missing;
    return count;
}
unsigned __cdecl GeometryConfigData::GetInfluenceGeomChunk(unsigned i, unsigned j) const
{
    return bones[i].chunks[FindBoneChunk(&bones[i], j)].chunk;
}
unsigned __cdecl GeometryConfigData::GetNumInfluenceVertices(unsigned i, unsigned j) const
{
    return bones[i].chunks[FindBoneChunk(&bones[i], j)].vertices.Count();
}
void __cdecl GeometryConfigData::GetInfluenceVertices(unsigned i, unsigned j, InfluenceVertex* out) const
{
    const BoneChunk& c = bones[i].chunks[FindBoneChunk(&bones[i], j)];
    for (unsigned k = 0; k < c.vertices.Count(); ++k) {
        out[k] = c.vertices[k];
        out[k].index = remap[out[k].index] - chunks[c.chunk].start;
    }
}

unsigned __cdecl GeometryConfigData::GetNumFrames() const { return frameCount; }
unsigned __cdecl GeometryConfigData::GetFrameRate() const { return rate; }
unsigned __cdecl GeometryConfigData::GetNumEvents() const { return events.Count(); }
unsigned __cdecl GeometryConfigData::GetEventFrameNum(unsigned i) const { return events[i].frame; }
unsigned __cdecl GeometryConfigData::GetEventType(unsigned i) const { return events[i].type; }
const PString& __cdecl GeometryConfigData::GetEventName(unsigned i) const { return events[i].name; }
int __cdecl GeometryConfigData::GetRootBoneId() const { return root; }
void __cdecl GeometryConfigData::GetBonePlacements(int index, Placement* out) const
{
    for (unsigned i = 0; i < frameCount; ++i) out[i] = bones[index].frames[i].pose;
}
bool __cdecl GeometryConfigData::IsAnimationBoneScaled() const { return scaled; }
float __cdecl GeometryConfigData::GetAnimationErrorTolerance() const { return tolerance; }
const PString& __cdecl GeometryConfigData::GetAnimationErrorOverrideUser() const { return overrideUser; }
void __cdecl GeometryConfigData::GetBoneScaling(int index, Vector3* out) const
{
    for (unsigned i = 0; i < frameCount; ++i) out[i] = bones[index].frames[i].scale;
}
unsigned __cdecl GeometryConfigData::GetBoneNumChildren(int index) const { return index < 0 ? 0 : bones[index].children; }
int __cdecl GeometryConfigData::GetBoneChildId(int index, unsigned child) const
{
    if (index >= 0)
        for (unsigned i = 0; i < bones.Count(); ++i)
            if (bones[i].parent == bones[index].id && !child--) return i;
    return -1;
}
unsigned __cdecl GeometryConfigData::GetNumAttachments() const { return attachments.Count(); }
PString __cdecl GeometryConfigData::GetAttachmentName(unsigned i) const { return attachments[i].name; }
Quaternion __cdecl GeometryConfigData::GetAttachmentOrientation(unsigned i) const { return attachments[i].pose.orientation; }
Vector3 __cdecl GeometryConfigData::GetAttachmentPosition(unsigned i) const { return attachments[i].pose.position; }
bool __cdecl GeometryConfigData::GetBuildNeighborArray() const { return buildNeighbors; }
bool __cdecl GeometryConfigData::GetDefaultMaterialColor() const { return defaultColor; }
bool __cdecl GeometryConfigData::GetDisableAutoBillboard() const { return disableBillboard; }
PString __cdecl GeometryConfigData::GetTexturesRoot() const { return texturesRoot; }
const PString& __cdecl GeometryConfigData::GetXRefFileName() const { return xref; }
void __cdecl GeometryConfigData::SetXRefFileName(const PString& name) { xref = name; }

}
