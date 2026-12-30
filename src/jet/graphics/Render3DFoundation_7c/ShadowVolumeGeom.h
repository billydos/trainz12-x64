#pragma once

#include "ShadowTypes.h"

#include <jet/FastDynamicArray.h>
#include <jet/KernelStandard.h>
#include <jet/Math.h>

#include <climits>
#include <cstring>
#include <new>
#include <utility>

namespace Jet {

class Display;
class Sphere;
class VolumeMesh;
class ShadowVolumeGeom;
class ShadowInfluenceMesh;

class ShadowVolumeGeomObserver {
public:
    virtual void __cdecl Created(ShadowVolumeGeom*) = 0;
    virtual void __cdecl Initialized(ShadowVolumeGeom*) = 0;
    virtual void __cdecl Destroyed(ShadowVolumeGeom*) = 0;
};

struct StaticBufferData : ReferenceCount {
    JET_HEAP_OBJECT
    ~StaticBufferData() override;

    void* data = nullptr;
    int vertexCount = 0;
    bool uploaded = false;
    ReferenceCount* handle = nullptr;
    Display* display = nullptr;
};
JET_LAYOUT32(sizeof(StaticBufferData) == 0x1c);

struct ShadowInfluenceData {
    unsigned int packedWeights;
    unsigned int packedIndices;
    Vector3 normal;
};

struct SVFace {
    unsigned short vertices[3] = {0xffff, 0xffff, 0xffff};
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

struct SVFaceRemap {
    int outputFace;
    int adjacentFace;
    int adjacentCorner;
};

struct SVOrigExtIndices {
    int index;
};

template <class Element>
class StaticShadowArray {
public:
    struct Uninitialized {};
    explicit StaticShadowArray(Uninitialized) {}
    StaticShadowArray() : data(nullptr), count(0) {}
    StaticShadowArray(const StaticShadowArray&) = delete;
    StaticShadowArray& operator=(const StaticShadowArray&) = delete;
    ~StaticShadowArray() { if (data) Alloc::Delete(data); }

    void Resize(int size, bool preserve = false);
    void Take(StaticShadowArray& source, int used);

    Element* data;
    int count;
};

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

static_assert(sizeof(ShadowInfluenceData) == 0x14 && offsetof(ShadowInfluenceData, normal) == 8);
static_assert(sizeof(SVFace) == 6 && sizeof(SVFaceRemap) == 0x0c);
static_assert(sizeof(SVEdge) == 0x10 && offsetof(SVEdge, split) == 0x0c);
static_assert(sizeof(SVFaceEdge) == 0x0c && sizeof(SVOrigExtIndices) == 4);
JET_LAYOUT32(sizeof(StaticShadowArray<SVFace>) == 8);

class ShadowVolumeGeom : public ReferenceCount {
public:
    JET_HEAP_OBJECT
    explicit ShadowVolumeGeom(const PString& name);
    void __cdecl Init(RenderKernel*, Vector3*, int, ShadowInfluenceData*, unsigned short*, int,
                      Vector3*, int, AnimatedShadow, bool, bool);
    void __cdecl Destroy();
    void __cdecl SetInfluenceMesh(ShadowInfluenceMesh*);
    void __cdecl CalcShadowVolume(VolumeMesh&, const Sphere&, const Vector3&, const Vector3&,
                                  float, float, bool, bool);
    static StaticShadowArray<unsigned int>& __cdecl GetRemapArray();
    static void __cdecl AddObserver(ShadowVolumeGeomObserver*);
    static void __cdecl RemoveObserver(ShadowVolumeGeomObserver*);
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
    void __cdecl BuildDegenerateExtrusionTriangles(int count);
    void __cdecl CalculateSoftwareShadow(VolumeMesh&, const Vector3&, const Sphere&, const Vector3&,
                                          const Vector3&, float, float, bool, bool);
    void __cdecl CalculateHardwareShadow(VolumeMesh&, const Vector3&, const Sphere&, const Vector3&,
                                          const Vector3&, float, float, bool, bool, bool);

    static bool supportChecked;
    static bool vertexProgramSupport;
    static unsigned int tempReferenceCount;
    static FastDynamicArray<ShadowVolumeGeomObserver*> observers;
    static StaticShadowArray<unsigned int> tempIndexes;
    static StaticShadowArray<unsigned int> tempRemap;

    static StaticShadowArray<unsigned char> faceVisFlags;
    static StaticShadowArray<SVOrigExtIndices> volumeOrigExtIndices;
    static StaticShadowArray<SVEdge> tempEdges;
    static StaticShadowArray<SVFace> tempFaces;
    static StaticShadowArray<SVFaceEdge> faceEdges;
    static StaticShadowArray<SVFaceRemap> faceRemaps;
    static StaticShadowArray<unsigned int> tempFaceMap;
    static StaticShadowArray<Vector3> tempVerts;
    static StaticShadowArray<ShadowInfluenceData> tempWeights;
    static int numUniqueEdges;

private:
    void ClearGeometry();
    void BuildBuffer();
    void WeldVertices(bool withWeights);
};
JET_LAYOUT32(sizeof(ShadowVolumeGeom) == 0x5c);
JET_LAYOUT32(offsetof(ShadowVolumeGeom, origin) == 0x10 && offsetof(ShadowVolumeGeom, vertices) == 0x2c);
JET_LAYOUT32(offsetof(ShadowVolumeGeom, weights) == 0x34);
JET_LAYOUT32(offsetof(ShadowVolumeGeom, faces) == 0x3c && offsetof(ShadowVolumeGeom, edges) == 0x44);
JET_LAYOUT32(offsetof(ShadowVolumeGeom, normals) == 0x4c && offsetof(ShadowVolumeGeom, forceZFail) == 0x58);

}
