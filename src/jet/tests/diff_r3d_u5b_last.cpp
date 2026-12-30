// Differential test of Render3DCore_7c U5b last wave (U5bLast): the bump tangent generator, the six light-type
// initialisers, fixed vertex formats, program managers, light-pass properties and the SetScissor early exit.
//
// usage: diff_r3d_u5b_last.exe <dir with Render3DCore_7c.dll, Render3DCore_7c_orig.dll and the Jet modules> [rounds]
#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

LONG CALLBACK VectoredHandler(EXCEPTION_POINTERS* info)
{
    HMODULE module = nullptr;
    const void* address = info->ExceptionRecord->ExceptionAddress;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       static_cast<LPCSTR>(address), &module);
    char name[MAX_PATH] = "?";
    if (module) GetModuleFileNameA(module, name, sizeof name);
    std::printf("FAULT %p code %08x in %s+%x\n", address, info->ExceptionRecord->ExceptionCode, name,
                module ? unsigned(std::uintptr_t(address) - std::uintptr_t(module)) : 0);
    std::fflush(stdout);
    return EXCEPTION_CONTINUE_SEARCH;
}

unsigned long long checks, bad;
void Check(bool ok, const char* what)
{
    ++checks;
    if (!ok) {
        ++bad;
        std::printf("MISMATCH %s\n", what);
    }
}
void CheckBytes(const void* a, const void* b, unsigned n, const char* what)
{
    Check(std::memcmp(a, b, n) == 0, what);
}
void CheckFloats(const float* a, const float* b, unsigned n, const char* what)
{
    for (unsigned i = 0; i < n; ++i)
        if (std::memcmp(&a[i], &b[i], 4) != 0) {
            std::printf("%s at %u: ours %.9g orig %.9g\n", what, i, a[i], b[i]);
            Check(false, what);
            return;
        }
    Check(true, what);
}

HMODULE ours, orig, renderSystem;

template <class F>
F Proc(HMODULE module, const char* name, const char* side)
{
    auto fn = reinterpret_cast<F>(GetProcAddress(module, name));
    if (!fn) {
        std::printf("missing export %s in %s\n", name, side);
        std::exit(2);
    }
    return fn;
}

bool(__thiscall* release)(void*);

const char* Text(const void* string)
{
    const auto node = *static_cast<const char* const*>(string);
    return node ? node + 0x18 : "";
}

struct ItemView {
    unsigned int stride;
    void* data;
};
struct Vec3 {
    float x, y, z;
};
struct Vec2 {
    float x, y;
};

// A GeometryChunk-shaped object for CreateTangentVectors. Only the fields the original reads are present.
struct FakeChunk {
    void** vtable;                 // +0x00
    unsigned char pad04[0x14];     // +0x04
    unsigned int flags;            // +0x18
    unsigned int numPrimitives;    // +0x1c
    unsigned int numIndices;       // +0x20
    unsigned int numVertices;      // +0x24
    unsigned char pad28[4];        // +0x28
    unsigned char* indexBlock;     // +0x2c
};
static_assert(sizeof(FakeChunk) == 0x30, "FakeChunk");

// The index array block GetTriangleIndexes reads: the words start at +0x10.
struct IndexBlock {
    unsigned int refs;
    unsigned int count;
    unsigned int itemSize;
    unsigned int capacity;
    unsigned short data[16];
};
static_assert(offsetof(IndexBlock, data) == 0x10, "IndexBlock");

ItemView g_tangent, g_normal, g_position, g_uv;
int g_lastType;
int g_viewCalls;
void __cdecl GetVector3Item(void* self, ItemView* out, int type, int stream)
{
    (void)self;
    (void)stream;
    g_lastType = type;
    ++g_viewCalls;
    *out = type == 0x1a ? g_tangent : type == 1 ? g_normal : g_position;
}
void __cdecl GetVector2Item(void* self, ItemView* out, int type, int stream)
{
    (void)self;
    (void)stream;
    g_lastType = type;
    *out = g_uv;
}

// Record both manager calls without patching the renderer: only the bump plugins dispatch LoadLightPrograms virtually.
struct Recorder {
    int registrations;
    int registerSlot;
    int typeCalls;
    int types[6];
    int loadCalls;
    int combinerCalls;
    int overload[12];
    char file[12][64];
    char vp[12][64];
    char tc[12][64];
};
Recorder g_rec;

template <int Slot>
void __cdecl RecRegister(void*)
{
    ++g_rec.registrations;
    g_rec.registerSlot = Slot;
}

int failType = -1;

template <int Index>
bool __cdecl RecType(void*, void*)
{
    g_rec.types[g_rec.typeCalls++] = Index;
    return Index != failType;
}

struct FakeKernel {
    char pad[0x7c];
    void* display;
} g_kernel;

struct Program {
    void* vtable;
    const int* vbtable;
    void* refVtable;
    int refs;
};
const int vbtable[] = {0, 4};
Program vertexProgram{nullptr, vbtable, nullptr, 1}, textureCombiner{nullptr, vbtable, nullptr, 1};
enum Failure { None, NoVertexManager, VertexError, NoCombinerManager, CombinerError };
Failure failure;

template <int Slot>
int* __cdecl CreateVertex(void*, int* result, void* kernel, void** out, unsigned type, bool shared,
                          const void* name, const void* file, const void* db, const void* defines)
{
    Check(kernel == &g_kernel && !*out && type == (Slot == 4 ? 2 : 0) && !shared && !db && !defines,
          "vertex manager arguments");
    const int i = g_rec.loadCalls++;
    g_rec.overload[i] = Slot;
    std::snprintf(g_rec.vp[i], sizeof g_rec.vp[i], "%s", Text(name));
    std::snprintf(g_rec.file[i], sizeof g_rec.file[i], "%s", Text(file));
    *result = failure == VertexError ? 5 : 0;
    if (!*result) {
        *out = &vertexProgram;
        ++vertexProgram.refs;
    }
    return result;
}

int* __cdecl CreateCombiner(void*, int* result, void* kernel, void** out, const void* name, const void* db)
{
    Check(kernel == &g_kernel && !*out && !db, "combiner manager arguments");
    const int i = g_rec.combinerCalls++;
    std::snprintf(g_rec.tc[i], sizeof g_rec.tc[i], "%s", Text(name));
    *result = failure == CombinerError ? 7 : 0;
    if (!*result) {
        *out = &textureCombiner;
        ++textureCombiner.refs;
    }
    return result;
}
void* __cdecl VertexManager(void*)
{
    static void* slots[] = {nullptr, nullptr, nullptr, reinterpret_cast<void*>(&CreateVertex<3>),
                            reinterpret_cast<void*>(&CreateVertex<4>)};
    static void** manager = slots;
    return failure == NoVertexManager ? nullptr : &manager;
}
void* __cdecl CombinerManager(void*)
{
    static void* slots[] = {nullptr, nullptr, reinterpret_cast<void*>(&CreateCombiner)};
    static void** manager = slots;
    return failure == NoCombinerManager ? nullptr : &manager;
}

void* initializedType;
void __cdecl InitVertex(void*, void* type, void* data, const char* text)
{
    Check(!initializedType && !data && !text, "InitializeVertexTypeForAPI arguments");
    initializedType = type;
}

struct FakePlugin {
    void** vtable;             // +0x00
    unsigned char pad04[0x1c]; // +0x04
    void* blendCache;          // +0x20
    void* chunkCache;          // +0x24
    void* lightRender0;        // +0x28
    void* lightRender1;        // +0x2c
    void* vertexType;          // +0x30
    unsigned char names[0x40]; // +0x34 .. +0x73
};
static_assert(offsetof(FakePlugin, lightRender0) == 0x28, "FakePlugin");
static_assert(offsetof(FakePlugin, names) == 0x34, "FakePlugin names");

void BuildPluginVtable(void** vtable, HMODULE module)
{
    std::memset(vtable, 0, 0x48);
    vtable[0x18 / 4] = reinterpret_cast<void*>(&RecRegister<0x18>);
    vtable[0x20 / 4] = reinterpret_cast<void*>(&RecRegister<0x20>);
    vtable[0x24 / 4] = reinterpret_cast<void*>(&RecRegister<0x24>);
    vtable[0x28 / 4] = reinterpret_cast<void*>(&RecType<0>);
    vtable[0x2c / 4] = reinterpret_cast<void*>(&RecType<1>);
    vtable[0x30 / 4] = reinterpret_cast<void*>(&RecType<2>);
    vtable[0x34 / 4] = reinterpret_cast<void*>(&RecType<3>);
    vtable[0x38 / 4] = reinterpret_cast<void*>(&RecType<4>);
    vtable[0x3c / 4] = reinterpret_cast<void*>(&RecType<5>);
    vtable[0x40 / 4] = Proc<void*>(module,
        "?LoadLightPrograms@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVMultiPassLightRender@2@PAVRenderKernel@2@PBD2@Z",
        "plugin");
}

const char* const programNames[15] = {"vp0", "vp1", "vp2", "vp3", "vp4", "tc5", "tc6", "tc7", "tc8", "tc9",
                                      "tc10", "tc11", "tc12", "tc13", "tc14"};

bool HasTable(const void* object, HMODULE module, const char* name)
{
    return *static_cast<void* const*>(object) == Proc<void*>(module, name, "vtable");
}

bool SameMultiPassRender(const void* a, const void* b)
{
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    const char* table = "??_7MultiPassLightRender@Jet@@6B@";
    if (!HasTable(a, ours, table) || !HasTable(b, orig, table)) return false;
    if (std::memcmp(x + 4, y + 4, 12) || std::memcmp(x + 0x14, y + 0x14, 8)) return false;
    const unsigned scissors = *reinterpret_cast<const unsigned*>(x + 0x14);
    if (scissors && std::memcmp(*reinterpret_cast<void* const*>(x + 0x1c),
                                *reinterpret_cast<void* const*>(y + 0x1c), scissors * 4)) return false;
    if (std::memcmp(x + 0x20, y + 0x20, 0x18) != 0) {
        std::printf("multi render counts ours:");
        for (int i = 0; i < 6; ++i) std::printf(" %u", *reinterpret_cast<const unsigned int*>(x + 0x20 + i * 4));
        std::printf(" orig:");
        for (int i = 0; i < 6; ++i) std::printf(" %u", *reinterpret_cast<const unsigned int*>(y + 0x20 + i * 4));
        std::printf("\n");
        return false;
    }
    const unsigned int passesA = *reinterpret_cast<const unsigned int*>(x + 0x08);
    const unsigned int passesB = *reinterpret_cast<const unsigned int*>(y + 0x08);
    if (passesA != passesB) {
        std::printf("passes ours %u orig %u\n", passesA, passesB);
        return false;
    }
    const unsigned char* pa = *reinterpret_cast<unsigned char* const*>(x + 0x10);
    const unsigned char* pb = *reinterpret_cast<unsigned char* const*>(y + 0x10);
    if (!pa || !pb) return pa == pb;
    for (unsigned int p = 0; p < passesA; ++p) {
        const unsigned char* ra = pa + p * 0x104;
        const unsigned char* rb = pb + p * 0x104;
        if (std::memcmp(ra + 0xfc, rb + 0xfc, 8)) return false;
        for (unsigned int list = 0; list < 21; ++list) {
            const unsigned int offset =
                list < 1 ? 0x00 : list < 11 ? 0x0c + (list - 1) * 0x0c : 0x84 + (list - 11) * 0x0c;
            const unsigned int countA = *reinterpret_cast<const unsigned int*>(ra + offset);
            const unsigned int countB = *reinterpret_cast<const unsigned int*>(rb + offset);
            if (std::memcmp(ra + offset + 4, rb + offset + 4, 4)) return false;
            if (countA != countB) {
                std::printf("property list %u count ours %u orig %u\n", list, countA, countB);
                return false;
            }
            if (!countA) continue;
            if (countA > 64) return false;
            const unsigned char* dataA = *reinterpret_cast<unsigned char* const*>(ra + offset + 8);
            const unsigned char* dataB = *reinterpret_cast<unsigned char* const*>(rb + offset + 8);
            if (std::memcmp(dataA, dataB, countA * 8) != 0) {
                const unsigned int* ia = reinterpret_cast<const unsigned int*>(dataA);
                const unsigned int* ib = reinterpret_cast<const unsigned int*>(dataB);
                std::printf("property list %u data ours %u,%u orig %u,%u\n", list, ia[0], ia[1], ib[0], ib[1]);
                return false;
            }
        }
    }
    return true;
}

// Compare an MPLightRender: six FastDynamicArray<MPLightRender*> heads, each element compared field by field.
bool SameLightRender(const void* a, const void* b)
{
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    const char* table = "??_7MPLightRender@MultiPassRenderState@Jet@@6B@";
    if (!HasTable(a, ours, table) || !HasTable(b, orig, table)) return false;
    if (std::memcmp(x + 4, y + 4, 4)) return false;
    for (unsigned int array = 0; array < 6; ++array) {
        const unsigned int offset = 0x08 + array * 0x0c;
        const unsigned int countA = *reinterpret_cast<const unsigned int*>(x + offset);
        const unsigned int countB = *reinterpret_cast<const unsigned int*>(y + offset);
        if (std::memcmp(x + offset + 4, y + offset + 4, 4)) return false;
        if (countA != countB) {
            std::printf("mlr array %u count ours %u orig %u\n", array, countA, countB);
            return false;
        }
        if (!countA) continue;
        void** const dataA =
            *reinterpret_cast<void***>(const_cast<unsigned char*>(x) + offset + 8);
        void** const dataB =
            *reinterpret_cast<void***>(const_cast<unsigned char*>(y) + offset + 8);
        for (unsigned int i = 0; i < countA; ++i)
            if (!SameMultiPassRender(dataA[i], dataB[i])) return false;
    }
    return true;
}

using InitFn = bool(__cdecl*)(void*, void*);
using TangentFn = void(__cdecl*)(void*, void*);

void TestTangent()
{
    const unsigned int vertexCount = 5;
    const unsigned int primitiveCount = 0;
    // Two triangles sharing an edge; vertex 3 duplicates vertex 0's position and normal.
    const Vec3 positions[5] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 0}, {1, 1, 0}};
    const Vec3 normals[5] = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
    const Vec2 uvs[5] = {{0, 0}, {1, 0}, {0, 1}, {0, 0}, {1, 1}};
    const unsigned short indices[6] = {0, 1, 2, 0, 2, 4};

    for (int round = 0; round < 3; ++round) {
        Vec3 tangentA[5], tangentB[5];
        std::memset(tangentA, round == 1 ? 0x11 : 0, sizeof tangentA);
        std::memcpy(tangentB, tangentA, sizeof tangentA);

        FakeChunk chunkA{}, chunkB{};
        void* vt[0x34] = {};
        vt[0xc4 / 4] = reinterpret_cast<void*>(&GetVector3Item);
        vt[0xbc / 4] = reinterpret_cast<void*>(&GetVector2Item);
        IndexBlock blockA{}, blockB{};
        blockA.refs = blockB.refs = 1;
        blockA.count = blockB.count = 6;
        blockA.itemSize = blockB.itemSize = 2;
        blockA.capacity = blockB.capacity = 16;
        std::memcpy(blockA.data, indices, sizeof indices);
        std::memcpy(blockB.data, indices, sizeof indices);

        FakeChunk* chunks[2] = {&chunkA, &chunkB};
        for (int ci = 0; ci < 2; ++ci) {
            FakeChunk* chunk = chunks[ci];
            chunk->vtable = vt;
            chunk->flags = 0;
            chunk->numPrimitives = primitiveCount;
            chunk->numIndices = 6;
            chunk->numVertices = vertexCount;
        }
        chunkA.indexBlock = reinterpret_cast<unsigned char*>(&blockA);
        chunkB.indexBlock = reinterpret_cast<unsigned char*>(&blockB);

        g_tangent = {sizeof(Vec3), tangentA};
        g_normal = {sizeof(Vec3), const_cast<Vec3*>(normals)};
        g_position = {sizeof(Vec3), const_cast<Vec3*>(positions)};
        g_uv = {sizeof(Vec2), const_cast<Vec2*>(uvs)};
        TangentFn local = Proc<TangentFn>(
            ours, "?CreateTangentVectors@MultiPassBumpChunkBase@Jet@@UAAXPAVGeometryChunk@2@@Z", "ours");
        local(nullptr, &chunkA);

        g_tangent = {sizeof(Vec3), tangentB};
        TangentFn original = Proc<TangentFn>(
            orig, "?CreateTangentVectors@MultiPassBumpChunkBase@Jet@@UAAXPAVGeometryChunk@2@@Z", "orig");
        original(nullptr, &chunkB);
        CheckFloats(reinterpret_cast<const float*>(tangentA), reinterpret_cast<const float*>(tangentB),
                    vertexCount * 3, "CreateTangentVectors");

        // The flags == 0 early exit must leave the tangent array untouched.
        std::memset(tangentA, 0x5a, sizeof tangentA);
        std::memcpy(tangentB, tangentA, sizeof tangentA);
        chunkA.flags = 0;
        chunkB.flags = 0;
        g_tangent = {sizeof(Vec3), tangentA};
        local(nullptr, &chunkA);
        g_tangent = {sizeof(Vec3), tangentB};
        original(nullptr, &chunkB);
        Check(std::memcmp(tangentA, tangentB, sizeof tangentA) == 0, "CreateTangentVectors zero flags");
    }
}

void TestLightInitializers()
{
    struct Variant {
        const char* name;
        const char* family;
    };
    static const Variant variants[] = {
        {"?InitializeAmbientLightRenders@MultiPassNoTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "notexture"},
        {"?InitializeAmbientLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z", "bump"},
        {"?InitializeAmbientLightRenders@MultiPassOneTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "onetexture"},
        {"?InitializeParallelLightRenders@MultiPassNoTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "notexture"},
        {"?InitializeParallelLightRenders@MultiPassBumpSpecMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z", "bumpspec"},
        {"?InitializeParallelLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z", "bump"},
        {"?InitializeParallelLightRenders@MultiPassOneTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "onetexture"},
        {"?InitializePointLightRenders@MultiPassNoTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "notexture"},
        {"?InitializePointLightRenders@MultiPassBumpSpecMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z", "bumpspec"},
        {"?InitializePointLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z", "bump"},
        {"?InitializePointLightRenders@MultiPassOneTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "onetexture"},
        {"?InitializeSpotLightRenders@MultiPassNoTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "notexture"},
        {"?InitializeSpotLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z", "bump"},
        {"?InitializeSpotLightRenders@MultiPassOneTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "onetexture"},
        {"?InitializeCubeMapLightRenders@MultiPassNoTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "notexture"},
        {"?InitializeCubeMapLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z", "bump"},
        {"?InitializeCubeMapLightRenders@MultiPassOneTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "onetexture"},
        {"?InitializeCubeSpotLightRenders@MultiPassNoTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "notexture"},
        {"?InitializeCubeSpotLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z", "bump"},
        {"?InitializeCubeSpotLightRenders@MultiPassOneTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z", "onetexture"},
    };

    HMODULE modules[] = {ours, orig};
    void* vtable[2][0x48 / 4];
    for (int i = 0; i < 2; ++i) BuildPluginVtable(vtable[i], modules[i]);
    using Ctor = void*(__thiscall*)(void*);
    using Dtor = void(__thiscall*)(void*);
    for (const Variant& variant : variants) {
        FakePlugin pluginA{}, pluginB{};
        FakePlugin* plugins[2] = {&pluginA, &pluginB};
        alignas(4) unsigned char storage[2][2][0x50];
        for (int pi = 0; pi < 2; ++pi) {
            FakePlugin* plugin = plugins[pi];
            plugin->vtable = vtable[pi];
            auto ctor = Proc<Ctor>(modules[pi], "??0MPLightRender@MultiPassRenderState@Jet@@QAE@XZ", variant.family);
            plugin->lightRender0 = ctor(storage[pi][0]);
            plugin->lightRender1 = ctor(storage[pi][1]);
            std::memcpy(plugin->names, programNames, sizeof programNames);
        }

        InitFn local = Proc<InitFn>(ours, variant.name, "ours");
        InitFn original = Proc<InitFn>(orig, variant.name, "orig");

        std::memset(&g_rec, 0, sizeof g_rec);
        Check(local(&pluginA, &g_kernel), "light init result");
        Recorder recordA = g_rec;
        std::memset(&g_rec, 0, sizeof g_rec);
        Check(original(&pluginB, &g_kernel), "light init original result");
        Recorder recordB = g_rec;

        Check(recordA.loadCalls == 2 && recordA.loadCalls == recordB.loadCalls, "light init load calls");
        Check(recordA.combinerCalls == 2 && recordA.combinerCalls == recordB.combinerCalls, "light init combiners");
        CheckBytes(recordA.file, recordB.file, sizeof recordA.file, "light init program files");
        CheckBytes(recordA.overload, recordB.overload, sizeof recordA.overload, "light init overloads");
        if (std::memcmp(recordA.vp, recordB.vp, sizeof recordA.vp) != 0) {
            for (int i = 0; i < recordA.loadCalls && i < 8; ++i)
                std::printf("  vp[%d] ours '%s' orig '%s'\n", i, recordA.vp[i], recordB.vp[i]);
        }
        if (std::memcmp(recordA.tc, recordB.tc, sizeof recordA.tc) != 0) {
            for (int i = 0; i < recordA.loadCalls && i < 8; ++i)
                std::printf("  tc[%d] ours '%s' orig '%s'\n", i, recordA.tc[i], recordB.tc[i]);
        }
        Check(std::memcmp(recordA.vp, recordB.vp, sizeof recordA.vp) == 0, "light init vp names");
        Check(std::memcmp(recordA.tc, recordB.tc, sizeof recordA.tc) == 0, "light init tc names");
        Check(SameLightRender(pluginA.lightRender0, pluginB.lightRender0), variant.name);
        Check(SameLightRender(pluginA.lightRender1, pluginB.lightRender1), variant.name);
        for (int i = 0; i < 2; ++i) {
            auto dtor = Proc<Dtor>(modules[i], "??1MPLightRender@MultiPassRenderState@Jet@@MAE@XZ", variant.family);
            dtor(plugins[i]->lightRender0);
            dtor(plugins[i]->lightRender1);
        }
        Check(vertexProgram.refs == 1 && textureCombiner.refs == 1, "light init program lifetime");
    }
}

void TestTexturedPluginDispatch()
{
    using Create = void*(__cdecl*)(void*, void*, void*);
    using Delete = void*(__thiscall*)(void*, unsigned);
    auto shutdown = Proc<void(__cdecl*)()>(renderSystem, "?Shutdown@VertexType@Jet@@SAXXZ", "render system");
    const char* families[] = {"OneTexture", "Bump", "Bump2", "BumpSpec", "BumpSpec2"};
    HMODULE modules[] = {ours, orig};
    for (const char* family : families) {
        const bool one = std::strcmp(family, "OneTexture") == 0;
        const unsigned registerSlot = one ? 8 : 9;
        char ctor[96];
        std::snprintf(ctor, sizeof ctor, "??0MultiPass%sMaterialPlugin@Jet@@QAE@XZ", family);
        FakePlugin plugins[2]{};
        Recorder records[2]{};
        for (int i = 0; i < 2; ++i) {
            auto& plugin = plugins[i];
            Proc<void*(__thiscall*)(void*)>(modules[i], ctor, family)(&plugin);
            // Keep the constructor's dispatch chain except for global program registration.
            void** live = plugin.vtable;
            void* slots[17];
            std::memcpy(slots, live, (one ? 9 : 17) * sizeof(void*));
            slots[registerSlot] = one ? reinterpret_cast<void*>(&RecRegister<0x20>)
                                      : reinterpret_cast<void*>(&RecRegister<0x24>);
            plugin.vtable = slots;

            // Bypass cache creation; a failed first program must stop the factory before allocation.
            plugin.blendCache = plugin.chunkCache = &g_kernel;
            initializedType = nullptr;
            failure = VertexError;
            g_rec = {};
            Check(!reinterpret_cast<Create>(slots[5])(&plugin, nullptr, &g_kernel), family);
            Check(initializedType && initializedType == plugin.vertexType && g_rec.registrations == 1 &&
                  g_rec.registerSlot == registerSlot * 4 && g_rec.loadCalls == 1 && !g_rec.combinerCalls &&
                  !plugin.lightRender0 && !plugin.lightRender1, "factory stops at first failed light");
            plugin.blendCache = plugin.chunkCache = nullptr;
            shutdown();

            failure = None;
            g_rec = {};
            const auto init = reinterpret_cast<InitFn>(slots[one ? 6 : 7]);
            Check(init(&plugin, &g_kernel), family);
            Check(g_rec.registrations == 1 && g_rec.loadCalls == 12 && g_rec.combinerCalls == 12,
                  "two intensity variants for all six lights");
            records[i] = g_rec;
            plugin.vtable = live;
        }
        CheckBytes(records, records + 1, sizeof g_rec, family);
        Check(SameLightRender(plugins[0].lightRender0, plugins[1].lightRender0), family);
        Check(SameLightRender(plugins[0].lightRender1, plugins[1].lightRender1), family);
        for (auto& plugin : plugins)
            Check(reinterpret_cast<Delete>(plugin.vtable[2])(&plugin, 0) == &plugin, "plugin destructor");
        Check(vertexProgram.refs == 1 && textureCombiner.refs == 1, "plugin releases all passes");
    }
}

void TestLightRenders()
{
    const char* names[] = {
        "?InitializeLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z",
        "?InitializeLightRenders@MultiPassNoTextureMaterialPlugin@Jet@@IBA_NPAVRenderKernel@2@@Z",
        "?InitializeLightRenders@MultiPassOneTextureMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z"};
    HMODULE modules[] = {ours, orig};
    for (const char* name : names) {
        FakePlugin plugins[2]{};
        Recorder records[2]{};
        void* vtable[2][0x48 / 4];
        for (int i = 0; i < 2; ++i) {
            BuildPluginVtable(vtable[i], modules[i]);
            plugins[i].vtable = vtable[i];
            std::memcpy(plugins[i].names, programNames, sizeof programNames);
            auto init = Proc<InitFn>(modules[i], name, "plugin");
            g_rec = {};
            Check(init(&plugins[i], &g_kernel), name);
            records[i] = g_rec;
            Check(init(&plugins[i], nullptr), "cached light renders");
            CheckBytes(&records[i], &g_rec, sizeof g_rec, "no reinitialization of cached lights");
        }
        CheckBytes(records, records + 1, sizeof g_rec, name);
        Check(SameLightRender(plugins[0].lightRender0, plugins[1].lightRender0), "InitializeLightRenders first");
        Check(SameLightRender(plugins[0].lightRender1, plugins[1].lightRender1), "InitializeLightRenders second");
        for (auto& plugin : plugins) {
            release(plugin.lightRender0);
            release(plugin.lightRender1);
            plugin.lightRender0 = plugin.lightRender1 = nullptr;
        }
        failure = CombinerError;
        failType = 2;
        for (int i = 0; i < 2; ++i) {
            g_rec = {};
            Check(!Proc<InitFn>(modules[i], name, "plugin")(&plugins[i], &g_kernel), "failed light render");
            Check(!plugins[i].lightRender0 && !plugins[i].lightRender1, "failed light render cleanup");
            records[i] = g_rec;
        }
        CheckBytes(records, records + 1, sizeof g_rec, "light render stops on failure");
        failure = None;
        failType = -1;
    }
}

void TestLoadPrograms()
{
    static const char* names[] = {
        "?LoadLightPrograms@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVMultiPassLightRender@2@PAVRenderKernel@2@PBD2@Z",
        "?LoadLightPrograms@MultiPassNoTextureMaterialPlugin@Jet@@IBA_NPAVMultiPassLightRender@2@PAVRenderKernel@2@PBD2@Z",
        "?LoadLightPrograms@MultiPassOneTextureMaterialPlugin@Jet@@IBA_NPAVMultiPassLightRender@2@PAVRenderKernel@2@PBD2@Z",
    };
    using Fn = bool(__cdecl*)(void*, void*, void*, const char*, const char*);
    using Ctor = void*(__thiscall*)(void*, unsigned, unsigned, unsigned, unsigned, unsigned);
    using Dtor = void(__thiscall*)(void*);
    HMODULE modules[] = {ours, orig};
    struct Case { const char* vp; const char* tc; void* kernel; Failure error; };
    FakeKernel noDisplay{};
    const Case cases[] = {{nullptr, nullptr, nullptr}, {"vp", nullptr, nullptr}, {nullptr, "tc", &noDisplay},
                          {"vp", nullptr, &g_kernel}, {nullptr, "tc", &g_kernel}, {"vp", "tc", &g_kernel},
                          {"vp", "tc", &g_kernel, NoVertexManager}, {"vp", "tc", &g_kernel, VertexError},
                          {"vp", "tc", &g_kernel, NoCombinerManager}, {"vp", "tc", &g_kernel, CombinerError}};
    for (const char* name : names) {
        for (const auto& test : cases) {
            failure = test.error;
            alignas(4) unsigned char renders[2][0x38];
            Recorder records[2]{};
            int refs[2][2];
            bool results[2];
            for (int i = 0; i < 2; ++i) {
                Proc<Ctor>(modules[i], "??0MultiPassLightRender@Jet@@QAE@IIIII@Z", "plugin")(renders[i], 1, 0, 0, 0, 0);
                g_rec = {};
                const int v = vertexProgram.refs, t = textureCombiner.refs;
                results[i] = Proc<Fn>(modules[i], name, "plugin")(nullptr, renders[i], test.kernel, test.vp, test.tc);
                refs[i][0] = vertexProgram.refs - v;
                refs[i][1] = textureCombiner.refs - t;
                records[i] = g_rec;
            }
            Check(results[0] == results[1], name);
            CheckBytes(refs, refs + 1, sizeof refs[0], "LoadLightPrograms references");
            CheckBytes(records, records + 1, sizeof g_rec, "LoadLightPrograms manager calls");
            Check(SameMultiPassRender(renders[0], renders[1]), "LoadLightPrograms pass");
            for (int i = 0; i < 2; ++i)
                Proc<Dtor>(modules[i], "??1MultiPassLightRender@Jet@@UAE@XZ", "plugin")(renders[i]);
        }
    }
    failure = None;
}

void TestFixedVertexType()
{
    const char* names[] = {
        "?InitializeFixedVertexType@MultiPassBumpMaterialPlugin@Jet@@MBAXPAVRenderKernel@2@@Z",
        "?InitializeFixedVertexType@MultiPassBump2MaterialPlugin@Jet@@MBAXPAVRenderKernel@2@@Z",
        "?InitializeFixedVertexType@MultiPassBumpSpec2MaterialPlugin@Jet@@MBAXPAVRenderKernel@2@@Z",
        "?InitializeFixedVertexType@MultiPassOneTextureMaterialPlugin@Jet@@MBAXPAVRenderKernel@2@@Z"};
    using Init = void(__cdecl*)(void*, void*);
    auto shutdown = Proc<void(__cdecl*)()>(renderSystem, "?Shutdown@VertexType@Jet@@SAXXZ", "render system");
    HMODULE modules[] = {ours, orig};
    for (const char* name : names) {
        unsigned char* types[2];
        for (int i = 0; i < 2; ++i) {
            FakePlugin plugin{}, other{};
            auto init = Proc<Init>(modules[i], name, "plugin");
            initializedType = nullptr;
            init(&plugin, &g_kernel);
            types[i] = static_cast<unsigned char*>(plugin.vertexType);
            Check(types[i] && types[i] == initializedType, "vertex type API registration");
            const int refs = *reinterpret_cast<int*>(types[i] + 4);
            init(&plugin, nullptr);
            Check(types[i] == plugin.vertexType && refs == *reinterpret_cast<int*>(types[i] + 4), "fixed type cached");
            init(&other, nullptr);
            Check(types[i] == other.vertexType && refs + 1 == *reinterpret_cast<int*>(types[i] + 4), "fixed type lookup");
            release(other.vertexType);
            shutdown();
        }
        CheckBytes(types[0] + 4, types[1] + 4, 12, "fixed type refs, ID and stream count");
        CheckBytes(types[0] + 0x14, types[1] + 0x14, 16, "fixed type API fields and registered name");
        auto* a = *reinterpret_cast<unsigned char**>(types[0] + 0x10);
        auto* b = *reinterpret_cast<unsigned char**>(types[1] + 0x10);
        CheckBytes(a, b, 12, "fixed stream stride, capacity and count");
        const unsigned n = *reinterpret_cast<unsigned*>(b + 8);
        if (*reinterpret_cast<unsigned*>(a + 8) == n) {
            for (unsigned j = 0; j < n; ++j)
                CheckBytes(*reinterpret_cast<unsigned char**>(a + 12) + j * 32,
                           *reinterpret_cast<unsigned char**>(b + 12) + j * 32, 29, name);
        }
        release(types[0]);
        release(types[1]);
    }
}

void TestScissorEarlyOut()
{
    unsigned char stateA[0x120], stateB[0x120];
    std::memset(stateA, 0, sizeof stateA);
    std::memset(stateB, 0, sizeof stateB);
    void* view = std::calloc(1, 0x80);
    *reinterpret_cast<int*>(static_cast<unsigned char*>(view) + 0x60) = 2;
    *reinterpret_cast<void**>(stateA + 0x08) = view;
    *reinterpret_cast<void**>(stateB + 0x08) = view;
    unsigned int indices = 0;
    using Fn = void(__cdecl*)(void*, const void*, const void*);
    Fn local = Proc<Fn>(ours, "?SetScissor@MultiPassRenderState@Jet@@QBAXPBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@ABV?$Array@I$00@2@@Z", "ours");
    Fn original = Proc<Fn>(orig, "?SetScissor@MultiPassRenderState@Jet@@QBAXPBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@ABV?$Array@I$00@2@@Z", "orig");
    local(stateA, nullptr, &indices);
    original(stateB, nullptr, &indices);
    CheckBytes(stateA, stateB, sizeof stateA, "SetScissor early exit");
    std::free(view);
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::printf("usage: %s <fixture dir> [rounds]\n", argv[0]);
        return 2;
    }
    AddVectoredExceptionHandler(1, &VectoredHandler);
    SetCurrentDirectoryA(argv[1]);

    renderSystem = LoadLibraryA("RenderSystem_7c.dll");
    orig = LoadLibraryA("Render3DCore_7c_orig.dll");
    ours = LoadLibraryA("Render3DCore_7c.dll");
    HMODULE kernelStandard = GetModuleHandleA("KernelStandard_7c.dll");
    if (!orig || !ours || !renderSystem || !kernelStandard || !GetModuleHandleA("Kernel_7c.dll")) {
        std::printf("cannot load the fixture modules\n");
        return 2;
    }
    release = Proc<decltype(release)>(kernelStandard,
                                     "?ReleaseReference@ReferenceCount@Jet@@QBE_NXZ", "KernelStandard");
    void* slots[0x144 / 4]{};
    slots[0x38 / 4] = reinterpret_cast<void*>(&InitVertex);
    slots[0x138 / 4] = reinterpret_cast<void*>(&CombinerManager);
    slots[0x140 / 4] = reinterpret_cast<void*>(&VertexManager);
    void** display = slots;
    g_kernel.display = &display;

    TestTangent();
    TestLightInitializers();
    TestTexturedPluginDispatch();
    TestLightRenders();
    TestLoadPrograms();
    TestFixedVertexType();
    TestScissorEarlyOut();

    std::printf("%llu checks, %llu mismatches\n", checks, bad);
    return bad ? 1 : 0;
}
