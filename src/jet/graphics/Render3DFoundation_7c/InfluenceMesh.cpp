#include "InfluenceMesh.h"

#include "../../core/KernelStandard_7c/X87.h"
#include "../Render3DCore_7c/SimpleRemain.h"
#include <jet/InputSystem.h>

namespace Jet {
namespace {

constexpr Matrix4 identity = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};

void CopyPosition(Vector3& target, const Vector3& source)
{
    X87Copy(target.x, source.x);
    X87Copy(target.y, source.y);
    X87Copy(target.z, source.z);
}

void LoadChunk(InfluenceChunk& target, const InfluenceDefinition::Chunk& source)
{
    target.chunkIndex = source.chunkIndex;
    if (!source.vertexCount) return;
    target.vertices.block = AutoReferenceArray<InfluenceChunk::Vertex>::Make(source.vertexCount);
    for (unsigned int index = 0; index < source.vertexCount; ++index) {
        const auto& input = source.vertices[index];
        auto& output = target.vertices.Data()[index];
        output.index = input.index;
        X87Copy(output.weight, input.weight);
        CopyPosition(output.position, input.position);
    }
}

void ShareChunk(InfluenceChunk& target, const InfluenceChunk& source)
{
    target.chunkIndex = source.chunkIndex;
    target.vertices.Share(source.vertices.block);
}

}

InfluenceDefinition::Chunk::~Chunk()
{
    if (vertices) Alloc::Delete(vertices);
    vertices = nullptr;
}

InfluenceDefinition::InfluenceDefinition() = default;
InfluenceDefinition::InfluenceDefinition(const InfluenceDefinition& other) = default;

InfluenceDefinition::~InfluenceDefinition()
{
    delete[] chunks;
    chunks = nullptr;
}

InfluenceDefinition& InfluenceDefinition::operator=(const InfluenceDefinition& other)
{
    name = other.name;
    parentName = other.parentName;
    CopyPosition(position, other.position);
    for (unsigned int index = 0; index < 9; ++index) X87Copy(rotation.m[index], other.rotation.m[index]);
    chunkCount = other.chunkCount;
    chunks = other.chunks;
    return *this;
}

InfluenceMesh::InfluenceMesh() = default;
InfluenceMesh::InfluenceMesh(const InfluenceMesh& other) = default;
InfluenceMesh& InfluenceMesh::operator=(const InfluenceMesh& other) = default;

InfluenceMesh::~InfluenceMesh()
{
    delete[] bones;
    bones = nullptr;
}

unsigned int __cdecl InfluenceMesh::GetNumBones() const { return boneCount; }
InfluenceBone* __cdecl InfluenceMesh::GetInfluenceBoneArray() { return bones; }
const InfluenceBone* __cdecl InfluenceMesh::GetInfluenceBoneArray() const { return bones; }
Particle* __cdecl InfluenceMesh::GetSkeleton() const { return skeleton; }
const PString& __cdecl InfluenceMesh::GetRootBoneName() const { return root->GetName(); }

void __cdecl InfluenceMesh::SetRootBone(unsigned int index)
{
    if (index < boneCount) root = bones + index;
}

void __cdecl InfluenceMesh::CreateInfluenceBoneArray(unsigned int count, unsigned int arrayCount)
{
    delete[] bones;
    bones = nullptr;
    boneCount = count;
    root = nullptr;
    lastUpdate.RemoveAll();
    if (!count) return;

    bones = root = new InfluenceBone[count];
    for (unsigned int index = 0; index < count; ++index) bones[index].CreateChunkArrays(arrayCount);
    for (unsigned int index = 0; index < arrayCount; ++index) lastUpdate.Add(0);
}

void __cdecl InfluenceMesh::CreateHierachy()
{
    for (unsigned int index = 0; index < boneCount; ++index) {
        InfluenceBone& bone = bones[index];
        const PString& parentName = bone.GetParentName();
        if (!parentName.Length()) {
            root = &bone;
            continue;
        }
        for (unsigned int parent = 0; parent < boneCount; ++parent) {
            if (parent != index && parentName == bones[parent].GetName()) {
                bones[parent].Add(&bone);
                break;
            }
        }
    }
}

void __cdecl InfluenceMesh::InitializeBoneStructure(unsigned int count, const InfluenceDefinition* definitions,
                                                   bool hardware)
{
    CreateInfluenceBoneArray(count, 1);
    for (unsigned int index = 0; index < boneCount; ++index) {
        const auto& definition = definitions[index];
        auto& bone = bones[index];
        bone.SetName(PString(definition.name));
        bone.SetParentName(PString(definition.parentName));
        bone.SetPosition(definition.position);
        Quaternion orientation;
        orientation.Set(definition.rotation);
        bone.SetOrientation(orientation);

        auto& data = bone.GetChunkDataArray()[0];
        data.hardware = hardware;
        if (hardware) continue;
        data.count = definition.chunkCount;
        if (data.count) data.chunks = new InfluenceChunk[data.count];
        for (unsigned int chunk = 0; chunk < data.count; ++chunk)
            LoadChunk(data.chunks[chunk], definition.chunks[chunk]);
    }
    CreateHierachy();
}

void __cdecl InfluenceMesh::InitInstance(InfluenceMesh& instance) const
{
    instance.boneCount = boneCount;
    delete[] instance.bones;
    instance.bones = boneCount ? new InfluenceBone[boneCount] : nullptr;
    for (unsigned int index = 0; index < boneCount; ++index) instance.bones[index] = bones[index];
    instance.CreateHierachy();
    instance.lastUpdate.RemoveAll();
    for (unsigned int index = 0; index < lastUpdate.Count(); ++index) instance.lastUpdate.Add(0);
}

bool InfluenceMesh::AddInfluenceChunk(unsigned int boneIndex, unsigned int arrayIndex, const InfluenceChunk* chunk)
{
    if (boneIndex >= boneCount || arrayIndex >= bones[boneIndex].GetNumChunkArrays()) return false;
    auto& data = bones[boneIndex].GetChunkDataArray()[arrayIndex];
    auto* replacement = new InfluenceChunk[data.count + 1];
    for (unsigned int index = 0; index < data.count; ++index) ShareChunk(replacement[index], data.chunks[index]);
    ShareChunk(replacement[data.count], *chunk);
    ++data.count;
    delete[] data.chunks;
    data.chunks = replacement;
    return true;
}

void __cdecl InfluenceMesh::AttachTo(Particle* particle)
{
    skeleton = particle;
    for (unsigned int index = 0; index < boneCount; ++index) bones[index].AttachTo(particle);
    root->SetInitial(identity);
}

void __cdecl InfluenceMesh::AssignHardwareInfluences(unsigned int chunkCount,
                                                     AutoReference<GeometryChunk>* geometry) const
{
    for (unsigned int chunk = 0; chunk < chunkCount; ++chunk) {
        if (geometry[chunk].Get()->GetFlags() & 0x40) continue;
        for (unsigned int index = 0; index < boneCount; ++index)
            geometry[chunk].Get()->AssignInfluenceMatrix(index, bones[index].GetTransform());
    }
}

void __cdecl InfluenceMesh::ClearInfluences(unsigned int chunkCount, AutoReference<GeometryChunk>* geometry,
                                            unsigned int arrayIndex)
{
    if (bones[0].GetChunkDataArray()[arrayIndex].hardware) return;
    for (unsigned int chunk = 0; chunk < chunkCount; ++chunk) {
        auto* target = geometry[chunk].Get();
        const auto positions = target->GetVector3Array(VIT_POSITION, 0);
        const unsigned int count = target->GetNumVertices();
        const unsigned int stride = positions.stride & ~3u;
        auto* base = reinterpret_cast<unsigned char*>(positions.data);
        for (unsigned int index = 0; index < count; ++index)
            *reinterpret_cast<Vector3*>(base + index * stride) = {};
    }
}

void __cdecl InfluenceMesh::UpdateInfluences(unsigned int chunkCount, AutoReference<GeometryChunk>* geometry,
                                             unsigned int frame, unsigned int arrayIndex)
{
    if (frame && lastUpdate[arrayIndex] == frame) return;
    lastUpdate[arrayIndex] = frame;
    if (bones[0].GetChunkDataArray()[arrayIndex].hardware) {
        root->Update(identity);
    } else {
        Transformation parent;
        ClearInfluences(chunkCount, geometry, arrayIndex);
        root->Update(arrayIndex, parent, chunkCount, geometry);
    }
}

}
