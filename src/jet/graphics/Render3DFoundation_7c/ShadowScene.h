#pragma once

#include "LightTarget.h"
#include "ShadowTypes.h"

#include <jet/Geometry.h>
#include <jet/InputSystem.h>
#include <jet/SmallTypes.h>

namespace Jet {

class Camera;
class IndexedMeshInstance;
class InfluenceMesh;
class ObsoleteDynamicIndexedMeshInstance;
class Particle;
class Plane;
class ShadowVolumeGeom;
class Sphere;
class VolumeMesh;

using ShadowChunks = AutoReferenceArray<AutoReference<GeometryChunk>>;
using ShadowMaterials = AutoReferenceArray<AutoReference<Material>>;

class Shadow {
public:
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS
    explicit Shadow(Light*);
    Shadow(const Shadow&);
    Shadow& operator=(const Shadow&);
    virtual ~Shadow();
    virtual void __cdecl Render(Display*, ViewPort&, const Sphere&, const Matrix4&, unsigned,
                                ShadowChunks&, ShadowMaterials&, bool);
    virtual void __cdecl RenderShadowFromCache(Display*, ViewPort&);
    virtual void __cdecl UpdateShadow(Display*, ViewPort&, const Sphere&, const Matrix4&, unsigned,
                                      ShadowChunks&, ShadowMaterials&);
    Camera* __cdecl GetCamera();
    Light* __cdecl GetLight();

protected:
    Light* light;
    ViewPort* viewport;
};
JET_LAYOUT32(sizeof(Shadow) == 0xc);

class ShadowBlob : public Shadow {
public:
    explicit ShadowBlob(Light*);
    ShadowBlob(const ShadowBlob&);
    ShadowBlob& operator=(const ShadowBlob&);
    ~ShadowBlob() override;
};

class ShadowVolume : public Shadow {
public:
    ShadowVolume(RenderKernel*, Light*, float);
    ShadowVolume(const ShadowVolume&);
    ShadowVolume& operator=(const ShadowVolume&);
    ~ShadowVolume() override;
    void __cdecl Render(Display*, ViewPort&, const Sphere&, const Matrix4&, unsigned,
                        ShadowChunks&, ShadowMaterials&, bool) override;
    void __cdecl RenderShadowFromCache(Display*, ViewPort&) override;
    using Shadow::UpdateShadow;
    virtual void __cdecl UpdateShadow(Display*, ViewPort&, const Sphere&, const Matrix4&, unsigned,
                                      ShadowChunks&, ShadowMaterials&, float, bool);
    virtual void __cdecl SetMesh(ShadowVolumeGeom*, ShadowType);
    ShadowVolumeGeom* __cdecl InitShadowFromGeometry(const PString&, ShadowType, unsigned, ShadowChunks&,
                                                    ShadowMaterials&, InfluenceMesh*,
                                                    const ObsoleteDynamicIndexedMeshInstance*, AnimatedShadow, bool);
    void __cdecl SetMinimumHeight(float);
    float __cdecl GetMinimumHeight() const;
    float __cdecl GetShadowLength() const;
    bool __cdecl CheckVisibility(const Camera*, const Sphere&, unsigned long) const;

protected:
    void __cdecl SetShadowVolume(ShadowVolumeGeom*, ShadowType);
    bool __cdecl Clip3D(Plane*, int, const Vector3&, float) const;
    bool __cdecl DetermineAlgorithm(ViewPort&, const Sphere&) const;

    RenderKernel* kernel;
    ShadowVolumeGeom* geometry;
    VolumeMesh* mesh;
    Matrix4 transform;
    float minimumHeight;
    mutable float length;
    mutable unsigned long visibleFrame;
    bool directional;
    mutable bool visible;
    mutable unsigned long checkedFrame;
    mutable const Camera* checkedCamera;
};
JET_LAYOUT32(sizeof(ShadowVolume) == 0x70);

class ShadowDarkLayer {
public:
    ShadowDarkLayer();
    ShadowDarkLayer(const ShadowDarkLayer&);
    ShadowDarkLayer& operator=(const ShadowDarkLayer&);
    void __cdecl SetColor(Color);
    const Color& __cdecl GetColor() const;
    void __cdecl RenderShadowsOverScreen(Display*, Camera*);

private:
    int declaration;
    Color color;
};
JET_LAYOUT32(sizeof(ShadowDarkLayer) == 0x14);

class ShadowGenerator {
public:
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS
    explicit ShadowGenerator(RenderKernel*);
    ShadowGenerator(const ShadowGenerator&);
    ShadowGenerator& operator=(const ShadowGenerator&);
    virtual ~ShadowGenerator();
    virtual void __cdecl Add(Light*, const PString&, unsigned, ShadowChunks&, ShadowMaterials&, InfluenceMesh*,
                             const ObsoleteDynamicIndexedMeshInstance*, float, AnimatedShadow, bool, bool) = 0;
    virtual void __cdecl Remove(Light*);
    virtual void __cdecl Render(Display*, ViewPort&, const Sphere&, const Matrix4&, unsigned,
                                ShadowChunks&, ShadowMaterials&, bool);
    virtual void __cdecl UpdateSingleLight(Display*, ViewPort&, const Sphere&, const Matrix4&, Light*, unsigned,
                                           ShadowChunks&, ShadowMaterials&);
    Shadow* __cdecl GetShadow(int) const;

protected:
    FastDynamicArray<Shadow*> shadows;
};
JET_LAYOUT32(sizeof(ShadowGenerator) == 8);

class ShadowBlobGenerator : public ShadowGenerator {
public:
    explicit ShadowBlobGenerator(RenderKernel*);
    ShadowBlobGenerator(const ShadowBlobGenerator&);
    ShadowBlobGenerator& operator=(const ShadowBlobGenerator&);
    ~ShadowBlobGenerator() override;
    using ShadowGenerator::Add;
    using ShadowGenerator::UpdateSingleLight;
    virtual void __cdecl Add(IndexedMeshInstance*, Light*);
    virtual void __cdecl UpdateSingleLight(Light*, IndexedMeshInstance*);
};
JET_LAYOUT32(sizeof(ShadowBlobGenerator) == 8);

class ShadowVolumeGenerator : public ShadowGenerator {
public:
    explicit ShadowVolumeGenerator(RenderKernel*);
    ShadowVolumeGenerator(const ShadowVolumeGenerator&);
    ShadowVolumeGenerator& __cdecl operator=(const ShadowVolumeGenerator&);
    ~ShadowVolumeGenerator() override;
    void __cdecl Add(Light*, const PString&, unsigned, ShadowChunks&, ShadowMaterials&, InfluenceMesh*,
                     const ObsoleteDynamicIndexedMeshInstance*, float, AnimatedShadow, bool, bool) override;
    void __cdecl Remove(Light*) override;
    void __cdecl Render(Display*, ViewPort&, const Sphere&, const Matrix4&, unsigned,
                        ShadowChunks&, ShadowMaterials&, bool) override;
    virtual void __cdecl UpdateGeometry(const PString&, unsigned, ShadowChunks&, ShadowMaterials&, InfluenceMesh*,
                                        const ObsoleteDynamicIndexedMeshInstance*, AnimatedShadow, bool, bool);
    virtual void __cdecl SetShadowVolumeGeom(ShadowVolumeGeom*, bool);
    virtual ShadowVolumeGeom* __cdecl GetShadowVolumeGeom() const;
    virtual ShadowVolumeGeom* __cdecl BuildShadowVolumeGeom(const PString&, unsigned, ShadowChunks&, ShadowMaterials&,
                                                           InfluenceMesh*, const ObsoleteDynamicIndexedMeshInstance*,
                                                           float, AnimatedShadow, bool, bool);
    bool __cdecl UpdateVisibility(const Camera*, const Sphere&) const;
    void __cdecl SetMinimumHeight(float);
    float __cdecl GetShadowLength() const;

protected:
    ShadowType __cdecl GetShadowType(Light*, bool) const;
    static bool volumeShadowsSupported;
    static bool supportChecked;
    RenderKernel* kernel;
    ShadowVolumeGeom* geometry;
    mutable float length;
};
JET_LAYOUT32(sizeof(ShadowVolumeGenerator) == 0x14);

// AutoReferenceArray's generic release only frees the block. The caster also owns its items.
template <class T>
class ShadowReferences : public AutoReferenceArray<AutoReference<T>> {
public:
    ~ShadowReferences();
    void Share(const AutoReferenceArray<AutoReference<T>>&);
};

class ShadowCaster : public LightTarget {
public:
    JET_HEAP_OBJECT
    ShadowCaster(const PString&, float, RenderKernel*, const Particle*, bool, AnimatedShadow, bool);
    ShadowCaster(const ShadowCaster&);
    ShadowCaster& operator=(const ShadowCaster&);
    ~ShadowCaster();
    void __cdecl AddLight(Light*) override;
    void __cdecl RemoveLight(Light*) override;
    void __cdecl UpdateLighting(Display*, ViewPort&, const Matrix4&, bool) override;
    virtual void __cdecl SetGeometry(unsigned, ShadowChunks&, ShadowMaterials&, InfluenceMesh*, bool);
    virtual void __cdecl UpdateGeometry(unsigned, ShadowChunks&, ShadowMaterials&, bool);
    virtual void __cdecl UpdateSingleLight(Display*, ViewPort&, const Matrix4&, Light*);
    virtual ShadowVolumeGenerator* __cdecl GetShadowVolumeGenerator();
    LightTarget* __cdecl CreateInstance(const Particle*) const;
    const PString& __cdecl GetShadowName() const;
    const Particle* __cdecl GetOccluder() const;
    void __cdecl SetOccluder(const Particle*);
    bool __cdecl UpdateVisibility(const Camera*) const;
    void __cdecl SetMinimumHeight(float);
    float __cdecl GetMinimumHeight() const;
    float __cdecl GetShadowLength() const;

protected:
    virtual void __cdecl UpdateShadows(Display*, ViewPort&, const Matrix4&, bool);
    void __cdecl InitInstance(ShadowCaster&) const;

    PString name;
    const Particle* occluder;
    unsigned count;
    ShadowReferences<GeometryChunk> chunks;
    ShadowReferences<Material> materials;
    float minimumHeight;
    AnimatedShadow animation;
    InfluenceMesh* influence;
    bool calculateLighting;
    bool capped;
    bool forceZFail;
    ShadowVolumeGenerator generator;
};
JET_LAYOUT32(sizeof(ShadowCaster) == 0x44);

}
