#include "HazeCache.h"

#include <jet/Render3DCoreCamera.h>

#include <algorithm>
#if !defined(_M_IX86)
#include <cmath>
#endif

namespace Jet {
namespace {

#include "HazeCachePrograms.h"

constexpr Size tile{512, 256};

// 0x5d48 and 0x5e65 use x87 unsigned pixel distances. The Y translation is
// subtracted on the FPU stack, before rounding to a shader constant.
float FrameCoordinate(unsigned pixels, float factor, float origin = 0.0f)
{
#if defined(_M_IX86)
    const __int64 value = pixels;
    float result;
    __asm {
        fild value
        fmul factor
        fadd origin
        fstp result
    }
    return result;
#else
    return static_cast<float>(static_cast<double>(pixels) * factor + origin);
#endif
}

void CopyOffset(Vector2& target, const Vector2& source)
{
#if defined(_M_IX86)
    // The x87 copies in the setters quiet signalling NaNs.
    __asm {
        mov ecx, source
        mov eax, target
        fld dword ptr [ecx]
        fstp dword ptr [eax]
        fld dword ptr [ecx + 4]
        fstp dword ptr [eax + 4]
    }
#else
    target = source;
#endif
}

float TrackTime(float time)
{
    if (time == 1.0f) return time;
    const float biased = time - 0.5f;
#if defined(_M_IX86)
    int cycles;
    __asm {
        fld biased
        fistp cycles
    }
    return time - static_cast<float>(cycles);
#else
    return time - std::nearbyint(biased);
#endif
}

Vector2 Interpolate(const HazeChunkCache::ScaleTrack::Key& a, const HazeChunkCache::ScaleTrack::Key& b,
                    float time, bool wrap)
{
    if (a.time == b.time) return wrap ? b.value : a.value;
    float start = a.time, end = b.time;
    if (wrap) {
        if (time >= start) end += 1.0f;
        else start -= 1.0f;
    }
    const float t = (time - start) / (end - start);
    return {a.value.x + (b.value.x - a.value.x) * t, a.value.y + (b.value.y - a.value.y) * t};
}

void MergeSpan(int& start, int& length, int other, int size)
{
    if (length <= 0) {
        start = other;
        length = size;
    } else if (size > 0) {
        const int last = std::max(start + length - 1, other + size - 1);
        start = std::min(start, other);
        length = last - start + 1;
    }
}

void Merge(Rect& a, const Rect& b)
{
    MergeSpan(a.x, a.w, b.x, b.w);
    MergeSpan(a.y, a.h, b.y, b.h);
}

// 0x7140: the first row and the remaining three have different SSE addition orders.
void Project(Matrix4& matrix, const Matrix4& projection)
{
    for (int row = 0; row < 4; ++row) {
        float* m = matrix.m + row * 4;
        const float x = m[0], y = m[1], z = m[2], w = m[3];
        for (int column = 0; column < 4; ++column) {
            const float* p = projection.m + column;
            m[column] = row == 0 ? y * p[4] + w * p[12] + z * p[8] + x * p[0]
                                 : w * p[12] + z * p[8] + x * p[0] + y * p[4];
        }
    }
}

Vector4 Transform(const Matrix4& matrix, const Vector3& v)
{
    auto component = [&](int i) {
        const float* m = matrix.m + i;
        return v.z * m[8] + v.y * m[4] + v.x * m[0] + m[12];
    };
    return {component(0), component(1), component(2), component(3)};
}

}  // namespace

PString HazeChunkCache::HazeChunkCacheID("HazeCache");
PString PreHazeChunkCache::PreHazeChunkCacheID("PreHazeCache");

HazeChunkCache::HazeChunkCache(RenderKernel* owner)
    : RenderingCache(HazeChunkCacheID, 9.0f), Modifier(owner, PString("HazeCache"), 0.5f), kernel(owner)
{
    VertexProgramManager::RegisterBuiltInPrograms(PString("HazeShimmer_Vtx"), HazeShimmerVtx);
    TextureCombinerManager::RegisterBuiltInPrograms(PString("HazeShimmer"), HazeShimmerPxl);
    scroll = 0.0f;
}

HazeChunkCache::~HazeChunkCache()
{
    delete frameTexture;
    frameTexture = nullptr;
    ReleaseHazeTexture();
    if (vertexProgram) vertexProgram->ReleaseReference();
    if (combiner) combiner->ReleaseReference();
}

void __cdecl HazeChunkCache::SetHazeTexture(ResourceDatabase* database, const PString& name)
{
    ReleaseHazeTexture();
    if (auto* manager = static_cast<TextureManager*>(kernel->TextureManager()))
        hazeTexture = manager->Create(database, name, String());
}

void __cdecl HazeChunkCache::ReleaseHazeTexture()
{
    if (hazeTexture) hazeTexture->ReleaseReference();
    hazeTexture = nullptr;
}

void __cdecl HazeChunkCache::InitOffsetTexture() {}  // 0x7a20: bare return

void __cdecl HazeChunkCache::SetOffsetTiling(const Vector2& value) { CopyOffset(tiling, value); }

void __cdecl HazeChunkCache::SetOffsetScaling(const ScaleTrack& track)
{
    scaling.flags = track.flags;
    scaling.keys.RemoveAll();
    scaling.keys.AppendChunks(track.keys);
    SetScaleTime(0.5f);
}

void __cdecl HazeChunkCache::SetScaleTime(float time)
{
    time = TrackTime(time);
    const auto& keys = scaling.keys;
    // 0x6cf5 leaves the result unwritten for an empty track; don't copy indeterminate stack bytes.
    if (keys.IsEmpty()) return;
    auto previous = keys.First();
    if (time == (*previous).time || keys.Count() == 1) {
        CopyOffset(scale, (*previous).value);
        return;
    }
    if (!(time < (*previous).time)) {
        auto next = previous;
        for (++next; next != keys.End(); ++next) {
            if ((*next).time >= time) {
                CopyOffset(scale, Interpolate(*previous, *next, time, false));
                return;
            }
            previous = next;
        }
    }
    CopyOffset(scale, Interpolate(*keys.Last(), *keys.First(), time, true));
}

void __cdecl HazeChunkCache::SetScrollSpeed(float speed) { scrollSpeed = speed; }

Modifier::Result __cdecl HazeChunkCache::Update(float elapsed)
{
    scroll = scrollSpeed * elapsed + scroll;
    if (scroll > 1.0f) scroll -= 1.0f;
    return 0;
}

void __cdecl HazeChunkCache::Reset()
{
    chunks.RemoveAll();
    matrices.RemoveAll();
}

void __cdecl HazeChunkCache::Begin(Display* display, ViewPort*)
{
    extents = {};
    HazeChunkCache::Reset();
    if (initialized) return;
    initialized = true;  // 0x58f3: even a failed lookup consumes the only attempt.
    if (!vertexProgram) {
        auto* manager = VCall<VertexProgramManager*>(display, 0x140);
        if (!manager || manager->Create(kernel, vertexProgram, nullptr, false, PString("HazeShimmer_NoTex"),
                                        PString("HazeShimmer_Vtx"), nullptr, nullptr).code) return;
    }
    if (!combiner) {
        auto* manager = VCall<TextureCombinerManager*>(display, 0x138);
        if (!manager || manager->Create(kernel, combiner, PString("HazeShimmer"), nullptr).code) return;
    }
    if (frameTexture) return;
    frameTexture = VCall<DisplayTexture*>(display, 0x98);
    if (!frameTexture) return;
    frameTexture->Create(tile, DisplayFormat(DFORMAT_DEFAULT), TextureDimension{}, 1, TextureAutoMip{}, 0, 1.0f,
                         TextureHint(1), TextureFilter(1), TextureFilter(1), TextureFilter{}, TextureWrap(1),
                         TextureWrap(1), RenderTextureConstruct());
    Bitmap bitmap(tile, Bitmap::RGB, nullptr);
    DisplayFormat format(DFormatId(5));
    frameTexture->Load(0, format, bitmap, 0);
}

void __cdecl HazeChunkCache::Enter(Display* display, ViewPort* view, bool flush)
{
    if (flush) Flush(display, view);
}

void __cdecl HazeChunkCache::Leave(Display* display, ViewPort* view, bool flush)
{
    if (flush) Flush(display, view);
}

bool __cdecl HazeChunkCache::PointVisible(Vector4& p)
{
    return p.w >= 0.0f && p.x >= -p.w && p.x <= p.w && p.y >= -p.w && p.y <= p.w;
}

Rect __cdecl HazeChunkCache::PointsExtents(Vector4 points[3], Rect viewport)
{
    float left = 2.0f, bottom = 2.0f, right = -2.0f, top = -2.0f;
    for (int i = 0; i < 3; ++i) {
        left = std::min(left, points[i].x);
        bottom = std::min(bottom, points[i].y);
        right = std::max(right, points[i].x);
        top = std::max(top, points[i].y);
    }
    left = std::max((left + 1.0f) * 0.5f, 0.0f);
    bottom = std::max((bottom + 1.0f) * 0.5f, 0.0f);
    right = std::min((right + 1.0f) * 0.5f, 1.0f);
    top = std::min((top + 1.0f) * 0.5f, 1.0f);
    const float width = static_cast<float>(viewport.w), height = static_cast<float>(viewport.h);
    return {std::min(static_cast<int>(width * left), viewport.w - 1),
            std::min(static_cast<int>(height * bottom), viewport.h - 1),
            std::min(static_cast<int>(width * (right - left)) + 1, viewport.w),
            std::min(static_cast<int>(height * (top - bottom)) + 1, viewport.h)};
}

Rect __cdecl HazeChunkCache::GetExtents(Display* display, ViewPort* view, GeometryChunk* chunk, Matrix4& matrix)
{
    Rect viewport;
    view->GetExtents(viewport);
    viewport.y = display->GetTargetSize().h - viewport.y - viewport.h;
    Matrix4 projection;
    VCall<void>(display, 0x70, &projection);
    Project(matrix, projection);

    GeometryChunk::Vector3Ptr positions;
    // The retail eight-byte vertex view is returned through a hidden pointer, not EDX:EAX.
    VCall<void>(chunk, 0xc4, &positions, VIT_POSITION, 0);
    if (!positions.data) return {};
    Rect result{};
    for (unsigned i = 0; i < chunk->GetNumPrimitives(); ++i) {
        unsigned long indices[3];
        chunk->GetTriangleIndexes(i, indices[0], indices[1], indices[2]);
        Vector4 points[3];
        for (int j = 0; j < 3; ++j) {
            auto* p = reinterpret_cast<const char*>(positions.data) + indices[j] * positions.stride;
            points[j] = Transform(matrix, *reinterpret_cast<const Vector3*>(p));
        }
        if (!PointVisible(points[0]) && !PointVisible(points[1]) && !PointVisible(points[2])) continue;
        for (auto& p : points) {
            const float inverse = 1.0f / p.w;
            p = {p.x * inverse, p.y * inverse, p.z * inverse, 1.0f};
        }
        Merge(result, PointsExtents(points, viewport));
    }
    result.x += viewport.x;
    result.y += viewport.y;
    return result;
}

void __cdecl HazeChunkCache::Add(Display* display, ViewPort* view, const Material*, GeometryChunk* chunk,
                                const DisplayLightPtrList*, const Matrix4* modelView)
{
    if (!enabled) return;
    Matrix4 projected = *modelView;
    chunks.Add(chunk);
    const Rect bounds = GetExtents(display, view, chunk, projected);
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < i; ++j) std::swap(projected.m[4 * i + j], projected.m[4 * j + i]);
    matrices.Add(projected);
    Merge(extents, bounds);
}

void __cdecl HazeChunkCache::End(Display* display, ViewPort* view)
{
    if (!combiner || !vertexProgram || !frameTexture || !hazeTexture || chunks.IsEmpty()) return;
    const Rect viewport = view->GetLocalExtents();
    const int height = display->GetTargetSize().h;
    const unsigned originX = view->GetX();
    const unsigned originY = height - viewport.h - view->GetY();
    const Rect saved = display->GetScissor();
    VCall<void>(vertexProgram, 0x3c, 1);
    combiner->Bind();
    const float u = tiling.x * 0.5f, v = tiling.y * 0.5f;
    vertexProgram->SetLocalConstant(5, Vector4{u, v, u, v - scroll});
    vertexProgram->SetLocalConstant(6, Vector4{scale.x * 2.0f, scale.y * 2.0f, scale.x, scale.y});
    display->SetDepthWriteMode(false);

    const float sx = FrameCoordinate(viewport.w, 1.0f / 1024);
    const float sy = FrameCoordinate(viewport.h, 1.0f / 512);
    for (unsigned x = extents.x; x < unsigned(extents.x) + extents.w; x += tile.w) {
        const float offsetX = FrameCoordinate(x - originX, 1.0f / 512);
        for (unsigned y = extents.y; y < unsigned(extents.y) + extents.h; y += tile.h) {
            const int w = std::min(unsigned(tile.w), unsigned(extents.x) + extents.w - x);
            const int h = std::min(unsigned(tile.h), unsigned(extents.y) + extents.h - y);
            const Point at{int(x), int(y)};
            frameTexture->SubloadFromFrame(0, at, {0, 0, w, h}, 0);
            display->SetScissor({at.x, at.y, w, h});
            const float offsetY = FrameCoordinate(y - originY, -1.0f / 256, sy);
            vertexProgram->SetLocalConstant(4, Vector4{sx, sy, sx - offsetX, offsetY});
            hazeTexture->Bind(0);
            frameTexture->Bind(1);
            for (unsigned i = 0; i < chunks.Count(); ++i) {
                VCall<void>(vertexProgram, 0x64, 0, matrices[i].m, 4);
                chunks[i]->RenderGeometry(display, view, nullptr, true, 0);
            }
            VCall<void>(display, 0x12c, 0);
            VCall<void>(display, 0x12c, 1);
        }
    }
    vertexProgram->End();
    combiner->End();
    display->SetDepthWriteMode(true);
    display->SetScissor(saved);
}

PreHazeChunkCache::PreHazeChunkCache() : RenderingCache(PreHazeChunkCacheID, 8.0f) {}
PreHazeChunkCache::~PreHazeChunkCache() = default;

void __cdecl PreHazeChunkCache::Reset() { pipeCount = 0; }
void __cdecl PreHazeChunkCache::Begin(Display*, ViewPort*) { pipeCount = 0; }

void __cdecl PreHazeChunkCache::Enter(Display* display, ViewPort* view, bool flush)
{
    if (flush) Flush(display, view);
}

void __cdecl PreHazeChunkCache::Leave(Display* display, ViewPort* view, bool flush)
{
    if (flush) Flush(display, view);
}

void PreHazeChunkCache::FlushPipe(int pipe, Display* display, ViewPort* view)
{
    if (counts[pipe] > 1)
        materials[pipe]->RenderNumChunks(display, view, chunks[pipe], lights[pipe], matrices[pipe], counts[pipe], -1);
    else
        materials[pipe]->RenderChunk(display, view, chunks[pipe][0], lights[pipe][0], matrices[pipe][0], -1);
}

void __cdecl PreHazeChunkCache::End(Display* display, ViewPort* view)
{
    for (int i = 0; i < pipeCount; ++i) FlushPipe(i, display, view);
}

void __cdecl PreHazeChunkCache::Add(Display* display, ViewPort* view, const Material* material, GeometryChunk* chunk,
                                   const DisplayLightPtrList* lightList, const Matrix4* modelView)
{
    int pipe = 0, fullest = 0;
    for (; pipe < pipeCount; ++pipe) {
        if (materials[pipe] == material) break;
        if (counts[pipe] > counts[fullest]) fullest = pipe;
    }
    if (pipe == pipeCount) {
        if (pipeCount == pipeLimit) {
            pipe = fullest;
            FlushPipe(pipe, display, view);
        } else {
            ++pipeCount;
        }
        materials[pipe] = material;
        counts[pipe] = 0;
    } else if (counts[pipe] == batchLimit) {
        FlushPipe(pipe, display, view);
        counts[pipe] = 0;
    }
    const int index = counts[pipe]++;
    chunks[pipe][index] = chunk;
    lights[pipe][index] = lightList;
    matrices[pipe][index] = modelView;
}

}  // namespace Jet
