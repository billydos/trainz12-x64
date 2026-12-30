#pragma once

#include <jet/KernelStandard.h>
#include <jet/Math.h>

namespace Jet {

enum AnimatedShadow : int;
class RenderKernel;
class ShadowInfluenceMesh;
struct ShadowInfluenceData;
struct StaticBufferData;

struct SVFace {
    unsigned short vertices[3];
};

struct SVEdge {
    unsigned short start = 0;
    unsigned short end = 0;
    int firstFace = -1;
    int secondFace = -1;
    bool split = false;
};

struct SVFaceEdge {
    int edges[3];
};

struct SVOrigExtIndices {
    int index;
};

template <class Element>
class StaticShadowArray {
public:
    StaticShadowArray() = default;
    StaticShadowArray(const StaticShadowArray&) = delete;
    StaticShadowArray& operator=(const StaticShadowArray&) = delete;
    ~StaticShadowArray() { if (data) Alloc::Delete(data); }

    void Resize(int size);

    Element* data = nullptr;
    int count = 0;
};

static_assert(sizeof(SVFace) == 6);
static_assert(sizeof(SVEdge) == 0x10 && offsetof(SVEdge, split) == 0x0c);
static_assert(sizeof(SVFaceEdge) == 0x0c && sizeof(SVOrigExtIndices) == 4);
JET_LAYOUT32(sizeof(StaticShadowArray<SVFace>) == 8);

class ShadowVolumeGeom : public ReferenceCount {
public:
    explicit ShadowVolumeGeom(const PString& name);
    const PString& __cdecl GetShadowName() const;
    AnimatedShadow __cdecl GetAnimatedShadowType() const;
    ShadowInfluenceMesh* __cdecl GetInfluenceMesh() const;
    void __cdecl SetForceZFail(bool value);
    bool __cdecl GetForceZFail() const;
    void __cdecl SetHeight(float value);
    float __cdecl GetHeight() const;

    PString name;
    RenderKernel* kernel;
    Vector3 origin;
    StaticBufferData* buffer;
    ShadowInfluenceMesh* influenceMesh;
    AnimatedShadow animation;
    int splitCount;
    StaticShadowArray<Vector3> vertices;
    StaticShadowArray<ShadowInfluenceData> weights;
    StaticShadowArray<SVFace> faces;
    StaticShadowArray<SVEdge> edges;
    StaticShadowArray<Vector3> normals;
    float height;
    bool forceZFail;

protected:
    ~ShadowVolumeGeom() override;
    void __cdecl CalcOrigin();
    void __cdecl CalcTriNormalNotUnitLength(const Vector3& first, const Vector3& second, const Vector3& third,
                                           Vector3& normal);
    void __cdecl CalcFaceNormals();
    void __cdecl CalcFaceVisFlags(bool directional, int count, const Vector3& position, const Vector3& direction);
    void __cdecl CalcExtensionVec(const Vector3& light, const Vector3& vertex, Vector3& extension, float distance);
    void __cdecl ResetVolumeOrigExtIndexArray(int count);
    void __cdecl BeginEdgeConstruction();
    int __cdecl AddUniqueEdge(unsigned short start, unsigned short end, int face, bool split);
    void __cdecl EndEdgeConstruction();
    void __cdecl ConstructEdgeList(StaticShadowArray<SVFaceEdge>* mapping);

    static StaticShadowArray<unsigned char> faceVisFlags;
    static StaticShadowArray<SVOrigExtIndices> volumeOrigExtIndices;
    static StaticShadowArray<SVEdge> tempEdges;
    static int numUniqueEdges;
};
JET_LAYOUT32(sizeof(ShadowVolumeGeom) == 0x5c);
JET_LAYOUT32(offsetof(ShadowVolumeGeom, origin) == 0x10 && offsetof(ShadowVolumeGeom, vertices) == 0x2c);
JET_LAYOUT32(offsetof(ShadowVolumeGeom, faces) == 0x3c && offsetof(ShadowVolumeGeom, edges) == 0x44);
JET_LAYOUT32(offsetof(ShadowVolumeGeom, normals) == 0x4c && offsetof(ShadowVolumeGeom, forceZFail) == 0x58);

}
