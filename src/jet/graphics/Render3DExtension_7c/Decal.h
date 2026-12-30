#pragma once

#include <jet/Render3DCoreCaches.h>
#include <jet/Render3DCoreMaterials.h>
#include <jet/Render3DCoreParticle.h>
#include <jet/Render3DCoreLines.h>

namespace Jet {

class Decal;

class DecalCache : public RenderingCache {
public:
    static PString DecalCacheID;
    DecalCache();
    ~DecalCache() override;
    void __cdecl AddDecal(Decal* decal, const Matrix4* matrix);
    void __cdecl Reset() override;
    void __cdecl Begin(Display*, ViewPort*) override;
    void __cdecl End(Display*, ViewPort*) override;

private:
    FastDynamicArray<Decal*, 13> decals;
    FastDynamicArray<const Matrix4*, 13> matrices;
};
JET_LAYOUT32(sizeof(DecalCache) == 0x30);

class Decal : public Element {
public:
    explicit Decal(RenderKernel* kernel);
    Decal(const Decal& other);
    Decal& operator=(const Decal& other);
    ~Decal() override;
    void __cdecl Cull(ViewPoint& view, const Matrix4& matrix) override;
    void __cdecl Render(Display* display, ViewPort& port, Matrix4& matrix) override;
    virtual DisplayLightPtrList* __cdecl GetDecalLights();
    virtual void __cdecl SetDecalLights(const DisplayLightPtrList& lights);
    const AutoReference<Material>& __cdecl GetMaterial() const;
    void __cdecl SetMaterial(const AutoReference<Material>& material);
    AutoReference<GeometryChunk>& __cdecl GetGeometryChunk();
    void __cdecl SetGeometryChunk(const AutoReference<GeometryChunk>& chunk);
    bool __cdecl GetTargetTransparent();
    void __cdecl SetTargetTransparent(bool transparent);
    void __cdecl AlignGeometryToPoints(const Vector3& a, const Vector3& b, const Vector3& c);
    void __cdecl AlignGeometryToNormals(const Vector3& a, const Vector3& b, const Vector3& c);
    void __cdecl MoveGeometry(const Vector3& delta);
    void __cdecl NormalizeChunk(GeometryChunk* chunk) const;
    bool __cdecl ClipGeometryToPlane(Plane plane, bool upload, GeometryChunkCreateHint* hint);
    unsigned __cdecl ClipGeometryToPolygon(unsigned count, const Vector3* points, unsigned skip,
                                           bool upload, GeometryChunkCreateHint* hint);
    bool __cdecl MergeDecalGeometry(unsigned count, Decal** decals, bool upload, GeometryChunkCreateHint* hint);

protected:
    void __cdecl SetupGeometryIndices(GeometryChunk* chunk) const;
    void __cdecl InitInstance(Decal& instance) const;
    AutoReference<Material> material;
    AutoReference<GeometryChunk> geometry;
    DisplayLightPtrList lights;
    bool transparent;
    DecalCache* cache;
    AlphaBlendCache* alpha;
    RenderKernel* kernel;
};
JET_LAYOUT32(sizeof(Decal) == 0x28);

class DecalParticle : public Decal, public Particle {
public:
    explicit DecalParticle(RenderKernel* kernel);
    DecalParticle(const DecalParticle& other);
    DecalParticle& operator=(const DecalParticle& other);
    ~DecalParticle() override;
    Particle* __cdecl CreateInstance() const override;
    int __cdecl GetID() const override;
    bool __cdecl IsOfType(int id) const override;
    void __cdecl Cull(ViewPoint& view, const Matrix4& matrix) override;
    void __cdecl Render(Display* display, ViewPort& port, Matrix4& matrix) override;
    float __cdecl GetOpacity() const override;
    void __cdecl SetOpacity(float opacity) override;

protected:
    void __cdecl InitInstance(DecalParticle& instance) const;
};
JET_LAYOUT32(sizeof(DecalParticle) == 0x154);

class PointDecal : public DecalParticle {
public:
    explicit PointDecal(RenderKernel* kernel);
    PointDecal(const PointDecal& other);
    PointDecal& operator=(const PointDecal& other);
    ~PointDecal() override;
    Particle* __cdecl CreateInstance() const override;
    bool __cdecl Init(const Vector3* const basis, const Vector3& center, Material* material, float radius,
                      bool normals, bool upload, GeometryChunkCreateHint* hint);

protected:
    void __cdecl InitInstance(PointDecal& instance) const;
};
JET_LAYOUT32(sizeof(PointDecal) == 0x154);

class ProjectedDecal : public DecalParticle {
public:
    explicit ProjectedDecal(RenderKernel* kernel);
    ProjectedDecal(const ProjectedDecal& other);
    ProjectedDecal& operator=(const ProjectedDecal& other);
    ~ProjectedDecal() override;
    Particle* __cdecl CreateInstance() const override;
    bool __cdecl Init(const Line* const lines, const Vector3* const triangle, Material* material,
                      unsigned count, const Plane* planes, const Vector3& direction,
                      bool upload, GeometryChunkCreateHint* hint);

protected:
    void __cdecl InitInstance(ProjectedDecal& instance) const;
};
JET_LAYOUT32(sizeof(ProjectedDecal) == 0x154);

}  // namespace Jet
