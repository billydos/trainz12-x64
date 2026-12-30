#include "../graphics/Render3DFoundation_7c/InfluenceBone.h"
#include "../graphics/Render3DCore_7c/SimpleRemain.h"

#include <windows.h>

#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <random>
#include <string>
#include <vector>

namespace {

using namespace Jet;
using ChunkData = InfluenceBone::ChunkData;
using Constructor = void*(__thiscall*)(void*);
using Destructor = void(__thiscall*)(void*);
using SetString = void(__cdecl*)(void*, const PString&);
using GetString = const PString&(__cdecl*)(const void*);
using SetMatrix = void(__cdecl*)(void*, const Matrix4&);
using SetVector = void(__cdecl*)(void*, const Vector3&);
using Skin = void(__cdecl*)(void*, unsigned, const Transformation&, unsigned, GeometryChunk**);

static_assert(sizeof(void*) == 4);
unsigned checks;

void Check(bool ok, const char* label)
{
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s (check %u)\n", label, checks);
        std::exit(1);
    }
}

template <class Function>
Function Proc(HMODULE module, const char* name)
{
    FARPROC address = GetProcAddress(module, name);
    Check(address != nullptr, name);
    return reinterpret_cast<Function>(address);
}

void CheckSlot(void* object, HMODULE module, const char* table, unsigned slot, const char* method)
{
    auto* slots = *static_cast<FARPROC**>(object);
    Check(slots == Proc<FARPROC*>(module, table), table);
    Check(slots[slot] == Proc<FARPROC>(module, method), method);
}

struct Api {
    HMODULE module;
    HMODULE original;

    template <class Function>
    Function Resolve(const char* name) const
    {
        auto function = Proc<Function>(module, name);
        if (original) Check(function != Proc<Function>(original, name), name);
        return function;
    }

    Constructor construct = Resolve<Constructor>("??0InfluenceBone@Jet@@QAE@XZ");
    void*(__thiscall* copy)(void*, const void*) = Resolve<decltype(copy)>("??0InfluenceBone@Jet@@QAE@ABV01@@Z");
    Destructor destroy = Resolve<Destructor>("??1InfluenceBone@Jet@@QAE@XZ");
    void*(__cdecl* assign)(void*, const void*) = Resolve<decltype(assign)>("??4InfluenceBone@Jet@@QAAAAV01@ABV01@@Z");
    SetString setName = Resolve<SetString>("?SetName@InfluenceBone@Jet@@QAAXABVPString@2@@Z");
    SetString setParent = Resolve<SetString>("?SetParentName@InfluenceBone@Jet@@QAAXABVPString@2@@Z");
    GetString name = Resolve<GetString>("?GetName@InfluenceBone@Jet@@QBAABVPString@2@XZ");
    GetString parent = Resolve<GetString>("?GetParentName@InfluenceBone@Jet@@QBAABVPString@2@XZ");
    SetVector setPosition = Resolve<SetVector>("?SetPosition@InfluenceBone@Jet@@QAAXABVVector3@2@@Z");
    void(__cdecl* setOrientation)(void*, const Quaternion&) =
        Resolve<decltype(setOrientation)>("?SetOrientation@InfluenceBone@Jet@@QAAXABVQuaternion@2@@Z");
    const Vector3&(__cdecl* position)(const void*) =
        Resolve<decltype(position)>("?GetPosition@InfluenceBone@Jet@@QBAABVVector3@2@XZ");
    const Quaternion&(__cdecl* orientation)(const void*) =
        Resolve<decltype(orientation)>("?GetOrientation@InfluenceBone@Jet@@QBAABVQuaternion@2@XZ");
    const Matrix4*(__cdecl* transform)(const void*) =
        Resolve<decltype(transform)>("?GetTransform@InfluenceBone@Jet@@QBAPBVMatrix4@2@XZ");
    void(__cdecl* add)(void*, void*) = Resolve<decltype(add)>("?Add@InfluenceBone@Jet@@QAAXPAV12@@Z");
    void(__cdecl* attach)(void*, void*) = Resolve<decltype(attach)>("?AttachTo@InfluenceBone@Jet@@QAAXPAVParticle@2@@Z");
    void(__cdecl* create)(void*, unsigned) = Resolve<decltype(create)>("?CreateChunkArrays@InfluenceBone@Jet@@IAAXI@Z");
    unsigned(__cdecl* count)(const void*) = Resolve<decltype(count)>("?GetNumChunkArrays@InfluenceBone@Jet@@QBAIXZ");
    ChunkData*(__cdecl* data)(void*) =
        Resolve<decltype(data)>("?GetChunkDataArray@InfluenceBone@Jet@@QAAPAUChunkData@12@XZ");
    const ChunkData*(__cdecl* constData)(const void*) =
        Resolve<decltype(constData)>("?GetChunkDataArray@InfluenceBone@Jet@@QBAPBUChunkData@12@XZ");
    SetMatrix initial = Resolve<SetMatrix>("?SetInitial@InfluenceBone@Jet@@QAAXABVMatrix4@2@@Z");
    SetMatrix update = Resolve<SetMatrix>("?Update@InfluenceBone@Jet@@QAAXABVMatrix4@2@@Z");
    Skin skin = Resolve<Skin>("?Update@InfluenceBone@Jet@@QAAXIABVTransformation@2@IPAV?$AutoReference@VGeometryChunk@Jet@@@2@@Z");
};

struct Trace {
    std::vector<unsigned char> bytes;
    size_t cursor = 0;
    bool comparing = false;

    void Record(const char* label, const void* data, size_t size)
    {
        const auto* begin = static_cast<const unsigned char*>(data);
        if (!comparing) {
            bytes.insert(bytes.end(), begin, begin + size);
            return;
        }
        Check(cursor + size <= bytes.size(), label);
        if (std::memcmp(bytes.data() + cursor, data, size)) {
            size_t offset = 0;
            while (bytes[cursor + offset] == begin[offset]) ++offset;
            std::fprintf(stderr, "%s +0x%zx: original %02x local %02x\n", label, offset,
                         bytes[cursor + offset], begin[offset]);
            Check(false, label);
        }
        cursor += size;
    }
};

struct Bone {
    const Api& api;
    alignas(InfluenceBone) unsigned char bytes[sizeof(InfluenceBone)];
    unsigned guard = 0xabcdef01;

    explicit Bone(const Api& functions) : api(functions)
    {
        std::memset(bytes, 0xa5, sizeof bytes);
        Check(api.construct(bytes) == bytes, "constructor result");
    }

    Bone(const Bone& source) : api(source.api)
    {
        Check(!api.constData(source.bytes), "copy must not alias an owned array");
        Check(api.copy(bytes, source.bytes) == bytes, "copy result");
    }

    ~Bone()
    {
        Check(guard == 0xabcdef01, "bone boundary");
        api.destroy(bytes);
        Check(guard == 0xabcdef01, "destructor boundary");
    }
};

void CheckArrays(const Api& api, void* bone, unsigned count)
{
    Check(api.count(bone) == count, "array count");
    auto* data = api.data(bone);
    Check(data == api.constData(bone) && (data != nullptr) == (count != 0), "array accessors");
    if (count) Check(reinterpret_cast<unsigned*>(data)[-1] == count, "array cookie");
    for (unsigned index = 0; index < count; ++index)
        Check(!data[index].hardware && !data[index].count && !data[index].chunks, "empty chunk");
}

void CheckHierarchy(const Api& api, const PString& name, const PString& parent, Trace& trace, int rounds)
{
    Bone root(api), child(api), last(api);
    trace.Record("constructor", root.bytes, sizeof root.bytes);
    CheckArrays(api, root.bytes, 0);
    Check(static_cast<const void*>(&api.name(root.bytes)) == root.bytes, "name address");
    Check(static_cast<const void*>(&api.parent(root.bytes)) == root.bytes + 4, "parent address");
    Check(static_cast<const void*>(api.transform(root.bytes)) == root.bytes + 8, "transform address");
    Check(static_cast<const void*>(&api.orientation(root.bytes)) == root.bytes + 0x94, "orientation address");
    Check(static_cast<const void*>(&api.position(root.bytes)) == root.bytes + 0xa4, "position address");
    api.setName(root.bytes, parent);
    api.setName(root.bytes, name);
    api.setParent(root.bytes, parent);
    Check(api.name(root.bytes) == name && api.parent(root.bytes) == parent, "interned names");
    const float signaling = std::bit_cast<float>(0xff801234u);
    api.setOrientation(root.bytes, {signaling, -0.0f, 0.125f, -0.25f});
    api.setPosition(root.bytes, {-0.0f, signaling, 15.0f});
    trace.Record("setters", root.bytes, sizeof root.bytes);
    for (unsigned count : {3u, 1u, 0u}) {
        api.create(root.bytes, count);
        CheckArrays(api, root.bytes, count);
    }
    api.setPosition(child.bytes, {1.25f, -2.0f, 0.3f});
    api.setOrientation(child.bytes, {0.5f, -0.25f, 0.75f, 0.125f});
    api.setPosition(last.bytes, {-3.5f, 0.125f, -0.5f});
    api.setOrientation(last.bytes, {0, 0, 0, 1});
    for (int index = 0; index < 13; ++index) api.add(root.bytes, child.bytes);
    api.add(root.bytes, last.bytes);
    Bone copy(root);
    Check(api.name(copy.bytes) == name && api.parent(copy.bytes) == parent, "copy names");
    trace.Record("copy", copy.bytes, 0xb0);
    Check(std::memcmp(copy.bytes + 0xb0, root.bytes + 0xb0, sizeof(void*)) != 0, "independent child list");
    std::mt19937 random(0xb061388);
    std::uniform_real_distribution<float> next(-1.5f, 1.5f);
    for (int round = 0; round < rounds; ++round) {
        Matrix4 matrix;
        for (float& entry : matrix.m) entry = next(random);
        api.setOrientation(copy.bytes, {next(random), next(random), next(random), next(random)});
        api.setPosition(copy.bytes, {next(random), next(random), next(random)});
        api.initial(copy.bytes, matrix);
        trace.Record("initial", api.transform(copy.bytes), sizeof(Matrix4));
        trace.Record("child initial", api.transform(child.bytes), sizeof(Matrix4));
        trace.Record("second chunk initial", api.transform(last.bytes), sizeof(Matrix4));
        api.update(copy.bytes, *api.transform(copy.bytes));
        trace.Record("aliased update", api.transform(copy.bytes), sizeof(Matrix4));
        trace.Record("child update", api.transform(child.bytes), sizeof(Matrix4));
        trace.Record("second chunk update", api.transform(last.bytes), sizeof(Matrix4));
    }
}

void CheckSkin(const Api& api, HMODULE original, HMODULE core, HMODULE render, void* particle,
               const PString& name, Trace& trace)
{
    alignas(4) unsigned char mesh[0x20];
    Proc<Constructor>(original, "??0InfluenceMesh@Jet@@QAE@XZ")(mesh);
    Proc<void(__cdecl*)(void*, unsigned, unsigned)>(original,
        "?CreateInfluenceBoneArray@InfluenceMesh@Jet@@QAAXII@Z")(mesh, 1, 2);
    void* source = Proc<void*(__cdecl*)(void*)>(original,
        "?GetInfluenceBoneArray@InfluenceMesh@Jet@@QAAPAVInfluenceBone@2@XZ")(mesh);
    Check(source != nullptr, "mesh bone");
    CheckArrays(api, source, 2);
    api.setPosition(source, {1.25f, 0.0f, -3.25f});
    api.setOrientation(source, {0.3f, -0.4f, 0.1f, 0.8f});

    using Vertex = InfluenceChunk::Vertex;
    using Block = AutoReferenceArray<Vertex>::Block;
    const Vertex weights[] = {{2, 0.3f, {2, -1, 3}}, {0, 0.7f, {1, 0, -4}},
                              {2, -0.25f, {0, 1, 2}}, {4, 1.0f, {3, 5, 6}}};
    HMODULE kernel = GetModuleHandleA("KernelStandard_7c.dll");
    Check(kernel != nullptr, "fixture allocator");
    auto allocate = Proc<void*(__cdecl*)(unsigned)>(kernel, "?New@Alloc@Jet@@SAPAXI@Z");
    auto release = Proc<void(__cdecl*)(void*)>(kernel, "?Delete@Alloc@Jet@@SAXPAX@Z");
    void* storage = allocate(offsetof(Block, data) + sizeof weights);
    Check(storage != nullptr, "weight allocation");
    auto* block = ::new (storage) Block;
    block->refs = 1;
    block->count = 4;
    std::memcpy(static_cast<unsigned char*>(storage) + offsetof(Block, data), weights, sizeof weights);
    const uintptr_t input[] = {1, reinterpret_cast<uintptr_t>(block)};
    auto addChunk = Proc<bool(__thiscall*)(void*, unsigned, unsigned, const void*)>(original,
        "?AddInfluenceChunk@InfluenceMesh@Jet@@QAE_NIIPBUInfluenceChunk@2@@Z");
    Check(addChunk(mesh, 0, 1, input) && block->refs == 2, "original weight reference");

    Bone root(api), child(api);
    api.add(root.bytes, child.bytes);
    api.create(root.bytes, 3);
    for (void* target : {root.bytes, child.bytes}) {
        Check(api.assign(target, source) == target, "assignment result");
        auto* arrays = api.data(target);
        Check(api.count(target) == 2 && arrays && arrays != api.data(source), "assigned arrays");
        Check(reinterpret_cast<unsigned*>(arrays)[-1] == 2, "assigned array cookie");
        Check(arrays[1].count == 1 && arrays[1].chunks && arrays[1].chunks != api.data(source)[1].chunks,
              "assigned chunks");
        Check(reinterpret_cast<unsigned*>(arrays[1].chunks)[-1] == 1, "assigned chunk cookie");
        Check(arrays[1].chunks->chunkIndex == 1 && arrays[1].chunks->vertices.block == block,
              "shared weights");
    }
    Check(block->refs == 4, "assigned weight references");
    Proc<Destructor>(original, "??1InfluenceMesh@Jet@@UAE@XZ")(mesh);
    Check(block->refs == 3, "mesh release");
    {
        Bone owned(api);
        Check(api.assign(owned.bytes, child.bytes) == owned.bytes && block->refs == 4, "local array assignment");
        Check(api.data(owned.bytes) != api.data(child.bytes), "independent owned array");
    }
    Check(block->refs == 3, "destructor release");

    alignas(VertexType) unsigned char type[sizeof(VertexType)];
    Proc<void(__thiscall*)(void*, int)>(render, "??0VertexType@Jet@@QAE@W4VertexTypeID@1@@Z")(type, 3);
    Proc<void(__cdecl*)(void*, unsigned)>(render, "?CreateStreams@VertexType@Jet@@QAAXI@Z")(type, 1);
    Proc<void(__cdecl*)(void*, unsigned, unsigned)>(render, "?CreateItems@VertexType@Jet@@QAAXII@Z")(type, 0, 1);
    using AddItem = void(__cdecl*)(void*, unsigned, int, int, int, int, const PString&, int, int);
    Proc<AddItem>(render, "?AddItem@VertexType@Jet@@QAAXIW4VertexItemType@2@HW4DVertexItemDataType@2@"
                          "W4VertexItemSemanticType@2@ABVPString@2@HW4BoolEnum@12@@Z")(type, 0, 1, 3, 7, 2, name, 4, 0);
    alignas(GenericGeometryChunkSingleStream) unsigned char buffer[sizeof(GenericGeometryChunkSingleStream)];
    using MakeChunk = GeometryChunk*(__thiscall*)(void*, void*, unsigned, unsigned, unsigned, unsigned, unsigned);
    auto* chunk = Proc<MakeChunk>(render, "??0GenericGeometryChunkSingleStream@Jet@@QAE@PAVVertexType@1@IIIII@Z")(
        buffer, type, 4, 0, 0, 0, 4);
    Check(static_cast<void*>(chunk) == buffer, "geometry constructor");
    const char* table = "??_7GenericGeometryChunkSingleStream@Jet@@6B@";
    CheckSlot(chunk, render, table, 13, "?GetVertexArray@GenericGeometryChunkSingleStream@Jet@@UAAPAXHH@Z");
    CheckSlot(chunk, render, table, 49, "?GetVector3Array@GenericGeometryChunkSingleStream@Jet@@UAA?AV?$VertexItemPtr@"
                                       "VVector3@Jet@@V?$VertexItemPtr@$$CBVVector3@Jet@@VVIPConstHelper@2@@2@@2@W4VertexItemType@2@H@Z");
    auto* vertices = static_cast<unsigned char*>(chunk->GetVertexArray(0, 0));
    const auto positions = chunk->GetVector3Array(VIT_POSITION, 0);
    Check(vertices && positions.stride == 16 && static_cast<void*>(positions.data) == vertices + 4, "position view");
    GeometryChunk* chunks[] = {chunk, chunk};
    alignas(Transformation) unsigned char frame[sizeof(Transformation)];
    const Matrix3 basis = {{0.5f, 0.125f, 0, -0.5f, 1, 0.7f, 1, 0.25f, 1}};
    using MakeFrame = Transformation*(__thiscall*)(void*, const Matrix3&, const Vector3&);
    auto* transform = Proc<MakeFrame>(core, "??0Transformation@Jet@@QAE@ABVMatrix3@1@ABVVector3@1@@Z")(
        frame, basis, {1.2f, -2.5f, 0.7f});
    const float seed[16] = {35, 1, 2, -1, 37, 0, 0, 0, 39, -4, 0.1f, 0, 41, 5, 6, 7};
    std::memcpy(vertices, seed, sizeof seed);
    api.skin(root.bytes, 0, *transform, 2, chunks);
    Check(!std::memcmp(vertices, seed, sizeof seed), "empty array");
    api.skin(root.bytes, 1, *transform, 2, chunks);
    Check(std::memcmp(vertices, seed, sizeof seed) != 0, "software update wrote positions");
    trace.Record("weighted positions", vertices, sizeof seed);
    api.setName(root.bytes, name);
    api.attach(root.bytes, particle);
    api.skin(root.bytes, 1, *transform, 2, chunks);
    trace.Record("scaled positions", vertices, sizeof seed);
    Proc<Destructor>(render, "??1GenericGeometryChunkSingleStream@Jet@@MAE@XZ")(chunk);
    Proc<Destructor>(render, "??1VertexType@Jet@@MAE@XZ")(type);
    api.create(root.bytes, 0);
    Check(block->refs == 2, "root release");
    api.create(child.bytes, 0);
    Check(block->refs == 1, "child release");
    release(block);
}

void Run(const Api& api, HMODULE original, HMODULE core, HMODULE render, Trace& trace, int rounds)
{
    auto itemName = Proc<const PString&(__cdecl*)(int)>(render,
        "?GetDefaultVertexItemName@VertexType@Jet@@SAABVPString@2@W4VertexItemType@2@@Z");
    const PString& name = itemName(1);
    const PString& parent = itemName(0);
    Check(name.node && parent.node && name != parent, "fixture names");
    const int nameRefs = name.node->refs;
    const int parentRefs = parent.node->refs;
    CheckHierarchy(api, name, parent, trace, rounds);
    Check(name.node->refs == nameRefs && parent.node->refs == parentRefs, "hierarchy string references");

    alignas(Particle) unsigned char root[sizeof(Particle)], particle[0x19c];
    Proc<Constructor>(core, "??0Particle@Jet@@QAE@XZ")(root);
    Proc<Constructor>(original, "??0ParticleBone@Jet@@QAE@XZ")(particle);
    CheckSlot(root, core, "??_7Particle@Jet@@6B@", 7, "?GetID@Particle@Jet@@UBAHXZ");
    CheckSlot(root, core, "??_7Particle@Jet@@6B@", 18, "?Add@Particle@Jet@@UAAXPAV12@@Z");
    CheckSlot(root, core, "??_7Particle@Jet@@6B@", 24, "?Remove@Particle@Jet@@UAA_NPAV12@@Z");
    CheckSlot(particle, original, "??_7ParticleBone@Jet@@6B@", 7, "?GetID@ParticleBone@Jet@@UBAHXZ");
    Proc<SetString>(core, "?SetName@Particle@Jet@@UAAXABVPString@2@@Z")(particle, name);
    Proc<void(__cdecl*)(void*, void*)>(core, "?Add@Particle@Jet@@UAAXPAV12@@Z")(root, particle);
    auto setFrame = Proc<void(__cdecl*)(void*, const Vector3&, const Quaternion&)>(core,
        "?SetReferenceFrame@Particle@Jet@@UAAXABVVector3@2@ABVQuaternion@2@@Z");
    {
        Bone attached(api), child(api);
        api.setName(attached.bytes, name);
        api.attach(attached.bytes, root);
        api.attach(child.bytes, root);
        api.add(attached.bytes, child.bytes);
        const Matrix4 matrix = {{1, -0.2f, 0, 0, 0.25f, 1, 0, 0, 0, 0.5f, 1, 0, 2.5f, -3, 4, 1}};
        setFrame(particle, {1, 2, -4}, {0.5f, -0.5f, 0.5f, 0.5f});
        api.initial(attached.bytes, matrix);
        trace.Record("bind and inverse", api.transform(attached.bytes), 2 * sizeof(Matrix4));
        setFrame(particle, {-0.3f, 1, 5}, {-0.25f, 0.4f, 0.5f, 0.7f});
        api.update(attached.bytes, matrix);
        trace.Record("bound update", api.transform(attached.bytes), sizeof(Matrix4));
        Proc<SetVector>(original, "?SetGeometryScale@ParticleBone@Jet@@QAAXABVVector3@2@@Z")(particle, {2, -3, 0.75f});
        api.update(attached.bytes, matrix);
        trace.Record("scaled update", api.transform(attached.bytes), sizeof(Matrix4));
        trace.Record("before parent scale", api.transform(child.bytes), sizeof(Matrix4));
        api.setName(attached.bytes, parent);
        api.setPosition(attached.bytes, {2, -3, 4});
        api.setOrientation(attached.bytes, {0, 0, 0, 1});
        api.attach(attached.bytes, root);
        api.update(attached.bytes, matrix);
        trace.Record("missing particle", api.transform(attached.bytes), sizeof(Matrix4));
    }
    CheckSkin(api, original, core, render, particle, name, trace);
    Check(Proc<bool(__cdecl*)(void*, void*)>(core, "?Remove@Particle@Jet@@UAA_NPAV12@@Z")(root, particle),
          "detach particle");
    Proc<Destructor>(original, "??1ParticleBone@Jet@@UAE@XZ")(particle);
    Proc<Destructor>(core, "??1Particle@Jet@@UAE@XZ")(root);
    Check(name.node->refs == nameRefs && parent.node->refs == parentRefs, "particle string references");
}

}

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: diff_r3df_bone <fixture directory> [rounds]\n");
        return 2;
    }
    const int rounds = argc > 2 ? std::atoi(argv[2]) : 256;
    Check(rounds > 0 && SetDllDirectoryA(argv[1]), "fixture directory and rounds");
    const std::string dir = std::string(argv[1]) + "\\";
    HMODULE original = LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str());
    Check(original != nullptr, "load original");
    HMODULE local = LoadLibraryA((dir + "Render3DFoundation_7c.dll").c_str());
    Check(local && local != original, "load local");
    HMODULE core = GetModuleHandleA("Render3DCore_7c.dll");
    HMODULE render = GetModuleHandleA("RenderSystem_7c.dll");
    Check(core && render, "fixture dependencies");
    Trace trace;
    Run(Api{original, nullptr}, original, core, render, trace, rounds);
    trace.comparing = true;
    Run(Api{local, original}, original, core, render, trace, rounds);
    Check(trace.cursor == trace.bytes.size(), "complete trace");
    std::printf("InfluenceBone: %u checks, %zu bytes compared, %d rounds, 0 mismatches\n",
                checks, trace.cursor, rounds);
    return 0;
}
