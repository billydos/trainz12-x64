#pragma once

#include <jet/FastDynamicArray.h>
#include <jet/Geometry.h>
#include <jet/Math.h>
#include <jet/PString.h>

namespace Jet {

template <class Object>
class AutoReference;
class Particle;
class Transformation;

struct InfluenceChunk {
    struct Vertex {
        unsigned int index;
        float weight;
        Vector3 position;
    };

    unsigned int chunkIndex = 0;
    AutoReferenceArray<Vertex> vertices;

    JET_HEAP_ARRAYS
};
JET_LAYOUT32(sizeof(InfluenceChunk::Vertex) == 0x14);
JET_LAYOUT32(sizeof(InfluenceChunk) == 8);

class InfluenceBone {
    friend class InfluenceMesh;

public:
    JET_HEAP_ARRAYS

    struct ChunkData {
        bool hardware = false;
        unsigned int count = 0;
        InfluenceChunk* chunks = nullptr;

        ~ChunkData() { delete[] chunks; }
        JET_HEAP_ARRAYS
    };

    InfluenceBone();
    InfluenceBone(const InfluenceBone& other);
    ~InfluenceBone();
    InfluenceBone& __cdecl operator=(const InfluenceBone& other);

    void __cdecl SetName(const PString& value);
    const PString& __cdecl GetName() const;
    void __cdecl SetParentName(const PString& value);
    const PString& __cdecl GetParentName() const;
    void __cdecl SetOrientation(const Quaternion& value);
    const Quaternion& __cdecl GetOrientation() const;
    void __cdecl SetPosition(const Vector3& value);
    const Vector3& __cdecl GetPosition() const;
    const Matrix4* __cdecl GetTransform() const;
    unsigned int __cdecl GetNumChunkArrays() const;
    ChunkData* __cdecl GetChunkDataArray();
    const ChunkData* __cdecl GetChunkDataArray() const;
    void __cdecl Add(InfluenceBone* child);
    void __cdecl AttachTo(Particle* root);
    void __cdecl SetInitial(const Matrix4& parent);
    void __cdecl Update(const Matrix4& parent);
    void __cdecl Update(unsigned int arrayIndex, const Transformation& parent, unsigned int chunkCount,
                        AutoReference<GeometryChunk>* geometry);

protected:
    void __cdecl CreateChunkArrays(unsigned int count);

private:
    void Compose(const Matrix4& parent, bool initial);
    const Vector3* GeometryScale() const;

    PString name;
    PString parentName;
    Matrix4 transform;
    Matrix4 inverseInitial;
    Particle* particle;
    unsigned int arrayCount;
    ChunkData* arrays;
    Quaternion orientation;
    Vector3 position;
    FastDynamicArray<InfluenceBone*, 13> children;
};
JET_LAYOUT32(sizeof(InfluenceBone::ChunkData) == 0x0c);
JET_LAYOUT32(sizeof(InfluenceBone) == 0xb4);

}
