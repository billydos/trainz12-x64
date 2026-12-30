#pragma once

#include "ShadowVolumeGeom.h"

#include <jet/Geometry.h>

namespace Jet {

class Shadow;
class ShadowDarkLayer;

class ShadowCache : public RenderingCache {
public:
    JET_HEAP_ARRAYS
    enum Mode : int {};

    ShadowCache(RenderKernel* kernel, ShadowDarkLayer* layer);
    ~ShadowCache() override;
    static void __cdecl Init(RenderKernel* kernel, ShadowDarkLayer* layer);
    static void __cdecl Unref();
    static ShadowCache* __cdecl GetShadowCache();
    static void __cdecl AddToCache(Shadow* shadow);
    static void __cdecl SetShadowMode(Mode mode);
    static Mode __cdecl GetShadowMode();
    static void __cdecl InitShadowOverScreen(ShadowDarkLayer* layer);
    static void __cdecl DestroyShadowOverScreen();
    ShadowDarkLayer* __cdecl GetShadowDarkLayer() const;
    void __cdecl SetShadowDarkLayer(ShadowDarkLayer* layer);
    void __cdecl Add(Shadow* shadow);
    void __cdecl Reset() override;
    void __cdecl Begin(Display* display, ViewPort* view) override;
    void __cdecl End(Display* display, ViewPort* view) override;

protected:
    static ShadowCache* shadowCache;
    static ShadowDarkLayer* shadowLayer;
    static RenderKernel* renderKernel;
    static Mode shadowMode;
    static int refCount;

    StaticShadowArray<Shadow*> shadows;
    int count = 0;
};
JET_LAYOUT32(sizeof(ShadowCache) == 0x34);

class ShadowBaseChunk : public GeometryChunkSingleStream {
public:
    JET_HEAP_ARRAYS
    explicit ShadowBaseChunk(int count);
    ~ShadowBaseChunk() override;
    GeometryChunk* __cdecl CreateInstance() const override;
    GeometryChunk* __cdecl CreateInstance(unsigned, unsigned, unsigned, unsigned) const override;
    bool __cdecl InitializeBuffers(Display*, bool) override;
    bool __cdecl LoadBuffers(Display*) override;
    void __cdecl DuplicateVertexArray(Display*, int, int) override;
    VertexTypeID __cdecl GetVertexTypeID(int) const override;
    int __cdecl GetVertexSize(int) const override;
    int __cdecl GetItemOffset(VertexItemType, int) const override;
    Vector2Ptr __cdecl GetVector2Array(VertexItemType, int) override;
    ConstVector2Ptr __cdecl GetVector2Array(VertexItemType, int) const override;
    Vector3Ptr __cdecl GetVector3Array(VertexItemType, int) override;
    ConstVector3Ptr __cdecl GetVector3Array(VertexItemType, int) const override;
    Vector4Ptr __cdecl GetVector4Array(VertexItemType, int) override;
    ConstVector4Ptr __cdecl GetVector4Array(VertexItemType, int) const override;
    FloatPtr __cdecl GetFloatArray(VertexItemType, int) override;
    ConstFloatPtr __cdecl GetFloatArray(VertexItemType, int) const override;
    UDwordPtr __cdecl GetUDwordArray(VertexItemType, int) override;
    ConstUDwordPtr __cdecl GetUDwordArray(VertexItemType, int) const override;

protected:
    ShadowBaseChunk();
};
JET_LAYOUT32(sizeof(ShadowBaseChunk) == 0x5c);

class ShadowSWChunk : public ShadowBaseChunk {
public:
    ShadowSWChunk(Vector3* vertices, int count);
    ~ShadowSWChunk() override;
    GeometryChunk* __cdecl CreateInstance() const override;
    const VertexType* __cdecl AssignVertexType(Display* display) const override;
    void* __cdecl GetVertexArray(int, int) override;
    const void* __cdecl GetVertexArray(int, int) const override;
    Vector3Ptr __cdecl GetVector3Array(VertexItemType type, int) override;
    ConstVector3Ptr __cdecl GetVector3Array(VertexItemType type, int) const override;

protected:
    ShadowSWChunk();
    void __cdecl InitInstance(ShadowSWChunk& to) const;
    Vector3* vertices = nullptr;
};
JET_LAYOUT32(sizeof(ShadowSWChunk) == 0x60);

class ShadowHWChunk : public ShadowBaseChunk {
public:
    ShadowHWChunk(PackedVertexPWb4IN* vertices, int count);
    ~ShadowHWChunk() override;
    GeometryChunk* __cdecl CreateInstance() const override;
    const VertexType* __cdecl AssignVertexType(Display* display) const override;
    void* __cdecl GetVertexArray(int, int) override;
    const void* __cdecl GetVertexArray(int, int) const override;
    UDwordPtr __cdecl GetUDwordArray(VertexItemType type, int) override;
    ConstUDwordPtr __cdecl GetUDwordArray(VertexItemType type, int) const override;
    int __cdecl GetNumInfluence() const;
    void __cdecl ResetInfluenceArray();
    void __cdecl SetInfluenceParameters(int maxInfluence);
    int __cdecl GetMaxInfluencePerVertex() const;
    bool __cdecl InitializeVertexPrograms(RenderKernel* kernel);
    void __cdecl SetDebugVertexProgram(VertexProgram* value) const;
    virtual const VertexProgram* __cdecl GetDebugVertexProgram() const;

protected:
    ShadowHWChunk();
    void __cdecl InitInstance(ShadowHWChunk& to) const;
    PackedVertexPWb4IN* vertices = nullptr;
    int maxInfluence = 0;
    mutable VertexProgram* debugProgram = nullptr;
};
JET_LAYOUT32(sizeof(ShadowHWChunk) == 0x68);

class ShadowProgramStore : public ReferenceCount {
public:
    JET_HEAP_ARRAYS
    enum ShadowProgramTypes : int { Triangle = 1, QuadPoint = 2 };

    static ShadowProgramStore* __cdecl Get();
    static void __cdecl Reference();
    static void __cdecl UnReference();
    void __cdecl FlushProgramStore();
    VertexProgram* __cdecl GetNonAnimatedProgram(RenderKernel* kernel, ShadowProgramTypes type, bool color) const;
    VertexProgram* __cdecl GetAnimatedProgram(RenderKernel* kernel, bool color, int weights, int matrices) const;
    JET_HEAP_OBJECT

protected:
    ShadowProgramStore();
    ~ShadowProgramStore() override;
    static const PString programNameMap[2][2];
    static ShadowProgramStore* singleton;

    struct AnimatedProgram {
        VertexProgram* program;
        int matrices;
        JET_HEAP_OBJECT
    };
    mutable VertexProgram* programs[2][2]{};
    mutable FastDynamicArray<AnimatedProgram*> animated[4][2];
};
JET_LAYOUT32(sizeof(ShadowProgramStore) == 0x38);

}
