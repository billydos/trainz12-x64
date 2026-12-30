#include "../graphics/Render3DFoundation_7c/GeometryDefinition.h"
#include "../graphics/Render3DFoundation_7c/GeometryConfigData.h"
#include "../graphics/Render3DFoundation_7c/ParticleBone.h"
#include <jet/Render3DCoreScene.h>
#include <windows.h>

#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace Jet;
using Base = GeometryDefinitionBase;
using Definition = GeometryDefinitionGeneric;
using Destroy = void(__thiscall*)(void*);
static_assert(sizeof(void*) == 4);

void Check(bool ok, const char* label)
{
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", label);
        std::exit(1);
    }
}

template <class T>
T Proc(HMODULE dll, const char* name)
{
    const auto proc = GetProcAddress(dll, name);
    Check(proc != nullptr, name);
    return reinterpret_cast<T>(proc);
}

struct Trace {
    std::vector<unsigned char> data;
    template <class T> void Add(const T& value)
    {
        const auto* bytes = reinterpret_cast<const unsigned char*>(&value);
        data.insert(data.end(), bytes, bytes + sizeof(value));
    }
    void Text(const char* value)
    {
        if (value) data.insert(data.end(), value, value + std::strlen(value));
        data.push_back(0);
    }
};

void TestFiles(HMODULE dll, Trace& trace, const char* path)
{
    auto mark = Proc<unsigned long(*)(File&)>(dll, "?MarkSizePos@MeshFileSupport@Jet@@SAKAAVFile@2@@Z");
    auto write = Proc<void(*)(File&, const char*)>(dll, "?WritePaddedString@MeshFileSupport@Jet@@SAXAAVFile@2@PBD@Z");
    auto size = Proc<void(*)(File&, unsigned long)>(dll, "?WriteSizeAtMark@MeshFileSupport@Jet@@SAXAAVFile@2@K@Z");
    auto patch = Proc<void(*)(File&, unsigned long, long)>(dll, "?WriteIntAtMark@MeshFileSupport@Jet@@SAXAAVFile@2@KJ@Z");
    File file;
    Check(!file.Open(path, File::CREATE_WRITE, 0).code, "open mesh for write");
    auto first = mark(file);
    auto second = mark(file);
    write(file, nullptr);
    write(file, "");
    write(file, "abcd");
    write(file, "abcde");
    size(file, second);
    patch(file, first, -2012);
    trace.Add(file.Tell());
    file.Close();
    Check(!file.Open(path, File::READ, 0).code, "open mesh for read");
    unsigned char bytes[36]{};
    Check(file.Read(bytes, sizeof bytes, 1) == sizeof bytes, "read mesh bytes");
    trace.Add(bytes);
    file.SeekSet(8);
    char buffer[16] = "sentinel";
    auto read = Proc<char*(*)(File&, char*)>(dll, "?ReadPaddedString@MeshFileSupport@Jet@@SAPADAAVFile@2@PAD@Z");
    Check(read(file, buffer) == buffer, "read into caller buffer");
    trace.Add(buffer);
    char* out = nullptr;
    auto indirect = Proc<char*(*)(File&, char**)>(dll, "?ReadPaddedString@MeshFileSupport@Jet@@SAPADAAVFile@2@PAPAD@Z");
    char* result = indirect(file, &out);
    Check(result == out && out, "file allocates empty string");
    trace.Text(out);
    Alloc::Delete(out);
    String text;
    PString name("old");
    Proc<void(*)(File&, String&)>(dll, "?ReadPaddedString@MeshFileSupport@Jet@@SAXAAVFile@2@AAVString@2@@Z")(file, text);
    Proc<void(*)(File&, PString&)>(dll, "?ReadPaddedString@MeshFileSupport@Jet@@SAXAAVFile@2@AAVPString@2@@Z")(file, name);
    trace.Text(text);
    trace.Text(name.Text());
    trace.Add(file.Tell());
    file.Close();

    const unsigned words[] = {0x40000008, 0x00620061, 0x00640063, 4, 0x64636261, 0x40000000, 4, 0x78797a};
    MemoryFile memory(words, sizeof words, false, 0);
    auto direct = Proc<char*(*)(MemoryFile&, char*)>(dll, "?ReadPaddedString@MeshFileSupport@Jet@@SAPADAAVMemoryFile@2@PAD@Z");
    auto alloc = Proc<char*(*)(MemoryFile&, char**)>(dll, "?ReadPaddedString@MeshFileSupport@Jet@@SAPADAAVMemoryFile@2@PAPAD@Z");
    trace.Text(direct(memory, buffer));
    out = nullptr;
    result = alloc(memory, &out);
    Check(result == out && out, "memory string allocation");
    trace.Text(out);
    Alloc::Delete(out);
    Proc<void(*)(MemoryFile&, String&)>(dll, "?ReadPaddedString@MeshFileSupport@Jet@@SAXAAVMemoryFile@2@AAVString@2@@Z")(memory, text);
    Proc<void(*)(MemoryFile&, PString&)>(dll, "?ReadPaddedString@MeshFileSupport@Jet@@SAXAAVMemoryFile@2@AAVPString@2@@Z")(memory, name);
    trace.Text(text);
    trace.Text(name.Text());
    trace.Add(memory.Tell());
    unsigned large[520] = {0x40000800, 'x'};
    MemoryFile capped(large, sizeof large, false, 0);
    out = direct(capped, nullptr);
    trace.Text(out);
    trace.Add(capped.Tell());
    Alloc::Delete(out);
}

void TestResource(HMODULE dll, Trace& trace, const MeshMaterials& surfaces)
{
    const PString name("failure");
    const int initial = name.node->refs;
    using App = GenericMeshAppData;
    for (unsigned n : {0u, 57u}) {
        auto* app = Proc<App*(__thiscall*)(void*, const PString&, unsigned)>(dll,
            "??0GenericMeshAppData@Jet@@QAE@ABVPString@1@I@Z")(Alloc::New(sizeof(App)), name, n);
        trace.Add(Proc<unsigned(*)(App*)>(dll, "?GetSize@GenericMeshAppData@Jet@@QAAIXZ")(app));
        auto* ptr = Proc<void*(*)(App*)>(dll, "?GetData@GenericMeshAppData@Jet@@QAAPAXXZ")(app);
        Check((ptr != nullptr) == (n > 0), "app storage");
        if (ptr) std::memset(ptr, 0xa5, n);
        trace.Text(Proc<const PString&(*)(App*)>(dll, "?GetName@GenericMeshAppData@Jet@@QAAABVPString@2@XZ")(app).Text());
        app->ReleaseReference();
        Check(initial == name.node->refs, "app releases name");
    }

    alignas(MeshOverrides) unsigned char storage[2][sizeof(MeshOverrides)];
    std::memset(storage, 0xa5, sizeof storage);
    auto ctor = Proc<MeshOverrides*(__thiscall*)(void*)>(dll, "??0MeshOverrides@Jet@@QAE@XZ");
    auto* a = ctor(storage[0]);
    auto* b = ctor(storage[1]);
    trace.Add(storage[0]);
    b->amount = std::bit_cast<float>(0x7f801234u);
    for (unsigned mask = 0; mask < 64; ++mask) {
        for (unsigned i = 0; i < 5; ++i)
            b->flags[i] = {static_cast<unsigned char>(i + mask), static_cast<unsigned char>(mask & (1u << i))};
        b->amountEnabled = mask & 32;
        Proc<void(*)(MeshOverrides*, const MeshOverrides&)>(dll, "?Merge@MeshOverrides@Jet@@QAAXABU12@@Z")(a, *b);
        trace.Add(storage[0]);
    }
    using Res = GeometryBaseResource;
    alignas(Res) unsigned char raw[sizeof(Res)]{};
    auto* res = Proc<Res*(__thiscall*)(void*, const PString&, const ResourceDatabase*)>(dll,
        "??0GeometryBaseResource@Jet@@QAE@ABVPString@1@PBVResourceDatabase@1@@Z")(raw, name, nullptr);
    Proc<void(*)(Res*, RenderKernel*, const MeshOverrides&)>(dll,
        "?SetParameters@GeometryBaseResource@Jet@@QBAXPAVRenderKernel@2@ABUMeshOverrides@2@@Z")(res, nullptr, *a);
    trace.Add(*reinterpret_cast<const MeshOverrides*>(raw + 0x60));
    Proc<void(*)(Res*, bool)>(dll, "?SetAllowMaterialFail@GeometryBaseResource@Jet@@QBAX_N@Z")(res, true);
    trace.Add(Proc<bool(*)(Res*)>(dll, "?GetAllowMaterialFail@GeometryBaseResource@Jet@@QBA_NXZ")(res));
    auto add = Proc<void(*)(Res*, const PString&)>(dll, "?AddMaterialFailure@GeometryBaseResource@Jet@@QBAXABVPString@2@@Z");
    auto count = Proc<int(*)(Res*)>(dll, "?GetNumberOfMaterialFailures@GeometryBaseResource@Jet@@QBAHXZ");
    for (unsigned i = 0; i < 29; ++i) add(res, name);
    trace.Add(count(res));
    auto load = Proc<bool(*)(Res*, const MeshMaterials&)>(dll, "?LoadAllMaterials@GeometryBaseResource@Jet@@IBA_NABV?$AutoReferenceArray@V?$AutoReference@VMaterial@Jet@@@Jet@@@2@@Z");
    auto status = Proc<Resource::Result*(*)(Res*, Resource::Result*, const MeshMaterials&)>(dll,
        "?IsAllMaterialsLoaded@GeometryBaseResource@Jet@@IBA?AV?$ResultClass@$1?results@Resource@Jet@@2QBUResultTable@2@BW4Results@Resource@Jet@@@2@ABV?$AutoReferenceArray@V?$AutoReference@VMaterial@Jet@@@Jet@@@2@@Z");
    Resource::Result result;
    trace.Add(load(res, surfaces));
    trace.Add(status(res, &result, surfaces)->code);
    auto** table = *reinterpret_cast<FARPROC**>(res);
    reinterpret_cast<void(*)(Res*)>(table[19])(res);
    trace.Add(count(res));
    Proc<Destroy>(dll, "??1GeometryBaseResource@Jet@@UAE@XZ")(res);
    Check(name.node->refs == initial, "resource releases failures");
}

void TestGeometry(HMODULE dll, Trace& trace)
{
    const auto render = GetModuleHandleA("RenderSystem_7c.dll");
    const PString name("mesh"), child("attachment");
    alignas(Material) unsigned char surface[0xac]{};
    auto* material = Proc<Material*(__thiscall*)(void*, const PString&, int)>(render,
        "??0NullMaterial@Jet@@QAE@ABVPString@1@@Z")(surface, name, 1);
    material->decoratedName = name;
    material->flags = 5;
    material->opacity = 0.4375f;
    material->AddProperty(name, child);
    MeshMaterials materials;
    materials.block = MeshMaterials::Make(1);
    ::new (materials.Data()) AutoReference<Material>;
    materials.Data()[0] = material;
    TestResource(dll, trace, materials);

    auto* type = new VertexType(static_cast<VertexTypeID>(3));
    type->CreateStreams(1);
    type->CreateItems(0, 2);
    for (int i : {1, 15})
        type->AddItem(0, static_cast<VertexItemType>(i), i == 1 ? 3 : 2, static_cast<DVertexItemDataType>(7),
                      static_cast<VertexItemSemanticType>(2), i == 1 ? name : child, i == 1 ? 0 : 12, VertexType::BoolEnum{});
    alignas(GenericGeometryChunkSingleStream) unsigned char memory[sizeof(GenericGeometryChunkSingleStream)]{};
    auto* chunk = Proc<GeometryChunk*(__thiscall*)(void*, VertexType*, unsigned, unsigned, unsigned, unsigned, unsigned)>(render,
        "??0GenericGeometryChunkSingleStream@Jet@@QAE@PAVVertexType@1@IIIII@Z")(memory, type, 5, 1, 3, 2, 4);
    MeshChunks chunks;
    chunks.block = MeshChunks::Make(1);
    ::new (chunks.Data()) AutoReference<GeometryChunk>;
    chunks.Data()[0] = chunk;
    for (unsigned i = 0; i < 3; ++i) chunk->GetIndexArray()[i] = static_cast<unsigned short>(3 - i);
    chunk->GetFaceNormalArray()[0] = {1, 2, -3};
    chunk->GetFaceNormalArray()[1] = {4, 5, 6};

    auto construct = Proc<Base*(__thiscall*)(void*)>(dll, "??0GeometryDefinitionGeneric@Jet@@QAE@XZ");
    auto destroy = Proc<Destroy>(dll, "??1GeometryDefinitionGeneric@Jet@@UAE@XZ");
    alignas(Definition) unsigned char raw[sizeof(Definition)]{};
    Base* def = construct(raw);
    auto init = Proc<bool(*)(Base*, const Vector3&, const Quaternion&, const OrientedBox&, MeshChunks, MeshMaterials)>(dll,
        "?Init@GeometryDefinitionGeneric@Jet@@QAA_NABVVector3@2@ABVQuaternion@2@ABVOrientedBox@2@V?$AutoReferenceArray@V?$AutoReference@VGeometryChunk@Jet@@@Jet@@@2@V?$AutoReferenceArray@V?$AutoReference@VMaterial@Jet@@@Jet@@@2@@Z");
    OrientedBox box;
    box.Zero();
    box.center = {1, 2, 3};
    const Vector3 pos{2, std::bit_cast<float>(0x7f801234u), -1};
    const Quaternion rotation{0, 0.25f, -0.75f, 1};
    trace.Add(init(def, pos, rotation, box, chunks, {}));
    trace.Add(def->GetNumChunks());
    trace.Add(init(def, pos, rotation, box, chunks, materials));
    trace.Add(def->GetPosition());
    trace.Add(def->GetOrientation());
    trace.Add(def->GetOrientedBox());
    for (unsigned i = 0; i < 32; ++i) {
        chunk->SetFlags(i | 0x100);
        trace.Add(def->GetPrimitiveType(0));
    }
    trace.Add(def->GetNumPrimitives(0));
    trace.Add(def->GetNumVertices(0));
    trace.Add(def->GetNumIndices(0));
    trace.Add(def->GetNumFaceNormals(0));
    trace.Add(def->GetNumTexCoordSets(0));
    trace.Add(def->GetNumChunkVertexTypes(0));
    unsigned short indices[3]{};
    Vector3 normals[2]{};
    def->GetIndices(0, indices);
    def->GetFaceNormals(0, normals);
    trace.Add(indices);
    trace.Add(normals);
    for (unsigned i = 0; i < 3; ++i) {
        unsigned count = 88, stride = 99;
        String item;
        DVertexItemDataType data{};
        auto* base = static_cast<char*>(chunk->GetVertexArray(0, 0));
        void* ptr = base;
        def->GetVertexTypeData(0, i, item, count, data);
        def->GetVertexTypePointer(0, i, ptr, stride);
        trace.Text(item);
        trace.Add(count);
        trace.Add(data);
        trace.Add(static_cast<char*>(ptr) - base);
        trace.Add(stride);
    }
    trace.Text(def->GetMaterialName(0).Text());
    trace.Add(def->GetMaterialTextureList(0).Count());
    trace.Add(def->GetMaterialTwoSided(0));
    trace.Add(def->GetMaterialOpacity(0));
    DisplayMaterial display{};
    def->GetDisplayMaterialProperties(0, display);
    trace.Add(display);
    trace.Add(def->GetNumMaterialProperties(0));
    String key, value;
    def->GetMaterialProperty(0, 0, key, value);
    trace.Text(key);
    trace.Text(value);
    alignas(Definition) unsigned char copyStorage[sizeof(Definition)]{};
    auto* copy = Proc<Base*(__thiscall*)(void*, Base*)>(dll, "??0GeometryDefinitionGeneric@Jet@@QAE@ABV01@@Z")(copyStorage, def);
    trace.Add(chunks.block->refs);
    trace.Add(copy->GetPosition());
    destroy(copy);
    AutoReferenceArray<InfluenceVertex> output;
    output.block = decltype(output)::Make(1);
    def->GetInfluenceVertices(0, 0, 0, output);
    trace.Add(output.Count());

    alignas(ParticleBone) unsigned char boneStorage[sizeof(ParticleBone)]{};
    auto* root = Proc<Particle*(__thiscall*)(void*)>(dll, "??0ParticleBone@Jet@@QAE@XZ")(boneStorage);
    root->SetName(name);
    root->SetReferenceFrame({1, 3, 6}, rotation);
    root->Add(::new (Alloc::New(sizeof(AttachmentPoint))) AttachmentPoint(child, name));
    alignas(InfluenceMesh) unsigned char meshStorage[sizeof(InfluenceMesh)]{};
    auto* mesh = Proc<InfluenceMesh*(__thiscall*)(void*)>(dll, "??0InfluenceMesh@Jet@@QAE@XZ")(meshStorage);
    Proc<void(*)(InfluenceMesh*, unsigned, unsigned)>(dll, "?CreateInfluenceBoneArray@InfluenceMesh@Jet@@QAAXII@Z")(mesh, 1, 1);
    Proc<void(*)(InfluenceBone*, const PString&)>(dll, "?SetName@InfluenceBone@Jet@@QAAXABVPString@2@@Z")(mesh->bones, name);
    InfluenceChunk influence;
    influence.chunkIndex = 42;
    influence.vertices.block = decltype(influence.vertices)::Make(1);
    influence.vertices.Data()[0] = {5, 0.25f, {1, 3, 4}};
    Proc<bool(__thiscall*)(InfluenceMesh*, unsigned, unsigned, const InfluenceChunk*)>(dll,
        "?AddInfluenceChunk@InfluenceMesh@Jet@@QAE_NIIPBUInfluenceChunk@2@@Z")(mesh, 0, 0, &influence);
    ReferencePointList points;
    for (int i = 0; i < 5; ++i) {
        ReferencePoint point;
        point.name = name;
        point.position = {float(i), -1, 4};
        point.orientation = rotation;
        points.Add(point);
    }
    auto initBones = Proc<bool(*)(Base*, const Vector3&, const Quaternion&, const OrientedBox&, MeshChunks,
                                  MeshMaterials, const Particle*, const InfluenceMesh*, const ReferencePointList&)>(dll,
        "?Init@GeometryDefinitionGeneric@Jet@@QAA_NABVVector3@2@ABVQuaternion@2@ABVOrientedBox@2@V?$AutoReferenceArray@V?$AutoReference@VGeometryChunk@Jet@@@Jet@@@2@V?$AutoReferenceArray@V?$AutoReference@VMaterial@Jet@@@Jet@@@2@PBVParticle@2@PBVInfluenceMesh@2@ABV?$DynamicArray@VReferencePoint@Jet@@$02U?$Less@VReferencePoint@Jet@@V12@@2@@2@@Z");
    Check(initBones(def, pos, rotation, box, chunks, materials, root, mesh, points), "bone map");
    Check(def->GetNumBones() == 1 && def->GetNumAttachments() == 6, "particle extraction");
    trace.Text(def->GetBoneName(0).Text());
    trace.Text(def->GetBoneParentName(0).Text());
    trace.Add(def->GetBonePosition(0));
    trace.Add(def->GetBoneOrientation(0));
    trace.Add(def->GetNumBoneChunks(0, 0));
    trace.Add(def->GetInfluenceGeomChunk(0, 0, 0));
    def->GetInfluenceVertices(0, 0, 0, output);
    Check(output.Count() == 1, "influence block");
    trace.Add(output.Data()[0]);
    trace.Add(output.block->refs);
    def->GetInfluenceVertices(0, 1, 0, output);
    trace.Add(output.Count());
    for (unsigned i = 0; i < def->GetNumAttachments(); ++i) {
        trace.Text(def->GetAttachmentName(i).Text());
        trace.Text(def->GetAttachmentParent(i).Text());
        trace.Add(def->GetAttachmentOrientation(i));
        trace.Add(def->GetAttachmentPosition(i));
    }
    destroy(def);
    Check(chunks.block->refs == 1 && materials.block->refs == 1, "definition releases arrays");
    Proc<Destroy>(dll, "??1InfluenceMesh@Jet@@UAE@XZ")(mesh);
    Proc<Destroy>(dll, "??1ParticleBone@Jet@@UAE@XZ")(root);
    Proc<Destroy>(render, "??1GenericGeometryChunkSingleStream@Jet@@MAE@XZ")(chunk);
    type->ReleaseReference();
    Proc<Destroy>(render, "??_DNullMaterial@Jet@@QAEXXZ")(material);
}
}

int main(int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    Check(SetDllDirectoryA(dir.c_str()) != 0, "fixture directory");
    auto retail = LoadLibraryA((dir + "\\Render3DFoundation_7c_orig.dll").c_str());
    auto local = LoadLibraryA((dir + "\\Render3DFoundation_7c.dll").c_str());
    Check(retail && local && retail != local, "load both Foundation builds");
    ResourceSystem system;
    Proc<void(*)(ResourceSystem*)>(GetModuleHandleA("KernelResource_7c.dll"), "?InitRS@Resource@Jet@@CAXPAVResourceSystem@2@@Z")(&system);
    char path[MAX_PATH];
    Check(GetTempFileNameA(dir.c_str(), "msh", 0, path) != 0, "mesh fixture");
    Trace expected, actual;
    TestFiles(retail, expected, path);
    TestFiles(local, actual, path);
    DeleteFileA(path);
    Check(expected.data == actual.data, "padded files and marks");
    TestGeometry(retail, expected);
    TestGeometry(local, actual);
    Check(expected.data == actual.data, "geometry, influences and material state");
    std::printf("MeshData: %zu bytes compared, 0 mismatches\n", actual.data.size());
}
