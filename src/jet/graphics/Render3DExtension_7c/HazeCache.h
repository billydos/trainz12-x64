#pragma once

#include <jet/Modifier.h>
#include <jet/Render3DCoreMaterials.h>

namespace Jet {

template <class T> class DefaultInterpolator;
template <class T, class Interpolator> class KeyFrame;

template <>
class KeyFrame<Vector2, DefaultInterpolator<Vector2>> {
public:
    struct Key {
        float time;
        Vector2 value;
    };
    unsigned int flags = 0;
    FastDynamicArray<Key, 13> keys;
};

class HazeChunkCache : public RenderingCache, public Modifier {
public:
    using ScaleTrack = KeyFrame<Vector2, DefaultInterpolator<Vector2>>;
    JET_HEAP_OBJECT
    static PString HazeChunkCacheID;

    explicit HazeChunkCache(RenderKernel* kernel);
    ~HazeChunkCache() override;
    void __cdecl Reset() override;
    void __cdecl Begin(Display* display, ViewPort* view) override;
    void __cdecl End(Display* display, ViewPort* view) override;
    void __cdecl Enter(Display* display, ViewPort* view, bool flush) override;
    void __cdecl Leave(Display* display, ViewPort* view, bool flush) override;
    Result __cdecl Update(float elapsed) override;
    void __cdecl Add(Display* display, ViewPort* view, const Material* material, GeometryChunk* chunk,
                     const DisplayLightPtrList* lights, const Matrix4* modelView);
    void __cdecl SetHazeTexture(ResourceDatabase* database, const PString& name);
    void __cdecl ReleaseHazeTexture();
    void __cdecl SetOffsetTiling(const Vector2& tiling);
    void __cdecl SetOffsetScaling(const ScaleTrack& track);
    void __cdecl SetScaleTime(float time);
    void __cdecl SetScrollSpeed(float speed);

protected:
    void __cdecl InitOffsetTexture();
    bool __cdecl PointVisible(Vector4& point);
    Rect __cdecl PointsExtents(Vector4 points[3], Rect viewport);
    Rect __cdecl GetExtents(Display* display, ViewPort* view, GeometryChunk* chunk, Matrix4& matrix);

public:
    Texture* hazeTexture = nullptr;
    DisplayTexture* frameTexture = nullptr;
    VertexProgram* vertexProgram = nullptr;
    TextureCombiner* combiner = nullptr;
    RenderKernel* kernel;
    Vector2 tiling{2.0f, 4.0f};
    Vector2 scale{0.02f, 0.02f};
    ScaleTrack scaling;
    float scrollSpeed = 0.25f;
    float scroll;
    bool initialized = false;
    Array<GeometryChunk*, 128> chunks;
    Array<Matrix4, 128> matrices;
    Rect extents;
};

class PreHazeChunkCache : public RenderingCache {
public:
    static PString PreHazeChunkCacheID;

    PreHazeChunkCache();
    ~PreHazeChunkCache() override;
    void __cdecl Reset() override;
    void __cdecl Begin(Display* display, ViewPort* view) override;
    void __cdecl End(Display* display, ViewPort* view) override;
    void __cdecl Enter(Display* display, ViewPort* view, bool flush) override;
    void __cdecl Leave(Display* display, ViewPort* view, bool flush) override;
    void __cdecl Add(Display* display, ViewPort* view, const Material* material, GeometryChunk* chunk,
                     const DisplayLightPtrList* lights, const Matrix4* modelView);

protected:
    void FlushPipe(int pipe, Display* display, ViewPort* view);

public:
    static constexpr int pipeLimit = 32;
    static constexpr int batchLimit = 32;
    GeometryChunk* chunks[pipeLimit][batchLimit];
    const DisplayLightPtrList* lights[pipeLimit][batchLimit];
    const Matrix4* matrices[pipeLimit][batchLimit];
    const Material* materials[pipeLimit];
    int pipeCount = 0;
    int counts[pipeLimit];
};

JET_LAYOUT32(sizeof(HazeChunkCache) == 0xa0);
JET_LAYOUT32(offsetof(HazeChunkCache, hazeTexture) == 0x38);
JET_LAYOUT32(offsetof(HazeChunkCache, scaling) == 0x5c);
JET_LAYOUT32(offsetof(HazeChunkCache, chunks) == 0x70);
JET_LAYOUT32(offsetof(HazeChunkCache, extents) == 0x88);
JET_LAYOUT32(sizeof(PreHazeChunkCache) == 0x312c);
JET_LAYOUT32(offsetof(PreHazeChunkCache, pipeCount) == 0x30a0);

}  // namespace Jet
