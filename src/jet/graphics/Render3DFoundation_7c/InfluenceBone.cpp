#include "InfluenceBone.h"

#include "../../core/KernelStandard_7c/X87.h"
#include "../Render3DCore_7c/SimpleRemain.h"
#include <jet/InputSystem.h>

#include <new>

namespace Jet {
namespace {

constexpr Matrix4 identity = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};

void AssignName(PString& target, const PString& value)
{
    if (target.node) PString::Cache()->Destroy(target.node);
    ::new (&target) PString(value);
}

void CopyMatrix(Matrix4& target, const Matrix4& source)
{
    for (unsigned int index = 0; index < 16; ++index) X87Copy(target.m[index], source.m[index]);
}

void PreMultiply(const Matrix4& left, Matrix4& target)
{
    const Matrix4 right = target;
    for (unsigned int column = 0; column < 4; ++column) {
        const float* values = right.m + column;
        target.m[column] = ((left.m[1] * values[4] + left.m[3] * values[12]) + left.m[2] * values[8])
                           + left.m[0] * values[0];
        for (unsigned int offset = 4; offset < 16; offset += 4) {
            const float* row = left.m + offset;
            target.m[offset + column] = ((row[3] * values[12] + row[2] * values[8]) + row[0] * values[0])
                                      + values[4] * row[1];
        }
    }
}

void ScaleRows(float* matrix, unsigned int stride, const Vector3& scale)
{
    for (unsigned int column = 0; column < 3; ++column) {
        matrix[column] *= scale.x;
        matrix[stride + column] *= scale.y;
        matrix[2 * stride + column] *= scale.z;
    }
}

}

InfluenceBone::InfluenceBone()
    : transform(identity), inverseInitial(identity), particle(nullptr), arrayCount(0), arrays(nullptr)
{
}

InfluenceBone::InfluenceBone(const InfluenceBone& other)
    : name(other.name), parentName(other.parentName), transform(other.transform), inverseInitial(other.inverseInitial),
      particle(other.particle), arrayCount(other.arrayCount), arrays(other.arrays), position(other.position)
{
    SetOrientation(other.orientation);
    children.AppendChunks(other.children);
}

InfluenceBone::~InfluenceBone()
{
    delete[] arrays;
    arrays = nullptr;
}

InfluenceBone& __cdecl InfluenceBone::operator=(const InfluenceBone& other)
{
    SetName(other.name);
    SetParentName(other.parentName);
    particle = other.particle;
    SetOrientation(other.orientation);
    SetPosition(other.position);
    CopyMatrix(transform, other.transform);
    CopyMatrix(inverseInitial, other.inverseInitial);
    CreateChunkArrays(other.arrayCount);
    for (unsigned int index = 0; index < arrayCount; ++index) {
        ChunkData& target = arrays[index];
        const ChunkData& source = other.arrays[index];
        target.hardware = source.hardware;
        target.count = source.count;
        if (target.count) target.chunks = new InfluenceChunk[target.count];
        for (unsigned int chunk = 0; chunk < target.count; ++chunk) {
            target.chunks[chunk].chunkIndex = source.chunks[chunk].chunkIndex;
            target.chunks[chunk].vertices.Share(source.chunks[chunk].vertices.block);
        }
    }
    return *this;
}

void __cdecl InfluenceBone::CreateChunkArrays(unsigned int count)
{
    arrayCount = 0;
    delete[] arrays;
    arrays = nullptr;
    arrayCount = count;
    if (count) arrays = new ChunkData[count];
}

void __cdecl InfluenceBone::SetName(const PString& value) { AssignName(name, value); }
const PString& __cdecl InfluenceBone::GetName() const { return name; }
void __cdecl InfluenceBone::SetParentName(const PString& value) { AssignName(parentName, value); }
const PString& __cdecl InfluenceBone::GetParentName() const { return parentName; }

void __cdecl InfluenceBone::SetOrientation(const Quaternion& value)
{
    X87Copy(orientation.x, value.x);
    X87Copy(orientation.y, value.y);
    X87Copy(orientation.z, value.z);
    X87Copy(orientation.w, value.w);
}

const Quaternion& __cdecl InfluenceBone::GetOrientation() const { return orientation; }

void __cdecl InfluenceBone::SetPosition(const Vector3& value)
{
    X87Copy(position.x, value.x);
    X87Copy(position.y, value.y);
    X87Copy(position.z, value.z);
}

const Vector3& __cdecl InfluenceBone::GetPosition() const { return position; }
const Matrix4* __cdecl InfluenceBone::GetTransform() const { return &transform; }
unsigned int __cdecl InfluenceBone::GetNumChunkArrays() const { return arrayCount; }
InfluenceBone::ChunkData* __cdecl InfluenceBone::GetChunkDataArray() { return arrays; }
const InfluenceBone::ChunkData* __cdecl InfluenceBone::GetChunkDataArray() const { return arrays; }
void __cdecl InfluenceBone::Add(InfluenceBone* child) { children.Add(child); }

void __cdecl InfluenceBone::AttachTo(Particle* root)
{
    particle = root->GetName() == name ? root : root->FindByName(name);
}

const Vector3* InfluenceBone::GeometryScale() const
{
    if (!particle || particle->GetID() != 0x17) return nullptr;
    struct BoneTransform {
        Matrix4 cachedModelView;
        bool identityScale;
        Vector3 scale;
    };
    JET_LAYOUT32(sizeof(Particle) + offsetof(BoneTransform, scale) == 0x170);
    const auto* bone = reinterpret_cast<const BoneTransform*>(particle + 1);
    return bone->identityScale ? nullptr : &bone->scale;
}

void InfluenceBone::Compose(const Matrix4& parent, bool initial)
{
    Matrix4 rotation;
    rotation.SetRotFromQuaternion(particle ? particle->GetOrientation() : orientation);
    const Vector3 offset = particle ? particle->GetPosition() : position;
    CopyMatrix(transform, parent);
    for (unsigned int column = 0; column < 3; ++column) {
        float* values = transform.m + column;
        const float second = values[4] * offset.y;
        const float third = values[8] * offset.z;
        values[12] = ((initial ? third + second : second + third) + values[0] * offset.x) + values[12];
    }
    PreMultiply(rotation, transform);
}

void __cdecl InfluenceBone::SetInitial(const Matrix4& parent)
{
    Compose(parent, true);
    if (particle) {
        CopyMatrix(inverseInitial, transform);
        inverseInitial.Invert();
    }
    for (auto child = children.First(); child != children.End(); ++child) (*child)->SetInitial(transform);
}

void __cdecl InfluenceBone::Update(const Matrix4& parent)
{
    Compose(parent, false);
    for (auto child = children.First(); child != children.End(); ++child) (*child)->Update(transform);
    if (particle) {
        if (const Vector3* scale = GeometryScale()) ScaleRows(transform.m, 4, *scale);
        PreMultiply(inverseInitial, transform);
    }
}

void __cdecl InfluenceBone::Update(unsigned int arrayIndex, const Transformation& parent, unsigned int chunkCount,
                                   AutoReference<GeometryChunk>* geometry)
{
    Transformation current;
    Matrix4 rotation;
    rotation.SetRotFromQuaternion(particle ? particle->GetOrientation() : orientation);
    const Matrix3 basis = {{rotation.m[0], rotation.m[1], rotation.m[2], rotation.m[4], rotation.m[5],
                            rotation.m[6], rotation.m[8], rotation.m[9], rotation.m[10]}};
    parent.MultiplyTransform(basis, particle ? particle->GetPosition() : position, current);
    for (auto child = children.First(); child != children.End(); ++child)
        (*child)->Update(arrayIndex, current, chunkCount, geometry);
    if (const Vector3* scale = GeometryScale()) ScaleRows(current.rotation.m, 3, *scale);

    const ChunkData& data = arrays[arrayIndex];
    for (unsigned int index = 0; index < data.count; ++index) {
        const InfluenceChunk& chunk = data.chunks[index];
        GeometryChunk* target = geometry[chunk.chunkIndex].Get();
        const auto positions = target->GetVector3Array(VIT_POSITION, 0);
        const unsigned int vertexCount = target->GetNumVertices();
        for (unsigned int vertex = 0; vertex < chunk.vertices.Count(); ++vertex) {
            const auto& input = chunk.vertices.Data()[vertex];
            if (input.index >= vertexCount) continue;
            const Vector3 point = current.Transform(input.position);
            auto* base = reinterpret_cast<unsigned char*>(positions.data);
            auto& output = *reinterpret_cast<Vector3*>(base + positions.stride * input.index);
            output.x += point.x * input.weight;
            output.y = point.y * input.weight + output.y;
            output.z = point.z * input.weight + output.z;
        }
    }
}

}
