#pragma once

#include <jet/DynamicArray.h>
#include <jet/Math.h>
#include <jet/Render3DCoreMaterials.h>

namespace Jet {

class ConfigData;
class MaterialConfigData;
class TextureConfigData;

class Placement {
public:
    Vector3 position;
    Quaternion orientation;
};

struct InfluenceVertex {
    unsigned index;
    float weight;
    Vector3 position;
};

class GeometryConfigData {
public:
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS

    template<class T> using Output = VertexItemPtr<T, VertexItemPtr<const T, VIPConstHelper>>;
    using TextureList = DynamicArray<Material::TextureDef, 7>;

    GeometryConfigData();
    GeometryConfigData(const GeometryConfigData&);
    GeometryConfigData& operator=(const GeometryConfigData&);
    bool __cdecl LoadConfigData(const ConfigData&, bool, bool, bool, const char*);
    const char* GetFileName() const;

    // TS12 vftable 0x38034
    virtual ~GeometryConfigData();
    virtual Vector3 __cdecl GetPosition() const;
    virtual Quaternion __cdecl GetOrientation() const;
    virtual unsigned __cdecl GetMaxVertices() const;
    virtual unsigned __cdecl GetNumChunks() const;
    virtual unsigned __cdecl GetMaxInfluencePerVertex() const;
    virtual unsigned __cdecl GetMaxInfluencePerChunk() const;
    virtual Material::GeometryType __cdecl GetPrimitiveType(unsigned) const;
    virtual unsigned __cdecl GetNumPrimitives(unsigned) const;
    virtual unsigned __cdecl GetNumVertices(unsigned) const;
    virtual unsigned __cdecl GetNumIndices(unsigned) const;
    virtual unsigned __cdecl GetNumFaceNormals(unsigned) const;
    virtual unsigned __cdecl GetNumTexCoordSets(unsigned) const;
    virtual unsigned __cdecl GetMaxInfluence(unsigned) const;
    virtual void __cdecl GetPositions(unsigned, const Output<Vector3>&) const;
    virtual void __cdecl GetTexCoords(unsigned, unsigned, const Output<Vector2>&) const;
    virtual void __cdecl GetIndices(unsigned, unsigned short*) const;
    virtual void __cdecl GetVertexNormals(unsigned, const Output<Vector3>&) const;
    virtual void __cdecl GetVertexColors(unsigned, const Output<unsigned long>&, unsigned long, bool) const;
    virtual void __cdecl GetFaceNormals(unsigned, Vector3*) const;
    virtual PString __cdecl GetMaterialName(unsigned) const;
    virtual const TextureList& __cdecl GetMaterialTextureList(unsigned) const;
    virtual bool __cdecl GetMaterialTwoSided(unsigned) const;
    virtual float __cdecl GetMaterialOpacity(unsigned) const;
    virtual void __cdecl GetDisplayMaterialProperties(unsigned, DisplayMaterial&) const;
    virtual void __cdecl GetTileOptions(unsigned, unsigned, bool&, bool&) const;
    virtual unsigned long __cdecl GetMaterialPropertiesCount(unsigned) const;
    virtual char* __cdecl GetMaterialProperty(unsigned, unsigned, unsigned) const;
    virtual unsigned __cdecl GetNumBones() const;
    virtual PString __cdecl GetBoneName(unsigned) const;
    virtual PString __cdecl GetParentBoneName(unsigned) const;
    virtual Vector3 __cdecl GetBonePosition(unsigned) const;
    virtual Quaternion __cdecl GetBoneOrientation(unsigned) const;
    virtual float __cdecl GetBoneInvRefDist(unsigned) const;
    virtual unsigned __cdecl GetBoneChunks(unsigned) const;
    virtual unsigned __cdecl GetInfluenceGeomChunk(unsigned, unsigned) const;
    virtual unsigned __cdecl GetNumInfluenceVertices(unsigned, unsigned) const;
    virtual void __cdecl GetInfluenceVertices(unsigned, unsigned, InfluenceVertex*) const;
    virtual unsigned __cdecl GetNumFrames() const;
    virtual unsigned __cdecl GetFrameRate() const;
    virtual unsigned __cdecl GetNumEvents() const;
    virtual unsigned __cdecl GetEventFrameNum(unsigned) const;
    virtual unsigned __cdecl GetEventType(unsigned) const;
    virtual const PString& __cdecl GetEventName(unsigned) const;
    virtual int __cdecl GetRootBoneId() const;
    virtual void __cdecl GetBonePlacements(int, Placement*) const;
    virtual bool __cdecl IsAnimationBoneScaled() const;
    virtual float __cdecl GetAnimationErrorTolerance() const;
    virtual const PString& __cdecl GetAnimationErrorOverrideUser() const;
    virtual void __cdecl GetBoneScaling(int, Vector3*) const;
    virtual unsigned __cdecl GetBoneNumChildren(int) const;
    virtual int __cdecl GetBoneChildId(int, unsigned) const;
    virtual unsigned __cdecl GetNumAttachments() const;
    virtual PString __cdecl GetAttachmentName(unsigned) const;
    virtual Quaternion __cdecl GetAttachmentOrientation(unsigned) const;
    virtual Vector3 __cdecl GetAttachmentPosition(unsigned) const;
    virtual bool __cdecl GetBuildNeighborArray() const;
    virtual bool __cdecl GetDefaultMaterialColor() const;
    virtual bool __cdecl GetDisableAutoBillboard() const;
    virtual PString __cdecl GetTexturesRoot() const;
    virtual const PString& __cdecl GetXRefFileName() const;
    virtual void __cdecl SetXRefFileName(const PString&);

protected:
    struct Bone;
    virtual void __cdecl RemoveDuplicateMaterials();
    virtual bool __cdecl LoadBones(const ConfigData&);
    virtual bool __cdecl LoadNodes(const ConfigData&);
    virtual bool __cdecl LoadGeometry(const ConfigData&);
    virtual bool __cdecl MergeGeometry();
    virtual bool __cdecl LoadInfluences(const ConfigData&);
    virtual bool LoadAnimations(const ConfigData&);
    virtual bool __cdecl LoadBone(const ConfigData&);
    virtual bool __cdecl LoadAttachment(const ConfigData&);
    virtual bool __cdecl SortGeometry();
    virtual bool __cdecl OptimiseGeometry();
    virtual bool __cdecl CalculateChunks();
    virtual void __cdecl MakeFramesRelative(unsigned);
    virtual unsigned __cdecl FindMaterial(int) const;
    virtual unsigned __cdecl FindBone(int) const;
    virtual unsigned __cdecl FindChunk(unsigned) const;
    virtual unsigned __cdecl FindBoneChunk(const Bone*, unsigned) const;
    virtual bool __cdecl IsEqual(unsigned, unsigned) const;

    static constexpr unsigned missing = ~0u;
    struct Vertex {
        unsigned material;
        Vector3 position, normal, diffuse;
        float alpha = 1;
        Vector3 secondary{};
        float secondaryAlpha = 0;
        unsigned influences = 0;
    };
    struct Face {
        unsigned material, indices[3];
        Vector3 normal;
    };
    struct Chunk {
        JET_HEAP_ARRAYS
        unsigned material = missing, start = 0, vertices = 0, texSets = missing;
        unsigned indices = 0, influences = 0, maxInfluence = 0;
        bool faceNormals = true, normals = true, diffuse = true, secondary = true;
        bool alpha = true, secondaryAlpha = true;
    };
    struct Attachment {
        PString name;
        int id = -1;
        Placement pose{{}, {0, 0, 0, 1}};
    };
    struct BoneChunk {
        unsigned chunk = missing, committed = 0;
        Array<InfluenceVertex, 128> vertices;
    };
    struct Frame {
        float time;
        Placement pose;
        Vector3 scale;
    };
    struct Bone {
        PString name;
        int id = -1, parent = -1;
        unsigned children = 0;
        Placement world, rest, relative;
        float invRefDist;
        Array<BoneChunk, 128> chunks;
        Array<Frame, 128> frames;
    };
    struct Event {
        PString name;
        unsigned long type = 0, frame = 0;
    };
    JET_LAYOUT32(sizeof(Vertex) == 0x40 && sizeof(Face) == 0x1c && sizeof(Chunk) == 0x24);
    JET_LAYOUT32(sizeof(Bone) == 0x80 && sizeof(Frame) == 0x2c && sizeof(BoneChunk) == 0x14);

    bool buildNeighbors = false, defaultColor = false, disableBillboard = false, useRestPose;
    PString texturesRoot;
    Vector3 position{};
    Quaternion orientation{1, 0, 0, 0};
    float meters = 1;
    const char* fileName;
    Array<Vertex, 128> vertices;
    unsigned texSets;
    Array<Vector2, 128> uv[16];
    Array<Face, 128> faces;
    Array<unsigned, 128> order;
    unsigned* remap = nullptr;
    bool skipDegenerate;
    unsigned textureCount = 0;
    TextureConfigData* textures = nullptr;
    unsigned materialCount = 0;
    MaterialConfigData* materials = nullptr;
    unsigned* materialMap = nullptr;
    unsigned chunkCount = 0;
    Chunk* chunks = nullptr;
    Array<Attachment, 128> attachments;
    Array<Bone, 128> bones, animationBones;
    int root = -1;
    unsigned maxVertexInfluences = 0, maxChunkInfluences = 0;
    PString animationName, animationType;
    int link = -1;
    unsigned trackCount = 0;
    float animationScale = 1, duration = 0;
    unsigned rate = 1, frameCount = 0;
    float tolerance = -1;
    PString overrideUser;
    bool scaled = false;
    Array<Event, 128> events;
    PString xref;

    // Current node and borrowed soup streams, 0x1a8..0x2cb.
    PString meshName;
    int meshId;
    Vector3 meshPosition, meshScale;
    Quaternion meshOrientation;
    bool clockwise;
    unsigned faceCount;
    struct Stream { unsigned count; const float* values; };
    Stream positions, normals, diffuse, alpha, secondary, secondaryAlpha;
    unsigned uvCount, uvLength;
    const float* uvStreams[16];
    const int *positionIndices, *materialIds;
    struct Indices { unsigned count; const int* values; };
    Indices normalIndices;
    Stream faceNormals;
    Indices diffuseIndices, secondaryIndices;
    unsigned uvIndexCount;
    const int* uvIndices[16];
    unsigned *firstVertex, *nextVertex;
};
JET_LAYOUT32(sizeof(GeometryConfigData) == 0x2cc);

}
