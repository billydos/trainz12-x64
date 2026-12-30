#include "../graphics/Render3DExtension_7c/HazeCache.h"

#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace Jet;

void Check(bool ok, const char* label)
{
    if (!ok) {
        std::fprintf(stderr, "HazeCache: %s\n", label);
        std::exit(1);
    }
}

template <class T>
T Proc(HMODULE module, const char* name)
{
    auto address = GetProcAddress(module, name);
    MEMORY_BASIC_INFORMATION info{};
    Check(address && VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info)) &&
          info.AllocationBase == module, name);
    return reinterpret_cast<T>(address);
}

template <class T>
T& At(void* p, unsigned offset)
{
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(p) + offset);
}

std::vector<unsigned> trace;

template <class T>
void Record(const T& value)
{
    static_assert(sizeof(T) % 4 == 0);
    const auto start = trace.size();
    trace.resize(start + sizeof(T) / 4);
    std::memcpy(&trace[start], &value, sizeof(value));
}

using Lights = const DisplayLightPtrList*;
using Add = void(__cdecl*)(void*, Display*, ViewPort*, const Material*, GeometryChunk*, Lights, const Matrix4*);
constexpr char addArgs[] = "@@QAAXPAVDisplay@2@PAVViewPort@2@PBVMaterial@2@PAVGeometryChunk@2@"
    "PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PBVMatrix4@2@@Z";

template <class Cache>
void CheckTables(HMODULE module, Cache* cache, const std::string& name, const char* id)
{
    auto table = [&](const char* prefix, const char* suffix) {
        return Proc<void*>(module, (prefix + name + "@Jet@@" + suffix).c_str());
    };
    Check(At<void*>(cache, 0) == table("??_7", "6BRenderingCache@1@@"), "RenderingCache table");
    Check(At<void*>(cache, 12) == table("??_8", "7B@"), "virtual base table");
    auto* ref = static_cast<ReferenceCount*>(cache);
    Check(At<void*>(ref, 0) == table("??_7", "6BReferenceCount@1@@") && ref->GetReferenceCount() == 1,
          "ReferenceCount table and initial ownership");
    const auto* key = Proc<PString*>(module, ("?" + name + "ID@" + name + "@Jet@@2VPString@2@A").c_str());
    Check(!std::strcmp(key->Text(), id) && At<PString>(cache, 0x10) == *key, "cache name");
    Record(At<float>(cache, 0x14));
    Record(At<unsigned>(cache, 0x1c));
}

struct BatchMaterial {
    FARPROC* table;
    int id;
};

void __cdecl Single(BatchMaterial* material, Display*, ViewPort*, GeometryChunk* chunk, Lights lights,
                    const Matrix4* matrix, int pass)
{
    Record(material->id);
    Record(pass);
    Record(chunk);
    Record(lights);
    Record(matrix);
}

void __cdecl Batch(BatchMaterial* material, Display* display, ViewPort* view, GeometryChunk** chunks,
                   Lights* lights, const Matrix4** matrices, unsigned count, int pass)
{
    Record(count);
    for (unsigned i = 0; i < count; ++i) Single(material, display, view, chunks[i], lights[i], matrices[i], pass);
}

void PreHaze(HMODULE module)
{
    using Cache = PreHazeChunkCache;
    alignas(Cache) unsigned char storage[sizeof(Cache)];
    std::memset(storage, 0x5a, sizeof(storage));
    auto* cache = Proc<Cache*(__thiscall*)(void*, int)>(module, "??0PreHazeChunkCache@Jet@@QAE@XZ")(storage, 1);
    CheckTables(module, cache, "PreHazeChunkCache", "PreHazeCache");
    FARPROC table[17]{};
    table[15] = reinterpret_cast<FARPROC>(Single);
    table[16] = reinterpret_cast<FARPROC>(Batch);
    BatchMaterial materials[34];
    auto add = Proc<Add>(module, (std::string("?Add@PreHazeChunkCache@Jet") + addArgs).c_str());
    auto put = [&](int i, unsigned token) {
        materials[i] = {table, i};
        add(cache, nullptr, nullptr, reinterpret_cast<Material*>(&materials[i]),
            reinterpret_cast<GeometryChunk*>(0x1000 + token), reinterpret_cast<Lights>(0x2000 + token),
            reinterpret_cast<const Matrix4*>(0x3000 + token));
    };
    cache->Begin(nullptr, nullptr);
    for (int i = 0; i < 32; ++i) put(i, i);
    put(7, 77);
    put(9, 99);
    put(32, 132);  // evict the earlier of two equally full pipes
    Check(cache->materials[7] == reinterpret_cast<Material*>(&materials[32]), "pipe eviction tie");
    for (int i = 0; i < 32; ++i) put(32, 200 + i);
    Check(cache->counts[7] == 1, "full batch restarts");
    put(33, 133);
    cache->End(nullptr, nullptr);
    cache->Enter(nullptr, nullptr, false);
    Check(cache->pipeCount == 32, "End keeps the batches");
    cache->Leave(nullptr, nullptr, true);
    Check(!cache->pipeCount, "Leave flush");
    put(1, 13);
    cache->Enter(nullptr, nullptr, true);
    Check(!cache->pipeCount, "Enter flush");
    put(2, 15);
    cache->Reset();
    Check(!cache->pipeCount, "explicit reset");
    Proc<void(__thiscall*)(Cache*)>(module, "??_DPreHazeChunkCache@Jet@@QAEXXZ")(cache);
}

void Tracks(HMODULE module, HazeChunkCache* cache)
{
    using Cache = HazeChunkCache;
    using Track = Cache::ScaleTrack;
    auto set = Proc<void(__cdecl*)(Cache*, const Track&)>(module,
        "?SetOffsetScaling@HazeChunkCache@Jet@@QAAXABV?$KeyFrame@VVector2@Jet@@V?$DefaultInterpolator@VVector2@Jet@@@2@@2@@Z");
    auto sample = Proc<void(__cdecl*)(Cache*, float)>(module, "?SetScaleTime@HazeChunkCache@Jet@@QAAXM@Z");
    auto* modifier = static_cast<Modifier*>(cache);
    Check(At<void*>(modifier, 0) == Proc<void*>(module, "??_7HazeChunkCache@Jet@@6B@"), "Modifier table");
    Record(modifier->GetPriority());
    Record(cache->tiling);
    Record(cache->scale);
    Record(cache->scrollSpeed);
    Proc<void(__cdecl*)(Cache*, const Vector2&)>(module, "?SetOffsetTiling@HazeChunkCache@Jet@@QAAXABVVector2@2@@Z")
        (cache, {1.25f, -3.1f});
    Proc<void(__cdecl*)(Cache*, float)>(module, "?SetScrollSpeed@HazeChunkCache@Jet@@QAAXM@Z")(cache, 0.5f);
    for (float dt : {2.0f, 0.125f, -0.75f, 19.0f}) {
        Record(modifier->Update(dt).code);
        Record(cache->scroll);
    }
    Track track;
    track.flags = 123;
    track.keys.Add({0.125f, {2.4f, -1.7f}});
    set(cache, track);
    Record(cache->scale);
    for (int i = 1; i <= 16; ++i) track.keys.Add({0.125f + i / 24.0f, {i * 1.75f, 0.15f - i}});
    set(cache, track);
    Check(cache->scaling.keys.head != track.keys.head && cache->scaling.keys.Count() == 17, "deep copy");
    track.keys.RemoveAll();
    Record(cache->scale);
    Record(cache->scaling.flags);
    for (float time : {-2.15f, -1.0f, 0.0f, 0.125f, 0.414f, 0.647f, 0.782f, 1.0f, 1.25f, 2.0f}) {
        sample(cache, time);
        Record(cache->scale);
    }
    track.keys.Add({0, {3, 6}});
    track.keys.Add({1, {-4, 8}});
    set(cache, track);
    for (float time : {0.0f, 1.0f, 2.0f, 3.0f}) {
        sample(cache, time);
        Record(cache->scale);
    }
}

// Recording endpoints for the two program managers, frame copy and shader pass.
struct Program {
    FARPROC* table;
    int* vbtable;
    FARPROC* referenceTable;
    int refs;
};
struct TextureRef { FARPROC* table; int refs; };
struct Frame { FARPROC* table; bool deleted; };
struct Endpoint { FARPROC* table; void* product; };
struct Device {
    FARPROC* table;
    unsigned char pad[0x50];
    unsigned char* state;
    unsigned char target[0x28c - 0x58];
    Size size;
    Endpoint* vertex;
    Endpoint* combiner;
    Frame* frame;
    Matrix4 projection;
};

int* __cdecl Vertex(Endpoint* self, int* result, RenderKernel*, VertexProgram** program, VertexType* type,
                    bool shared, const PString& name, const PString& file, const ResourceDatabase* db,
                    const PreProcessorArray* defines)
{
    Check(!type && !shared && !db && !defines && !std::strcmp(name.Text(), "HazeShimmer_NoTex") &&
          !std::strcmp(file.Text(), "HazeShimmer_Vtx"), "vertex program request");
    *program = static_cast<VertexProgram*>(self->product);
    *result = 0;
    return result;
}

int* __cdecl Pixel(Endpoint* self, int* result, RenderKernel*, TextureCombiner** program, const PString& name,
                   const ResourceDatabase* db)
{
    Check(!db && !std::strcmp(name.Text(), "HazeShimmer"), "combiner request");
    *program = static_cast<TextureCombiner*>(self->product);
    *result = 0;
    return result;
}

Texture* __cdecl LoadHaze(Endpoint* self, const ResourceDatabase* db, const PString& name, const Jet::String&)
{
    Check(!db && !std::strcmp(name.Text(), "haze-test"), "texture manager request");
    auto* texture = static_cast<Texture*>(self->product);
    texture->AddReference();
    return texture;
}

void* __fastcall DeleteFrame(Frame* self, void*, unsigned flags)
{
    self->deleted = flags == 1;
    return self;
}

bool __cdecl CreateFrame(Frame*, const Size& size, const DisplayFormat& format, TextureDimension dimension,
                         unsigned mips, TextureAutoMip autoMip, unsigned depth, float anisotropy, TextureHint hint,
                         TextureFilter min, TextureFilter mag, TextureFilter mip, TextureWrap s, TextureWrap t,
                         const RenderTextureConstruct&)
{
    Record(size);
    Record(int(format.id));
    Record(dimension);
    Record(mips);
    Record(autoMip);
    Record(depth);
    Record(anisotropy);
    Record(hint);
    Record(min);
    Record(mag);
    Record(mip);
    Record(s);
    Record(t);
    return false;
}

bool __cdecl LoadFrame(Frame*, unsigned level, const DisplayFormat& format, const Bitmap& bitmap, unsigned face)
{
    Record(level);
    Record(int(format.id));
    Record(bitmap.GetFormat());
    Record(face);
    return true;
}

bool __cdecl CopyFrame(Frame*, unsigned level, const Point& at, const Rect& area, unsigned face)
{
    Record(level);
    Record(at);
    Record(area);
    Record(face);
    return true;
}

struct VertexData { Vector3 pos; float padding; };
struct Geometry {
    FARPROC* table;
    unsigned char pad[0x14];
    unsigned primitive, count;
    unsigned char unused[12];
    void* indices;
    VertexData* vertices;
};

GeometryChunk::Vector3Ptr* __cdecl Positions(Geometry* chunk, GeometryChunk::Vector3Ptr* out, int type, int stream)
{
    Check(type == 1 && stream == 0, "position stream");
    *out = {sizeof(VertexData), reinterpret_cast<Vector3*>(chunk->vertices)};
    return out;
}

void __cdecl Render(Geometry*, Display*, ViewPort*, const VertexProgram* shader, bool bones, int stream)
{
    Check(!shader && bones && !stream, "geometry pass");
    Record(0xface);
}

void Haze(HMODULE module)
{
    using Cache = HazeChunkCache;
    alignas(Cache) unsigned char storage[sizeof(Cache)];
    alignas(void*) unsigned char kernel[0xa0]{};
    auto construct = Proc<Cache*(__thiscall*)(void*, RenderKernel*, int)>(module,
        "??0HazeChunkCache@Jet@@QAE@PAVRenderKernel@1@@Z");
    auto destroy = Proc<void(__thiscall*)(Cache*)>(module, "??_DHazeChunkCache@Jet@@QAEXXZ");
    auto add = Proc<Add>(module, (std::string("?Add@HazeChunkCache@Jet") + addArgs).c_str());
    auto visible = Proc<bool(__cdecl*)(Cache*, Vector4&)>(module, "?PointVisible@HazeChunkCache@Jet@@IAA_NAAVVector4@2@@Z");
    auto bounds = Proc<Rect*(__cdecl*)(Cache*, Rect*, Vector4*, Rect)>(module,
        "?PointsExtents@HazeChunkCache@Jet@@IAA?AURect@2@QAVVector4@2@U32@@Z");
    FARPROC backend[108]{}, frameTable[9]{}, programTable[26]{}, geometryTable[50]{}, textureTable[18]{};
    FARPROC vertexTable[4]{}, combinerTable[3]{}, managerTable[4]{};
    int vbtable[]{-4, 4};
    Program shader{programTable, vbtable, nullptr, 2}, combiner{programTable, vbtable, nullptr, 2};
    Frame frame{frameTable};
    TextureRef texture{textureTable, 1};
    Endpoint vertex{vertexTable, &shader}, pixel{combinerTable, &combiner}, manager{managerTable, &texture};
    At<Endpoint*>(kernel, 0x94) = &manager;
    unsigned char state[0x120]{};
    state[0xa0] = 2;
    At<Rect>(state, 0x54) = {1, 2, 41, 43};
    Device device{};
    device.table = backend;
    device.state = state;
    device.size = {1280, 960};
    device.frame = &frame;
    device.combiner = &pixel;
    auto* display = reinterpret_cast<Display*>(&device);
    alignas(void*) unsigned char port[0xf4]{};
    At<Rect>(port, 0x24) = {11, 31, 913, 723};
    auto* view = reinterpret_cast<ViewPort*>(port);
    backend[80] = reinterpret_cast<FARPROC>(+[](Device* d) { Record(80); return d->vertex; });
    backend[78] = reinterpret_cast<FARPROC>(+[](Device* d) { Record(78); return d->combiner; });
    backend[38] = reinterpret_cast<FARPROC>(+[](Device* d) { Record(38); return d->frame; });
    backend[28] = reinterpret_cast<FARPROC>(+[](Device* d, Matrix4* out) { *out = d->projection; return out; });
    backend[75] = reinterpret_cast<FARPROC>(+[](Device*, int stage) { Record(stage); });
    backend[101] = reinterpret_cast<FARPROC>(+[](Device*, const Rect& rect) { Record(rect); });
    backend[107] = reinterpret_cast<FARPROC>(+[](Device*, int kind, int value) { Record(kind); Record(value); });
    vertexTable[3] = reinterpret_cast<FARPROC>(Vertex);
    combinerTable[2] = reinterpret_cast<FARPROC>(Pixel);
    managerTable[3] = reinterpret_cast<FARPROC>(LoadHaze);
    frameTable[0] = reinterpret_cast<FARPROC>(DeleteFrame);
    frameTable[1] = reinterpret_cast<FARPROC>(CreateFrame);
    frameTable[3] = reinterpret_cast<FARPROC>(LoadFrame);
    frameTable[5] = reinterpret_cast<FARPROC>(CopyFrame);
    frameTable[8] = reinterpret_cast<FARPROC>(+[](Frame*, unsigned unit) { Record(unit); return true; });
    programTable[5] = reinterpret_cast<FARPROC>(+[](Program*) { Record(5); return true; });
    programTable[6] = reinterpret_cast<FARPROC>(+[](Program*) { Record(6); return true; });
    programTable[15] = reinterpret_cast<FARPROC>(+[](Program*, int mode) { Record(mode); });
    programTable[23] = reinterpret_cast<FARPROC>(+[](Program*, int reg, const Vector4& value) {
        Record(reg); Record(value); return true;
    });
    programTable[25] = reinterpret_cast<FARPROC>(+[](Program*, int reg, const Matrix4& matrix, int count) {
        Record(reg); Record(count); Record(matrix);
    });
    textureTable[17] = reinterpret_cast<FARPROC>(+[](TextureRef*, int unit) { Record(unit); });
    geometryTable[49] = reinterpret_cast<FARPROC>(Positions);
    geometryTable[14] = reinterpret_cast<FARPROC>(Render);

    auto* cache = construct(storage, nullptr, 1);
    cache->Begin(display, view);
    device.vertex = &vertex;
    cache->Begin(display, view);
    Check(cache->initialized && !cache->vertexProgram, "failed Begin is not retried");
    destroy(cache);

    std::memset(storage, 0x5a, sizeof(storage));
    cache = construct(storage, reinterpret_cast<RenderKernel*>(kernel), 1);
    CheckTables(module, cache, "HazeChunkCache", "HazeCache");
    Tracks(module, cache);
    for (Vector4 point : {Vector4{0, 0, 300, 0}, {-2, 2, -400, 2}, {2.01f, 1, 0, 2}, {0, 0, 0, -1}})
        Record(int(visible(cache, point)));
    Vector4 points[3]{{-1.6f, -0.9f}, {1.7f, 0.5f}, {0.4f, 0.3f}};
    for (int i = 0; i < 4; ++i) {
        Rect out;
        bounds(cache, &out, points, {19, 17, 1001, 793});
        Record(out);
        points[i % 3] = {1, 1, 0, 1};
    }
    cache->Begin(display, view);
    Check(cache->frameTexture && cache->combiner && cache->vertexProgram, "haze resources");
    auto load = Proc<void(__cdecl*)(Cache*, ResourceDatabase*, const PString&)>(module,
        "?SetHazeTexture@HazeChunkCache@Jet@@QAAXPAVResourceDatabase@2@ABVPString@2@@Z");
    load(cache, nullptr, PString("haze-test"));
    load(cache, nullptr, PString("haze-test"));
    Check(texture.refs == 2, "replacement ownership");

    struct Indices { unsigned header[4]; unsigned short items[6]; } indices{{}, {0, 2, 1, 3, 4, 5}};
    VertexData vertices[]{{{-0.92f, -0.95f, 0.2f}}, {{0.93f, 0.91f, 0.3f}}, {{0, 0, 0}},
                          {{2, 3, 0}}, {{4, 5, 0}}, {{3, 7, 0}}};
    Geometry geometry{geometryTable, {}, 4, 2, {}, &indices, vertices};
    auto* chunk = reinterpret_cast<GeometryChunk*>(&geometry);
    Matrix4 identity{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    device.projection = identity;
    cache->Enable(false);
    add(cache, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    Check(cache->chunks.IsEmpty(), "disabled Add");
    cache->Enable(true);
    add(cache, display, view, nullptr, chunk, nullptr, &identity);
    Check(cache->extents.w > 512 && cache->extents.h > 512, "multi-tile projected bounds");
    Record(cache->extents);
    device.projection = {{0.91f, 0.013f, 0.66f, 0.03f, 0.021f, 1.05f, 0.82f, 0.003f,
                          0.7f, 0.034f, 0.84f, 0.002f, 0.023f, 0.11f, 0.8f, 1.1f}};
    Matrix4 model = device.projection;
    model.m[4] = -0.312f;
    model.m[6] = -0.217f;
    add(cache, display, view, nullptr, chunk, nullptr, &model);
    Record(cache->matrices[1]);
    Record(cache->extents);
    cache->End(display, view);
    Check((state[0xa0] & 2) && At<Rect>(state, 0x54).w == 41, "restored depth and scissor");
    cache->Reset();
    Record(cache->extents);
    Check(cache->chunks.IsEmpty() && cache->matrices.IsEmpty() && cache->extents.w > 512,
          "Reset clears queues but retains projected bounds");
    cache->Begin(display, view);
    Check(!cache->extents.w && !cache->extents.h, "Begin clears frame bounds");
    geometry.vertices = nullptr;
    for (int i = 0; i < 129; ++i) add(cache, display, view, nullptr, chunk, nullptr, &identity);
    Check(cache->chunks.Count() == 129 && cache->matrices.Count() == 129 && !cache->extents.w,
          "missing vertex data retains queued geometry");
    Record(cache->chunks.Capacity());
    Record(cache->matrices.Capacity());
    cache->Enter(display, view, false);
    cache->Leave(display, view, true);
    Check(cache->chunks.IsEmpty() && cache->matrices.IsEmpty(), "flush queues");
    destroy(cache);
    Check(frame.deleted && texture.refs == 1 && shader.refs == 1 && combiner.refs == 1, "resource release");
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 2 || !SetDllDirectoryA(argv[1])) return 2;
    const std::string dir = argv[1];
    auto retail = LoadLibraryA((dir + "\\Render3DExtension_7c_orig.dll").c_str());
    auto local = LoadLibraryA((dir + "\\Render3DExtension_7c.dll").c_str());
    Check(retail && local && retail != local, "load DLL pair");
    for (auto test : {PreHaze, Haze}) {
        trace.clear();
        test(retail);
        const auto expected = std::move(trace);
        trace.clear();
        test(local);
        Check(trace.size() == expected.size(), "event count");
        for (size_t i = 0; i < trace.size(); ++i) {
            if (trace[i] == expected[i]) continue;
            std::fprintf(stderr, "%s word %zu: expected %08x, got %08x\n", test == PreHaze ? "PreHaze" : "Haze",
                         i, expected[i], trace[i]);
            return 1;
        }
    }
    std::puts("Haze cache and pre-haze batches matched retail");
}
