#include "../graphics/Render3DFoundation_7c/InfluenceMesh.h"
#include <jet/Render3DCoreParticle.h>

#include <windows.h>

#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <random>
#include <string>
#include <vector>

namespace {

using namespace Jet;
using Mesh = InfluenceMesh;
using Bone = InfluenceBone;
using Definition = InfluenceDefinition;
using Vertex = InfluenceChunk::Vertex;
using Children = FastDynamicArray<Bone*, 13>;
using Destructor = void(__thiscall*)(void*);
using SetName = void(__cdecl*)(void*, const PString&);
using MatrixMaps = Array<VertexProgram::MatrixMap*, 128>;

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

    Definition*(__thiscall* define)(void*) = Resolve<decltype(define)>("??0InfluenceDefinition@Jet@@QAE@XZ");
    Definition*(__thiscall* copyDef)(void*, const Definition*) =
        Resolve<decltype(copyDef)>("??0InfluenceDefinition@Jet@@QAE@ABU01@@Z");
    Definition*(__thiscall* assignDef)(Definition*, const Definition*) =
        Resolve<decltype(assignDef)>("??4InfluenceDefinition@Jet@@QAEAAU01@ABU01@@Z");
    Destructor destroyDef = Resolve<Destructor>("??1InfluenceDefinition@Jet@@QAE@XZ");
    Mesh*(__thiscall* construct)(void*) = Resolve<decltype(construct)>("??0InfluenceMesh@Jet@@QAE@XZ");
    Mesh*(__thiscall* copy)(void*, const Mesh*) = Resolve<decltype(copy)>("??0InfluenceMesh@Jet@@QAE@ABV01@@Z");
    Mesh*(__thiscall* assign)(Mesh*, const Mesh*) = Resolve<decltype(assign)>("??4InfluenceMesh@Jet@@QAEAAV01@ABV01@@Z");
    Destructor destroy = Resolve<Destructor>("??1InfluenceMesh@Jet@@UAE@XZ");
    FARPROC* table = Resolve<FARPROC*>("??_7InfluenceMesh@Jet@@6B@");
    void(__cdecl* attach)(Mesh*, Particle*) = Resolve<decltype(attach)>("?AttachTo@InfluenceMesh@Jet@@UAAXPAVParticle@2@@Z");
    void(__cdecl* clear)(Mesh*, unsigned, GeometryChunk**, unsigned) =
        Resolve<decltype(clear)>("?ClearInfluences@InfluenceMesh@Jet@@MAAXIPAV?$AutoReference@VGeometryChunk@Jet@@@2@I@Z");
    void(__cdecl* update)(Mesh*, unsigned, GeometryChunk**, unsigned, unsigned) =
        Resolve<decltype(update)>("?UpdateInfluences@InfluenceMesh@Jet@@MAAXIPAV?$AutoReference@VGeometryChunk@Jet@@@2@II@Z");
    void(__cdecl* initialize)(Mesh*, unsigned, const Definition*, bool) =
        Resolve<decltype(initialize)>("?InitializeBoneStructure@InfluenceMesh@Jet@@UAAXIPBUInfluenceDefinition@2@_N@Z");
    const PString*(__cdecl* rootName)(const Mesh*) =
        Resolve<decltype(rootName)>("?GetRootBoneName@InfluenceMesh@Jet@@MBAABVPString@2@XZ");
    unsigned(__cdecl* count)(const Mesh*) = Resolve<decltype(count)>("?GetNumBones@InfluenceMesh@Jet@@QBAIXZ");
    Bone*(__cdecl* bones)(Mesh*) =
        Resolve<decltype(bones)>("?GetInfluenceBoneArray@InfluenceMesh@Jet@@QAAPAVInfluenceBone@2@XZ");
    const Bone*(__cdecl* constBones)(const Mesh*) =
        Resolve<decltype(constBones)>("?GetInfluenceBoneArray@InfluenceMesh@Jet@@QBAPBVInfluenceBone@2@XZ");
    Particle*(__cdecl* skeleton)(const Mesh*) =
        Resolve<decltype(skeleton)>("?GetSkeleton@InfluenceMesh@Jet@@QBAPAVParticle@2@XZ");
    void(__cdecl* setRoot)(Mesh*, unsigned) = Resolve<decltype(setRoot)>("?SetRootBone@InfluenceMesh@Jet@@QAAXI@Z");
    void(__cdecl* create)(Mesh*, unsigned, unsigned) =
        Resolve<decltype(create)>("?CreateInfluenceBoneArray@InfluenceMesh@Jet@@QAAXII@Z");
    void(__cdecl* hierarchy)(Mesh*) = Resolve<decltype(hierarchy)>("?CreateHierachy@InfluenceMesh@Jet@@QAAXXZ");
    void(__cdecl* instance)(const Mesh*, Mesh*) = Resolve<decltype(instance)>("?InitInstance@InfluenceMesh@Jet@@QBAXAAV12@@Z");
    bool(__thiscall* add)(Mesh*, unsigned, unsigned, const InfluenceChunk*) =
        Resolve<decltype(add)>("?AddInfluenceChunk@InfluenceMesh@Jet@@QAE_NIIPBUInfluenceChunk@2@@Z");
    void(__cdecl* hardware)(const Mesh*, unsigned, GeometryChunk**) =
        Resolve<decltype(hardware)>("?AssignHardwareInfluences@InfluenceMesh@Jet@@QBAXIPAV?$AutoReference@VGeometryChunk@Jet@@@2@@Z");
    SetName setName = Resolve<SetName>("?SetName@InfluenceBone@Jet@@QAAXABVPString@2@@Z");
    SetName setParent = Resolve<SetName>("?SetParentName@InfluenceBone@Jet@@QAAXABVPString@2@@Z");
    void(__cdecl* setPosition)(Bone*, const Vector3&) =
        Resolve<decltype(setPosition)>("?SetPosition@InfluenceBone@Jet@@QAAXABVVector3@2@@Z");
    void(__cdecl* setOrientation)(Bone*, const Quaternion&) =
        Resolve<decltype(setOrientation)>("?SetOrientation@InfluenceBone@Jet@@QAAXABVQuaternion@2@@Z");
    Bone::ChunkData*(__cdecl* arrays)(Bone*) =
        Resolve<decltype(arrays)>("?GetChunkDataArray@InfluenceBone@Jet@@QAAPAUChunkData@12@XZ");
    const Matrix4*(__cdecl* transform)(const Bone*) =
        Resolve<decltype(transform)>("?GetTransform@InfluenceBone@Jet@@QBAPBVMatrix4@2@XZ");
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

struct Probe {
    const Api& api;
    alignas(Mesh) unsigned char storage[sizeof(Mesh)];
    unsigned guard = 0xabcdef01;
    Mesh* mesh;

    explicit Probe(const Api& functions, const Mesh* source = nullptr) : api(functions)
    {
        std::memset(storage, 0xa5, sizeof storage);
        mesh = source ? api.copy(storage, source) : api.construct(storage);
        Check(static_cast<void*>(mesh) == storage && *reinterpret_cast<FARPROC**>(mesh) == api.table, "mesh vptr");
    }

    ~Probe()
    {
        Check(guard == 0xabcdef01, "mesh boundary");
        api.destroy(mesh);
        unsigned bonePointer, frameCount;
        std::memcpy(&bonePointer, storage + 8, sizeof bonePointer);
        std::memcpy(&frameCount, storage + 0x14, sizeof frameCount);
        Check(!bonePointer && !frameCount, "mesh destructor clears bones and frame count");
        Check(guard == 0xabcdef01, "mesh destructor boundary");
    }
};

const Children& ChildList(const Bone& bone)
{
    return *reinterpret_cast<const Children*>(reinterpret_cast<const unsigned char*>(&bone) + 0xb0);
}

void CheckHierarchy(const Api& api, const PString& name, const PString& other, const PString& missing)
{
    Probe probe(api);
    Mesh* mesh = probe.mesh;
    Check(!api.count(mesh) && !api.bones(mesh) && !api.constBones(mesh) && !api.rootName(mesh)
          && !api.skeleton(mesh) && !mesh->lastUpdate.data && !mesh->lastUpdate.capacity, "empty mesh");
    api.create(mesh, 18, 26);
    Bone* bones = api.bones(mesh);
    Check(api.count(mesh) == 18 && bones && api.constBones(mesh) == bones, "bone array accessors");
    Check(reinterpret_cast<unsigned*>(bones)[-1] == 18, "bone cookie");
    Check(mesh->lastUpdate.count == 26 && mesh->lastUpdate.capacity == 50, "frame growth");
    for (unsigned index = 0; index < 26; ++index) Check(mesh->lastUpdate[index] == 0, "frame reset");
    Check(api.rootName(mesh) == reinterpret_cast<PString*>(bones), "default root");
    api.setRoot(mesh, 17);
    api.setRoot(mesh, 18);
    api.setRoot(mesh, ~0u);
    Check(api.rootName(mesh) == reinterpret_cast<PString*>(bones + 17), "root bounds");
    for (unsigned index = 0; index < 18; ++index) {
        auto* arrays = api.arrays(bones + index);
        Check(arrays && reinterpret_cast<unsigned*>(arrays)[-1] == 26, "chunk array cookie");
        Check(!arrays[25].hardware && !arrays[25].chunks && !arrays[25].count, "empty final chunk");
        api.setName(bones + index, index < 2 ? name : other);
        if (index != 1 && index != 2) api.setParent(bones + index, index == 17 ? missing : name);
    }
    for (unsigned pass = 1; pass <= 2; ++pass) {
        api.hierarchy(mesh);
        Check(mesh->root == bones + 2 && *api.rootName(mesh) == other, "last parentless bone");
        Check(ChildList(bones[1]).Count() == pass && *ChildList(bones[1]).First() == bones, "skip self");
        Check(!ChildList(bones[2]).Count(), "missing parent");
        const auto& children = ChildList(bones[0]);
        Check(children.Count() == 14 * pass, "append across list blocks");
        auto child = children.First();
        for (unsigned index = 0; index < 14 * pass; ++index, ++child)
            Check(*child == bones + 3 + index % 14, "first matching parent and child order");
    }
    mesh->lastUpdate[25] = 123;
    Probe copy(api, mesh), assigned(api);
    Check(api.assign(assigned.mesh, mesh) == assigned.mesh, "assignment result");
    for (Mesh* duplicate : {copy.mesh, assigned.mesh}) {
        Check(duplicate->bones == bones && duplicate->root == mesh->root && duplicate->boneCount == 18,
              "shallow bone copy");
        Check(duplicate->lastUpdate.data != mesh->lastUpdate.data && duplicate->lastUpdate.capacity == 50
              && duplicate->lastUpdate.count == 26 && duplicate->lastUpdate[25] == 123, "independent frame copy");
        duplicate->bones = nullptr;
    }
    auto* retained = mesh->lastUpdate.data;
    api.create(mesh, 0, 3);
    Check(!api.bones(mesh) && !api.count(mesh) && !api.rootName(mesh) && !mesh->lastUpdate.count
          && mesh->lastUpdate.data == retained, "empty recreation keeps capacity");
    api.create(mesh, 1, 0);
    Check(!api.arrays(api.bones(mesh)) && !api.add(mesh, 0, 0, nullptr), "no chunk arrays");
}

struct Fixture {
    HMODULE standard = GetModuleHandleA("KernelStandard_7c.dll");
    HMODULE render = GetModuleHandleA("RenderSystem_7c.dll");
    HMODULE core = GetModuleHandleA("Render3DCore_7c.dll");
    void*(__cdecl* allocate)(unsigned) = Proc<decltype(allocate)>(standard, "?New@Alloc@Jet@@SAPAXI@Z");
    const String&(__cdecl* text)(String*, const char*) =
        Proc<decltype(text)>(standard, "??4String@Jet@@QAAABV01@PBD@Z");
    const PString&(__cdecl* name)(int) = Proc<decltype(name)>(render,
        "?GetDefaultVertexItemName@VertexType@Jet@@SAABVPString@2@W4VertexItemType@2@@Z");
    void(__cdecl* setFrame)(Particle*, const Vector3&, const Quaternion&) =
        Proc<decltype(setFrame)>(core, "?SetReferenceFrame@Particle@Jet@@UAAXABVVector3@2@ABVQuaternion@2@@Z");
};

void SetChunks(const Fixture& fixture, Definition& definition)
{
    const float signaling = std::bit_cast<float>(0xff801234u);
    const Vertex weights[] = {{2, 0.375f, {2, -1, 3}}, {0, 0.7f, {1, 0, -4}},
                              {2, -0.25f, {0, 1, 2}}, {5, signaling, {3, signaling, -0.0f}}};
    auto* storage = static_cast<unsigned*>(fixture.allocate(sizeof(unsigned) + 2 * sizeof(Definition::Chunk)));
    auto* vertices = static_cast<Vertex*>(fixture.allocate(sizeof weights));
    Check(storage && vertices, "definition allocations");
    std::memcpy(vertices, weights, sizeof weights);
    *storage = definition.chunkCount = 2;
    definition.chunks = reinterpret_cast<Definition::Chunk*>(storage + 1);
    ::new (definition.chunks) Definition::Chunk{0, 4, vertices};
    ::new (definition.chunks + 1) Definition::Chunk{0, 0, nullptr};
}

void CheckDefinition(const Api& api, Definition& source, Trace& trace)
{
    alignas(Definition) unsigned char storage[sizeof(Definition)];
    const float signaling = std::bit_cast<float>(0xff801234u);
    source.position.y = signaling;
    source.rotation.m[5] = signaling;
    Definition* copy = api.copyDef(storage, &source);
    Check(static_cast<void*>(copy) == storage && copy->chunks == source.chunks, "shallow definition copy");
    Check(!std::memcmp(copy, &source, sizeof source), "copy preserves float bits and shared strings");
    copy->chunks = nullptr;
    api.destroyDef(copy);
    Definition* assigned = api.define(storage);
    Check(api.assignDef(assigned, &source) == assigned && assigned->chunks == source.chunks, "definition assignment");
    Check(!std::memcmp(assigned, &source, 8), "assigned string buffers");
    Check(assigned->chunkCount == source.chunkCount, "assigned chunk count");
    trace.Record("definition x87 assignment", &assigned->position, sizeof(Vector3) + sizeof(Matrix3) + sizeof(unsigned));
    assigned->chunks = nullptr;
    api.destroyDef(assigned);
    source.position.y = -2.25f;
    source.rotation.m[5] = 0;
}

struct GeometryProbe {
    const Fixture& fixture;
    alignas(VertexType) unsigned char type[sizeof(VertexType)];
    alignas(GenericGeometryChunkSingleStream) unsigned char storage[sizeof(GenericGeometryChunkSingleStream)];
    GeometryChunk* chunk;
    float* vertices;

    explicit GeometryProbe(const Fixture& dependencies) : fixture(dependencies)
    {
        HMODULE render = fixture.render;
        Proc<void(__thiscall*)(void*, int)>(render, "??0VertexType@Jet@@QAE@W4VertexTypeID@1@@Z")(type, 3);
        Proc<void(__cdecl*)(void*, unsigned)>(render, "?CreateStreams@VertexType@Jet@@QAAXI@Z")(type, 1);
        Proc<void(__cdecl*)(void*, unsigned, unsigned)>(render, "?CreateItems@VertexType@Jet@@QAAXII@Z")(type, 0, 1);
        using AddItem = void(__cdecl*)(void*, unsigned, int, int, int, int, const PString&, int, int);
        Proc<AddItem>(render, "?AddItem@VertexType@Jet@@QAAXIW4VertexItemType@2@HW4DVertexItemDataType@2@"
                              "W4VertexItemSemanticType@2@ABVPString@2@HW4BoolEnum@12@@Z")(
            type, 0, 1, 3, 7, 2, fixture.name(1), 4, 0);
        using MakeChunk = GeometryChunk*(__thiscall*)(void*, void*, unsigned, unsigned, unsigned, unsigned, unsigned);
        chunk = Proc<MakeChunk>(render, "??0GenericGeometryChunkSingleStream@Jet@@QAE@PAVVertexType@1@IIIII@Z")(
            storage, type, 5, 0, 0, 0, 4);
        Check(static_cast<void*>(chunk) == storage, "geometry constructor");
        vertices = static_cast<float*>(chunk->GetVertexArray(0, 0));
        const auto positions = chunk->GetVector3Array(VIT_POSITION, 0);
        Check(vertices && positions.stride == 16 && static_cast<void*>(positions.data) == vertices + 1, "position view");
        for (unsigned index = 0; index < 20; ++index) vertices[index] = static_cast<float>(index + 1);
    }

    ~GeometryProbe()
    {
        Proc<Destructor>(fixture.render, "??1GenericGeometryChunkSingleStream@Jet@@MAE@XZ")(chunk);
        Proc<Destructor>(fixture.render, "??1VertexType@Jet@@MAE@XZ")(type);
    }
};

void CheckSoftware(const Api& api, Mesh* mesh, GeometryProbe& geometry, Trace& trace)
{
    auto* data = api.arrays(mesh->bones);
    Check(!data->hardware && data->count == 2 && data->chunks && !data->chunks[1].vertices.block, "software chunks");
    auto* block = data->chunks[0].vertices.block;
    Check(block && block->refs == 1 && block->count == 4, "loaded weights");
    trace.Record("loaded vertices", block->data, block->count * sizeof(Vertex));
    Check(!api.add(mesh, 2, 0, nullptr) && !api.add(mesh, 0, 1, nullptr), "reject invalid indices");
    Check(api.add(mesh, 0, 0, data->chunks), "append aliased source");
    Check(data->count == 3 && reinterpret_cast<unsigned*>(data->chunks)[-1] == 3
          && data->chunks[2].vertices.block == block && block->refs == 2, "appended weight references");
    auto* vertices = geometry.vertices;
    api.clear(mesh, 1, &geometry.chunk, 0);
    for (unsigned index = 0; index < 20; ++index)
        Check(vertices[index] == (index % 4 ? 0.0f : static_cast<float>(index + 1)), "clear positions only");
    api.update(mesh, 1, &geometry.chunk, 9, 0);
    Check(mesh->lastUpdate[0] == 9 && vertices[1] != 0, "software update");
    trace.Record("software positions", vertices, 20 * sizeof(float));
    vertices[1] = 123;
    api.update(mesh, 1, &geometry.chunk, 9, 0);
    Check(vertices[1] == 123, "same frame skipped");
    for (unsigned repeat = 0; repeat < 2; ++repeat) {
        vertices[1] = 123;
        api.update(mesh, 1, &geometry.chunk, 0, 0);
        Check(vertices[1] != 123 && !mesh->lastUpdate[0], "zero frame always evaluated");
    }
    api.update(mesh, 1, &geometry.chunk, 17, 0);
    Probe target(api);
    api.create(target.mesh, 1, 26);
    api.instance(mesh, target.mesh);
    auto* instance = target.mesh;
    Check(instance->bones != mesh->bones && instance->root == instance->bones + 1
          && ChildList(*instance->root).Count() == 1 && *ChildList(*instance->root).First() == instance->bones,
          "rebuilt instance hierarchy");
    Check(instance->lastUpdate.count == 1 && !instance->lastUpdate[0] && instance->lastUpdate.capacity == 50,
          "instance frame reset");
    auto* copied = api.arrays(instance->bones);
    Check(copied != data && copied->chunks != data->chunks && copied->chunks[0].vertices.block == block
          && block->refs == 4, "instance shares only weights");
    api.create(mesh, 0, 0);
    Check(block->refs == 2, "source releases weights");
    api.update(instance, 1, &geometry.chunk, 17, 0);
    trace.Record("instance after source release", vertices, 20 * sizeof(float));

    api.create(mesh, 1, 2);
    api.setPosition(mesh->bones, {1, 2, 3});
    api.setOrientation(mesh->bones, {0, 0, 0, 1});
    Check(api.add(mesh, 0, 1, copied->chunks) && block->refs == 3, "share with second array");
    api.update(mesh, 1, &geometry.chunk, 42, 0);
    Check(vertices[1] == 0 && !mesh->lastUpdate[1], "first array empty");
    api.update(mesh, 1, &geometry.chunk, 42, 1);
    Check(vertices[1] != 0 && mesh->lastUpdate[0] == 42 && mesh->lastUpdate[1] == 42, "per-array frame cache");
    trace.Record("second array positions", vertices, 20 * sizeof(float));
    api.create(mesh, 0, 0);
    Check(block->refs == 2, "second array releases shared weights");
}

void CheckHardware(const Api& api, Mesh* mesh, GeometryProbe& geometry, Trace& trace, int rounds)
{
    const auto& fixture = geometry.fixture;
    HMODULE render = fixture.render;
    auto* data = api.arrays(mesh->bones);
    Check(data->hardware && !data->count && !data->chunks, "hardware omits weights");
    auto addMatrix = Proc<int(__cdecl*)(GeometryChunk*, int)>(render, "?AddInfluenceMatrix@GeometryChunk@Jet@@QAAHH@Z");
    auto setFlags = Proc<void(__cdecl*)(GeometryChunk*, unsigned long)>(render, "?SetFlags@GeometryChunk@Jet@@QAAXK@Z");
    auto& maps = Proc<MatrixMaps&(__cdecl*)(GeometryChunk*)>(render,
        "?GetInfluenceArray@GeometryChunk@Jet@@QAAAAV?$Array@PAUMatrixMap@VertexProgram@Jet@@$0IA@@2@XZ")(geometry.chunk);
    for (int index : {1, 3, 0}) addMatrix(geometry.chunk, index);
    setFlags(geometry.chunk, 0x44);
    api.hardware(mesh, 1, &geometry.chunk);
    Check(maps.count == 3 && !maps[0]->matrix && !maps[1]->matrix && !maps[2]->matrix, "skip flagged geometry");
    setFlags(geometry.chunk, 4);
    api.hardware(mesh, 1, &geometry.chunk);
    Check(maps[0]->matrix == api.transform(mesh->bones + 1) && !maps[1]->matrix
          && maps[2]->matrix == api.transform(mesh->bones), "map by bone index");
    alignas(Particle) unsigned char storage[sizeof(Particle)];
    auto* particle = Proc<Particle*(__thiscall*)(void*)>(fixture.core, "??0Particle@Jet@@QAE@XZ")(storage);
    Proc<SetName>(fixture.core, "?SetName@Particle@Jet@@UAAXABVPString@2@@Z")(particle, fixture.name(1));
    fixture.setFrame(particle, {1, -3, 4}, {0.5f, -0.5f, 0.5f, 0.5f});
    api.attach(mesh, particle);
    Check(api.skeleton(mesh) == particle, "skeleton attachment");
    trace.Record("bind and inverse", maps[0]->matrix, 2 * sizeof(Matrix4));
    geometry.vertices[1] = 77;
    api.clear(mesh, 1, &geometry.chunk, 0);
    std::mt19937 random(0x61388);
    std::uniform_real_distribution<float> next(-1.5f, 1.5f);
    for (int round = 0; round < rounds; ++round) {
        fixture.setFrame(particle, {next(random), next(random), next(random)},
                         {next(random), next(random), next(random), next(random)});
        api.update(mesh, 1, &geometry.chunk, 1 + round / 2, 0);
        trace.Record("root transform", maps[0]->matrix, sizeof(Matrix4));
        trace.Record("child transform", maps[2]->matrix, sizeof(Matrix4));
    }
    Check(geometry.vertices[1] == 77, "hardware leaves vertices alone");
    api.create(mesh, 0, 0);
    Check(api.skeleton(mesh) == particle, "recreation preserves skeleton");
    Proc<Destructor>(fixture.core, "??1Particle@Jet@@UAE@XZ")(particle);
}

void Run(const Api& api, const Fixture& fixture, Trace& trace, int rounds)
{
    const FARPROC slots[] = {reinterpret_cast<FARPROC>(api.attach), reinterpret_cast<FARPROC>(api.clear),
                             reinterpret_cast<FARPROC>(api.update), reinterpret_cast<FARPROC>(api.initialize),
                             reinterpret_cast<FARPROC>(api.rootName)};
    Check(api.table[0] && !std::memcmp(api.table + 1, slots, sizeof slots), "virtual dispatch order");
    const PString& name = fixture.name(1);
    const PString& child = fixture.name(4);
    const PString& missing = fixture.name(2);
    const int rootRefs = name.node->refs, childRefs = child.node->refs, missingRefs = missing.node->refs;
    CheckHierarchy(api, name, child, missing);
    {
        alignas(Definition) unsigned char storage[2 * sizeof(Definition)];
        std::memset(storage, 0xa5, sizeof storage);
        Definition* definitions = api.define(storage);
        Check(api.define(storage + sizeof(Definition)) == definitions + 1, "definition stride");
        for (unsigned index = 0; index < 2; ++index) {
            auto& definition = definitions[index];
            Check(!definition.chunks, "default chunks");
            trace.Record("definition defaults", &definition.position, sizeof(Definition) - 8);
            fixture.text(&definition.name, index ? name.Text() : child.Text());
            if (!index) fixture.text(&definition.parentName, name.Text());
            definition.position = {1.25f, -2.25f, 0.375f};
            definition.rotation = {{0, 1, 0, -1, 0, 0, 0, 0, 1}};
            definition.chunkCount = 0;
        }
        SetChunks(fixture, definitions[0]);
        CheckDefinition(api, definitions[0], trace);
        Probe probe(api);
        Mesh* mesh = probe.mesh;
        GeometryProbe geometry(fixture);
        for (bool hardware : {false, true}) {
            api.initialize(mesh, 2, definitions, hardware);
            Check(mesh->root == mesh->bones + 1 && *api.rootName(mesh) == name, "interned root");
            Check(ChildList(*mesh->root).Count() == 1 && *ChildList(*mesh->root).First() == mesh->bones, "child link");
            trace.Record("child names", mesh->bones, 2 * sizeof(PString));
            trace.Record("orientation and position", reinterpret_cast<unsigned char*>(mesh->bones) + 0x94,
                         sizeof(Quaternion) + sizeof(Vector3));
            if (hardware) CheckHardware(api, mesh, geometry, trace, rounds);
            else CheckSoftware(api, mesh, geometry, trace);
        }
        api.destroyDef(definitions + 1);
        api.destroyDef(definitions);
    }
    auto* owned = api.construct(fixture.allocate(sizeof(Mesh)));
    api.create(owned, 1, 1);
    api.setName(api.bones(owned), name);
    reinterpret_cast<void*(__thiscall*)(Mesh*, unsigned)>(api.table[0])(owned, 1);
    Check(name.node->refs == rootRefs && child.node->refs == childRefs && missing.node->refs == missingRefs,
          "balanced name references");
}

}

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: diff_r3df_mesh <fixture directory> [rounds]\n");
        return 2;
    }
    const int rounds = argc > 2 ? std::atoi(argv[2]) : 256;
    Check(rounds > 0 && SetDllDirectoryA(argv[1]), "fixture directory and rounds");
    const std::string dir = std::string(argv[1]) + "\\";
    HMODULE original = LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str());
    Check(original != nullptr, "load original");
    HMODULE local = LoadLibraryA((dir + "Render3DFoundation_7c.dll").c_str());
    Check(local && local != original, "load local");
    Fixture fixture;
    Trace trace;
    Run(Api{original, nullptr}, fixture, trace, rounds);
    trace.comparing = true;
    Run(Api{local, original}, fixture, trace, rounds);
    Check(trace.cursor == trace.bytes.size(), "complete trace");
    std::printf("InfluenceMesh: %u checks, %zu bytes compared, %d rounds, 0 mismatches\n",
                checks, trace.cursor, rounds);
    return 0;
}
