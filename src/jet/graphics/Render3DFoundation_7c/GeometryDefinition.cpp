#include "GeometryDefinition.h"
#include "GeometryConfigData.h"
#include "ParticleBone.h"
#include "../../core/KernelStandard_7c/X87.h"

#include <jet/Render3DCoreScene.h>
#include <cstring>

namespace Jet {
namespace {

Quaternion CopyRotation(const Quaternion& src)
{
    Quaternion out;
    X87Copy(out.x, src.x);
    X87Copy(out.y, src.y);
    X87Copy(out.z, src.z);
    X87Copy(out.w, src.w);
    return out;
}

void CopyPosition(Vector3& dst, const Vector3& src)
{
    X87Copy(dst.x, src.x);
    X87Copy(dst.y, src.y);
    X87Copy(dst.z, src.z);
}

template <class T, unsigned N>
const T& At(const DynamicArray<T, N>& list, unsigned index)
{
    auto* chunk = list.head;
    while (index >= chunk->count) {
        index -= chunk->count;
        chunk = chunk->next;
    }
    return chunk->data[index];
}

}

GeometryDefinitionBase::GeometryDefinitionBase() = default;
GeometryDefinitionBase::GeometryDefinitionBase(const GeometryDefinitionBase&) = default;
GeometryDefinitionBase& GeometryDefinitionBase::operator=(const GeometryDefinitionBase&) = default;

template <class T>
void GeometryDefinitionGeneric::Owned<T>::Clear()
{
    auto* block = this->block;
    if (block && !--block->refs) {
        for (unsigned i = 0; i < block->count; ++i) block->data[i].~AutoReference<T>();
        Alloc::Delete(block);
    }
    this->block = nullptr;
}

template <class T>
GeometryDefinitionGeneric::Owned<T>::~Owned() { Clear(); }

template <class T>
void GeometryDefinitionGeneric::Owned<T>::Bind(const AutoReferenceArray<AutoReference<T>>& source)
{
    if (this->block == source.block) return;
    Clear();
    this->Share(source.block);
}

GeometryDefinitionGeneric::GeometryDefinitionGeneric() = default;
GeometryDefinitionGeneric::GeometryDefinitionGeneric(const GeometryDefinitionGeneric& other)
    : GeometryDefinitionBase(other), chunks(other.chunks), materials(other.materials), position(other.position),
      orientation(CopyRotation(other.orientation)), box(other.box), skeleton(other.skeleton), mesh(other.mesh),
      references(other.references), bones(other.bones), boneMap(other.boneMap), attachments(other.attachments) {}

GeometryDefinitionGeneric& GeometryDefinitionGeneric::operator=(const GeometryDefinitionGeneric& other)
{
    chunks.Bind(other.chunks);
    materials.Bind(other.materials);
    CopyPosition(position, other.position);
    orientation = CopyRotation(other.orientation);
    box = other.box;
    // Retail copies the owning pointers as-is, not another instance of the skeleton.
    skeleton = other.skeleton;
    mesh = other.mesh;
    references.RemoveAll();
    references.AppendChunks(other.references);
    bones = other.bones;
    boneMap = other.boneMap;
    attachments = other.attachments;
    return *this;
}

GeometryDefinitionGeneric::~GeometryDefinitionGeneric()
{
    delete skeleton;
    skeleton = nullptr;
    delete mesh;
    mesh = nullptr;
}

bool __cdecl GeometryDefinitionGeneric::Init(const Vector3& pos, const Quaternion& rotation, const OrientedBox& bounds,
                                             MeshChunks geometry, MeshMaterials surfaces)
{
    CopyPosition(position, pos);
    orientation = CopyRotation(rotation);
    box = bounds;
    chunks.Bind(geometry);
    materials.Bind(surfaces);
    return chunks.Count() == materials.Count();
}

bool __cdecl GeometryDefinitionGeneric::Init(const Vector3& pos, const Quaternion& rotation, const OrientedBox& bounds,
                                             MeshChunks geometry, MeshMaterials surfaces, const Particle* root,
                                             const ReferencePointList& points)
{
    if (!Init(pos, rotation, bounds, geometry, surfaces)) return false;
    if (root) {
        skeleton = root->CreateInstance();
        ExtractBones(skeleton);
        ExtractAttachments(skeleton);
    }
    references.RemoveAll();
    references.AppendChunks(points);
    return true;
}

bool __cdecl GeometryDefinitionGeneric::Init(const Vector3& pos, const Quaternion& rotation, const OrientedBox& bounds,
                                             MeshChunks geometry, MeshMaterials surfaces, const Particle* root,
                                             const InfluenceMesh* influences, const ReferencePointList& points)
{
    if (!Init(pos, rotation, bounds, geometry, surfaces, root, points)) return false;
    if (!influences) return true;
    if (bones.Count() != influences->GetNumBones()) return false;
    mesh = new InfluenceMesh;
    influences->InitInstance(*mesh);
    for (unsigned i = 0; i < bones.Count(); ++i) {
        unsigned j = 0;
        while (j < mesh->boneCount && mesh->bones[j].GetName() != bones[i]->GetName()) ++j;
        if (j == mesh->boneCount) return false;
        boneMap.Add(&mesh->bones[j]);
    }
    return true;
}

void GeometryDefinitionGeneric::ExtractBones(Particle* particle)
{
    if (auto* bone = dynamic_cast<ParticleBone*>(particle)) bones.Add(bone);
    for (auto* child = particle->_head; child; child = child->_next) ExtractBones(child);
}

void GeometryDefinitionGeneric::ExtractAttachments(Particle* particle)
{
    if (auto* point = dynamic_cast<AttachmentPoint*>(particle)) attachments.Add(point);
    for (auto* child = particle->_head; child; child = child->_next) ExtractAttachments(child);
}

Vector3 __cdecl GeometryDefinitionGeneric::GetPosition() const { return position; }
Quaternion __cdecl GeometryDefinitionGeneric::GetOrientation() const { return CopyRotation(orientation); }
OrientedBox __cdecl GeometryDefinitionGeneric::GetOrientedBox() const { return box; }
unsigned __cdecl GeometryDefinitionGeneric::GetNumChunks() const { return chunks.Count(); }

Material::GeometryType __cdecl GeometryDefinitionGeneric::GetPrimitiveType(unsigned chunk) const
{
    switch (Chunk(chunk).GetFlags() & 31) {
    case 0: return static_cast<Material::GeometryType>(5);
    case 1: return static_cast<Material::GeometryType>(3);
    case 2: return static_cast<Material::GeometryType>(4);
    case 8: return static_cast<Material::GeometryType>(1);
    case 16: return static_cast<Material::GeometryType>(2);
    default: return Material::GEOMETRY_TRIANGLES;
    }
}

unsigned __cdecl GeometryDefinitionGeneric::GetNumPrimitives(unsigned i) const { return Chunk(i).GetNumPrimitives(); }
unsigned __cdecl GeometryDefinitionGeneric::GetNumVertices(unsigned i) const { return Chunk(i).GetNumVertices(); }
unsigned __cdecl GeometryDefinitionGeneric::GetNumIndices(unsigned i) const { return Chunk(i).GetNumIndices(); }
unsigned __cdecl GeometryDefinitionGeneric::GetNumFaceNormals(unsigned i) const { return Chunk(i).GetNumFaceNormals(); }

unsigned __cdecl GeometryDefinitionGeneric::GetNumTexCoordSets(unsigned chunk) const
{
    const auto& type = Chunk(chunk).GetVertexType(0);
    unsigned count = 0;
    for (int i = 15; i < 22; ++i)
        if (type.GetItem(static_cast<VertexItemType>(i))) ++count;
    return count;
}

void __cdecl GeometryDefinitionGeneric::GetIndices(unsigned i, unsigned short* out) const
{
    const auto& chunk = Chunk(i);
    std::memcpy(out, chunk.GetIndexArray(), chunk.GetNumIndices() * sizeof(*out));
}

void __cdecl GeometryDefinitionGeneric::GetFaceNormals(unsigned i, Vector3* out) const
{
    // 0x16ab0 uses the primitive count, not the face normal count.
    const auto& chunk = Chunk(i);
    std::memcpy(out, chunk.GetFaceNormalArray(), chunk.GetNumPrimitives() * sizeof(*out));
}

unsigned __cdecl GeometryDefinitionGeneric::GetNumChunkVertexTypes(unsigned chunk) const
{
    const auto& type = Chunk(chunk).GetVertexType(0);
    const auto* streams = type.GetStreamList();
    const unsigned n = type.GetNumStreams();
    unsigned count = 0;
    for (unsigned i = 0; i < n; ++i)
        for (unsigned j = 0; j < streams[i].capacity; ++j)
            if (streams[i].items[j].sharedWith < 0) ++count;
    return count;
}

bool GeometryDefinitionGeneric::GetStreamItemIndex(unsigned chunk, unsigned index, unsigned& stream, unsigned& item) const
{
    const auto& type = Chunk(chunk).GetVertexType(0);
    const auto* streams = type.GetStreamList();
    const unsigned n = type.GetNumStreams();
    for (unsigned i = 0; i < n; ++i) {
        for (unsigned j = 0; j < streams[i].capacity; ++j) {
            if (streams[i].items[j].sharedWith >= 0) continue;
            if (!index--) {
                stream = i;
                item = j;
                return true;
            }
        }
    }
    return false;
}

void __cdecl GeometryDefinitionGeneric::GetVertexTypeData(unsigned chunk, unsigned index, String& name,
                                                          unsigned& count, DVertexItemDataType& type) const
{
    const auto* streams = Chunk(chunk).GetVertexType(0).GetStreamList();
    unsigned stream, item;
    if (!GetStreamItemIndex(chunk, index, stream, item)) return;
    const auto& entry = streams[stream].items[item];
    name = entry.name;
    count = entry.count;
    type = static_cast<DVertexItemDataType>(entry.dataType);
}

void __cdecl GeometryDefinitionGeneric::GetVertexTypePointer(unsigned chunk, unsigned index, void*& ptr,
                                                             unsigned& stride) const
{
    const auto* streams = Chunk(chunk).GetVertexType(0).GetStreamList();
    unsigned stream, item;
    if (!GetStreamItemIndex(chunk, index, stream, item)) return;
    const auto* base = static_cast<const char*>(Chunk(chunk).GetVertexArray(0, stream));
    ptr = const_cast<char*>(base) + streams[stream].items[item].offset;
    stride = streams[stream].stride;
}

PString __cdecl GeometryDefinitionGeneric::GetMaterialName(unsigned i) const { return Surface(i).decoratedName; }
const MeshTextures& __cdecl GeometryDefinitionGeneric::GetMaterialTextureList(unsigned i) const
{
    return MeshTextureList(Surface(i));
}
bool __cdecl GeometryDefinitionGeneric::GetMaterialTwoSided(unsigned i) const { return (Surface(i).flags & 1) != 0; }
float __cdecl GeometryDefinitionGeneric::GetMaterialOpacity(unsigned i) const { return Surface(i).opacity; }
void __cdecl GeometryDefinitionGeneric::GetDisplayMaterialProperties(unsigned i, DisplayMaterial& out) const
{
    out = Surface(i).properties;
}
unsigned __cdecl GeometryDefinitionGeneric::GetNumMaterialProperties(unsigned i) const { return Surface(i).GetNumProperties(); }
void __cdecl GeometryDefinitionGeneric::GetMaterialProperty(unsigned i, unsigned property, String& name, String& value) const
{
    const auto& list = reinterpret_cast<const DynamicArray<MaterialProperty, 7>&>(Surface(i).propertyList);
    const auto& entry = At(list, property);
    name = entry.key;
    value = entry.value;
}

PString GeometryDefinitionGeneric::ParentName(Particle* node) const
{
    Particle* parent = node->GetParent();
    return parent && node != skeleton ? parent->GetName() : PString();
}

unsigned __cdecl GeometryDefinitionGeneric::GetNumBones() const { return bones.Count(); }
PString __cdecl GeometryDefinitionGeneric::GetBoneName(unsigned i) const { return bones[i]->GetName(); }
PString __cdecl GeometryDefinitionGeneric::GetBoneParentName(unsigned i) const { return ParentName(bones[i]); }
Vector3 __cdecl GeometryDefinitionGeneric::GetBonePosition(unsigned i) const { return bones[i]->GetPosition(); }
Quaternion __cdecl GeometryDefinitionGeneric::GetBoneOrientation(unsigned i) const
{
    return CopyRotation(bones[i]->GetOrientation());
}

const InfluenceBone::ChunkData* GeometryDefinitionGeneric::BoneChunks(unsigned bone, unsigned array) const
{
    if (!mesh || array >= boneMap[bone]->GetNumChunkArrays()) return nullptr;
    return boneMap[bone]->GetChunkDataArray() + array;
}

unsigned __cdecl GeometryDefinitionGeneric::GetNumBoneChunks(unsigned bone, unsigned array) const
{
    const auto* data = BoneChunks(bone, array);
    return data ? data->count : 0;
}

unsigned __cdecl GeometryDefinitionGeneric::GetInfluenceGeomChunk(unsigned bone, unsigned array, unsigned chunk) const
{
    const auto* data = BoneChunks(bone, array);
    return data ? data->chunks[chunk].chunkIndex : 0;
}

void __cdecl GeometryDefinitionGeneric::GetInfluenceVertices(unsigned bone, unsigned array, unsigned chunk,
                                                             AutoReferenceArray<InfluenceVertex>& out) const
{
    if (!mesh) return; // No mesh leaves the caller's block intact; a missing array clears it.
    const auto* data = BoneChunks(bone, array);
    using Block = AutoReferenceArray<InfluenceVertex>::Block;
    static_assert(sizeof(InfluenceVertex) == sizeof(InfluenceChunk::Vertex));
    out.Share(data ? reinterpret_cast<Block*>(data->chunks[chunk].vertices.block) : nullptr);
}

unsigned __cdecl GeometryDefinitionGeneric::GetNumAttachments() const { return attachments.Count() + references.Count(); }
PString __cdecl GeometryDefinitionGeneric::GetAttachmentName(unsigned i) const
{
    return i < attachments.Count() ? attachments[i]->GetName() : At(references, i - attachments.Count()).name;
}
PString __cdecl GeometryDefinitionGeneric::GetAttachmentParent(unsigned i) const
{
    return i < attachments.Count() ? ParentName(attachments[i]) : PString();
}
Quaternion __cdecl GeometryDefinitionGeneric::GetAttachmentOrientation(unsigned i) const
{
    return CopyRotation(i < attachments.Count() ? attachments[i]->GetOrientation()
                                                 : At(references, i - attachments.Count()).orientation);
}
Vector3 __cdecl GeometryDefinitionGeneric::GetAttachmentPosition(unsigned i) const
{
    return i < attachments.Count() ? attachments[i]->GetPosition() : At(references, i - attachments.Count()).position;
}

}
