#pragma once

#include "InfluenceMesh.h"
#include "MeshData.h"

#include <jet/Render3DCoreOrientedBox.h>
#include <jet/Render3DCoreParticle.h>

namespace Jet {

struct InfluenceVertex;
using MeshChunks = AutoReferenceArray<AutoReference<GeometryChunk>>;

// The base table has 35 pure queries. Only the generic class adds a deleting destructor.
class GeometryDefinitionBase {
public:
    GeometryDefinitionBase();
    GeometryDefinitionBase(const GeometryDefinitionBase& other);
    GeometryDefinitionBase& operator=(const GeometryDefinitionBase& other);

    virtual Vector3 __cdecl GetPosition() const = 0;
    virtual Quaternion __cdecl GetOrientation() const = 0;
    virtual OrientedBox __cdecl GetOrientedBox() const = 0;
    virtual unsigned __cdecl GetNumChunks() const = 0;
    virtual Material::GeometryType __cdecl GetPrimitiveType(unsigned chunk) const = 0;
    virtual unsigned __cdecl GetNumPrimitives(unsigned chunk) const = 0;
    virtual unsigned __cdecl GetNumVertices(unsigned chunk) const = 0;
    virtual unsigned __cdecl GetNumIndices(unsigned chunk) const = 0;
    virtual unsigned __cdecl GetNumFaceNormals(unsigned chunk) const = 0;
    virtual unsigned __cdecl GetNumTexCoordSets(unsigned chunk) const = 0;
    virtual unsigned __cdecl GetNumChunkVertexTypes(unsigned chunk) const = 0;
    virtual void __cdecl GetIndices(unsigned chunk, unsigned short* out) const = 0;
    virtual void __cdecl GetVertexTypeData(unsigned chunk, unsigned index, String& name, unsigned& count,
                                           DVertexItemDataType& type) const = 0;
    virtual void __cdecl GetVertexTypePointer(unsigned chunk, unsigned index, void*& ptr, unsigned& stride) const = 0;
    virtual void __cdecl GetFaceNormals(unsigned chunk, Vector3* out) const = 0;
    virtual PString __cdecl GetMaterialName(unsigned index) const = 0;
    virtual const MeshTextures& __cdecl GetMaterialTextureList(unsigned index) const = 0;
    virtual bool __cdecl GetMaterialTwoSided(unsigned index) const = 0;
    virtual float __cdecl GetMaterialOpacity(unsigned index) const = 0;
    virtual void __cdecl GetDisplayMaterialProperties(unsigned index, DisplayMaterial& out) const = 0;
    virtual unsigned __cdecl GetNumMaterialProperties(unsigned index) const = 0;
    virtual void __cdecl GetMaterialProperty(unsigned index, unsigned property, String& name, String& value) const = 0;
    virtual unsigned __cdecl GetNumBones() const = 0;
    virtual PString __cdecl GetBoneName(unsigned index) const = 0;
    virtual PString __cdecl GetBoneParentName(unsigned index) const = 0;
    virtual Vector3 __cdecl GetBonePosition(unsigned index) const = 0;
    virtual Quaternion __cdecl GetBoneOrientation(unsigned index) const = 0;
    virtual unsigned __cdecl GetNumBoneChunks(unsigned bone, unsigned array) const = 0;
    virtual unsigned __cdecl GetInfluenceGeomChunk(unsigned bone, unsigned array, unsigned chunk) const = 0;
    virtual void __cdecl GetInfluenceVertices(unsigned bone, unsigned array, unsigned chunk,
                                              AutoReferenceArray<InfluenceVertex>& out) const = 0;
    virtual unsigned __cdecl GetNumAttachments() const = 0;
    virtual PString __cdecl GetAttachmentName(unsigned index) const = 0;
    virtual PString __cdecl GetAttachmentParent(unsigned index) const = 0;
    virtual Quaternion __cdecl GetAttachmentOrientation(unsigned index) const = 0;
    virtual Vector3 __cdecl GetAttachmentPosition(unsigned index) const = 0;
};
JET_LAYOUT32(sizeof(GeometryDefinitionBase) == 4);

class GeometryDefinitionGeneric : public GeometryDefinitionBase {
public:
    GeometryDefinitionGeneric();
    GeometryDefinitionGeneric(const GeometryDefinitionGeneric& other);
    GeometryDefinitionGeneric& operator=(const GeometryDefinitionGeneric& other);
    virtual ~GeometryDefinitionGeneric();
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS

    bool __cdecl Init(const Vector3& pos, const Quaternion& rotation, const OrientedBox& bounds,
                      MeshChunks geometry, MeshMaterials surfaces);
    bool __cdecl Init(const Vector3& pos, const Quaternion& rotation, const OrientedBox& bounds,
                      MeshChunks geometry, MeshMaterials surfaces, const Particle* root, const ReferencePointList& points);
    bool __cdecl Init(const Vector3& pos, const Quaternion& rotation, const OrientedBox& bounds,
                      MeshChunks geometry, MeshMaterials surfaces, const Particle* root,
                      const InfluenceMesh* influences, const ReferencePointList& points);

    Vector3 __cdecl GetPosition() const override;
    Quaternion __cdecl GetOrientation() const override;
    OrientedBox __cdecl GetOrientedBox() const override;
    unsigned __cdecl GetNumChunks() const override;
    Material::GeometryType __cdecl GetPrimitiveType(unsigned chunk) const override;
    unsigned __cdecl GetNumPrimitives(unsigned chunk) const override;
    unsigned __cdecl GetNumVertices(unsigned chunk) const override;
    unsigned __cdecl GetNumIndices(unsigned chunk) const override;
    unsigned __cdecl GetNumFaceNormals(unsigned chunk) const override;
    unsigned __cdecl GetNumTexCoordSets(unsigned chunk) const override;
    unsigned __cdecl GetNumChunkVertexTypes(unsigned chunk) const override;
    void __cdecl GetIndices(unsigned chunk, unsigned short* out) const override;
    void __cdecl GetVertexTypeData(unsigned chunk, unsigned index, String& name, unsigned& count,
                                   DVertexItemDataType& type) const override;
    void __cdecl GetVertexTypePointer(unsigned chunk, unsigned index, void*& ptr, unsigned& stride) const override;
    void __cdecl GetFaceNormals(unsigned chunk, Vector3* out) const override;
    PString __cdecl GetMaterialName(unsigned index) const override;
    const MeshTextures& __cdecl GetMaterialTextureList(unsigned index) const override;
    bool __cdecl GetMaterialTwoSided(unsigned index) const override;
    float __cdecl GetMaterialOpacity(unsigned index) const override;
    void __cdecl GetDisplayMaterialProperties(unsigned index, DisplayMaterial& out) const override;
    unsigned __cdecl GetNumMaterialProperties(unsigned index) const override;
    void __cdecl GetMaterialProperty(unsigned index, unsigned property, String& name, String& value) const override;
    unsigned __cdecl GetNumBones() const override;
    PString __cdecl GetBoneName(unsigned index) const override;
    PString __cdecl GetBoneParentName(unsigned index) const override;
    Vector3 __cdecl GetBonePosition(unsigned index) const override;
    Quaternion __cdecl GetBoneOrientation(unsigned index) const override;
    unsigned __cdecl GetNumBoneChunks(unsigned bone, unsigned array) const override;
    unsigned __cdecl GetInfluenceGeomChunk(unsigned bone, unsigned array, unsigned chunk) const override;
    void __cdecl GetInfluenceVertices(unsigned bone, unsigned array, unsigned chunk,
                                      AutoReferenceArray<InfluenceVertex>& out) const override;
    unsigned __cdecl GetNumAttachments() const override;
    PString __cdecl GetAttachmentName(unsigned index) const override;
    PString __cdecl GetAttachmentParent(unsigned index) const override;
    Quaternion __cdecl GetAttachmentOrientation(unsigned index) const override;
    Vector3 __cdecl GetAttachmentPosition(unsigned index) const override;

protected:
    bool GetStreamItemIndex(unsigned chunk, unsigned index, unsigned& stream, unsigned& item) const;
    void ExtractBones(Particle* particle);
    void ExtractAttachments(Particle* particle);

private:
    const GeometryChunk& Chunk(unsigned i) const { return *chunks.Data()[i].Get(); }
    const Material& Surface(unsigned i) const { return *materials.Data()[i].Get(); }
    const InfluenceBone::ChunkData* BoneChunks(unsigned bone, unsigned array) const;
    PString ParentName(Particle* node) const;

    // Unlike the POD array helper, these two blocks own the references in their slots.
    template <class T>
    struct Owned : AutoReferenceArray<AutoReference<T>> {
        ~Owned();
        void Clear();
        void Bind(const AutoReferenceArray<AutoReference<T>>& source);
    };
    Owned<GeometryChunk> chunks;
    Owned<Material> materials;
    Vector3 position;
    Quaternion orientation;
    OrientedBox box;
    Particle* skeleton = nullptr;
    InfluenceMesh* mesh = nullptr;
    ReferencePointList references;
    Array<Particle*, 128> bones;
    Array<InfluenceBone*, 128> boneMap;
    Array<Particle*, 128> attachments;
};
JET_LAYOUT32(sizeof(GeometryDefinitionGeneric) == 0x94);

}
