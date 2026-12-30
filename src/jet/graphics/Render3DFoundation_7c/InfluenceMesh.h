#pragma once

#include "InfluenceBone.h"

#include <jet/DynamicArray.h>

namespace Jet {

struct InfluenceDefinition {
    struct Chunk {
        unsigned int chunkIndex;
        unsigned int vertexCount;
        InfluenceChunk::Vertex* vertices = nullptr;

        ~Chunk();
        JET_HEAP_ARRAYS
    };

    InfluenceDefinition();
    InfluenceDefinition(const InfluenceDefinition& other);
    ~InfluenceDefinition();
    InfluenceDefinition& operator=(const InfluenceDefinition& other);

    String name;
    String parentName;
    Vector3 position;
    Matrix3 rotation;
    unsigned int chunkCount;
    Chunk* chunks = nullptr;
};
JET_LAYOUT32(sizeof(InfluenceDefinition::Chunk) == 0x0c);
JET_LAYOUT32(sizeof(InfluenceDefinition) == 0x40 && offsetof(InfluenceDefinition, position) == 8);
JET_LAYOUT32(offsetof(InfluenceDefinition, rotation) == 0x14 && offsetof(InfluenceDefinition, chunks) == 0x3c);

class InfluenceMesh {
public:
    InfluenceMesh();
    InfluenceMesh(const InfluenceMesh& other);
    virtual ~InfluenceMesh();
    InfluenceMesh& operator=(const InfluenceMesh& other);
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS

    virtual void __cdecl AttachTo(Particle* particle);

protected:
    virtual void __cdecl ClearInfluences(unsigned int chunkCount, AutoReference<GeometryChunk>* geometry,
                                         unsigned int arrayIndex);
    virtual void __cdecl UpdateInfluences(unsigned int chunkCount, AutoReference<GeometryChunk>* geometry,
                                          unsigned int frame, unsigned int arrayIndex);

public:
    virtual void __cdecl InitializeBoneStructure(unsigned int count, const InfluenceDefinition* definitions,
                                                 bool hardware);

protected:
    virtual const PString& __cdecl GetRootBoneName() const;

public:
    unsigned int __cdecl GetNumBones() const;
    InfluenceBone* __cdecl GetInfluenceBoneArray();
    const InfluenceBone* __cdecl GetInfluenceBoneArray() const;
    Particle* __cdecl GetSkeleton() const;
    void __cdecl SetRootBone(unsigned int index);
    void __cdecl CreateInfluenceBoneArray(unsigned int count, unsigned int arrayCount);
    void __cdecl CreateHierachy();
    void __cdecl InitInstance(InfluenceMesh& instance) const;
    bool AddInfluenceChunk(unsigned int boneIndex, unsigned int arrayIndex, const InfluenceChunk* chunk);
    void __cdecl AssignHardwareInfluences(unsigned int chunkCount, AutoReference<GeometryChunk>* geometry) const;

    unsigned int boneCount = 0;
    InfluenceBone* bones = nullptr;
    InfluenceBone* root = nullptr;
    Particle* skeleton = nullptr;
    Array<unsigned int, 25> lastUpdate;
};
JET_LAYOUT32(sizeof(InfluenceMesh) == 0x20 && offsetof(InfluenceMesh, bones) == 8);
JET_LAYOUT32(offsetof(InfluenceMesh, root) == 0x0c && offsetof(InfluenceMesh, skeleton) == 0x10);
JET_LAYOUT32(offsetof(InfluenceMesh, lastUpdate) == 0x14);

}
