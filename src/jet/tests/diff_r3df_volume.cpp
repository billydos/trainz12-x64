#include "../graphics/Render3DFoundation_7c/VolumeMesh.h"
#include "../graphics/Render3DFoundation_7c/ShadowPass.h"

#include <jet/Render3DCoreCamera.h>
#include <jet/VertexFormats.h>

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
using namespace Jet;
using Mesh = VolumeMesh;
using Geom = ShadowVolumeGeom;
using Indices = Array<unsigned short, 128>;
unsigned checks;

void Check(bool ok, const char* label)
{
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s (check %u)\n", label, checks);
        std::exit(1);
    }
}

template <class T>
T Proc(HMODULE module, const char* name)
{
    auto proc = GetProcAddress(module, name);
    Check(proc != nullptr, name);
    return reinterpret_cast<T>(proc);
}

struct Kernel {
    OS os{"volume", "", nullptr, nullptr};
    HMODULE render = GetModuleHandleA("RenderSystem_7c.dll");
    alignas(void*) unsigned char storage[0xe8]{};
    RenderKernel* kernel;

    Kernel()
    {
        os.GetOptions()->ProcessRaw("-NullRender -noHWShadow -noVolumeShadows");
        using Make = RenderKernel*(__thiscall*)(void*, SceneGraph*, float);
        kernel = Proc<Make>(render, "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z")(storage, nullptr, 0);
        Check(VCall<bool>(kernel, 0x14, &os, nullptr), "null renderer");
    }
    ~Kernel() { Proc<void(__thiscall*)(RenderKernel*)>(render, "??1RenderKernel@Jet@@UAE@XZ")(kernel); }
};

struct Api {
    HMODULE module;
    using Make = Mesh*(__thiscall*)(void*, RenderKernel*, ShadowType, AnimatedShadow);
    using Copy = Mesh*(__thiscall*)(void*, const Mesh&);
    using Assign = Mesh&(__thiscall*)(Mesh*, const Mesh&);
    using SetData = void(__cdecl*)(Mesh*, bool, const Vector3&, const Sphere&, const Vector3&, StaticBufferData*, float, float);
    using Render = void(__cdecl*)(Mesh*, Display*, ViewPort&, Matrix4&, const Geom*);
    using Bounds = Rect*(__cdecl*)(const Mesh*, Rect*, ViewPort&, bool);
    using Init = void(__cdecl*)(Geom*, RenderKernel*, Vector3*, int, ShadowInfluenceData*, unsigned short*, int,
                                Vector3*, int, AnimatedShadow, bool, bool);
    using Calc = void(__cdecl*)(Geom*, Mesh&, const Sphere&, const Vector3&, const Vector3&, float, float, bool, bool);

    Make make = Proc<Make>(module, "??0VolumeMesh@Jet@@QAE@PAVRenderKernel@1@W4ShadowType@1@W4AnimatedShadow@1@@Z");
    Copy copy = Proc<Copy>(module, "??0VolumeMesh@Jet@@QAE@ABV01@@Z");
    Assign assign = Proc<Assign>(module, "??4VolumeMesh@Jet@@QAEAAV01@ABV01@@Z");
    void(__thiscall* destroy)(Mesh*) = Proc<decltype(destroy)>(module, "??1VolumeMesh@Jet@@QAE@XZ");
    ShadowType(__cdecl* type)(const Mesh*) = Proc<decltype(type)>(module, "?GetShadowType@VolumeMesh@Jet@@QBA?AW4ShadowType@2@XZ");
    SetData set = Proc<SetData>(module, "?SetRenderData@VolumeMesh@Jet@@QAAX_NABVVector3@2@ABVSphere@2@1PAUStaticBufferData@2@MM@Z");
    void(__cdecl* use)(Mesh*, bool) = Proc<decltype(use)>(module, "?UseAlgorithm@VolumeMesh@Jet@@QAAX_N@Z");
    void(__cdecl* clear)(Mesh*) = Proc<decltype(clear)>(module, "?ClearIndexDataValid@VolumeMesh@Jet@@QAAXXZ");
    bool(__cdecl* valid)(const Mesh*, bool) = Proc<decltype(valid)>(module, "?GetRenderDataValid@VolumeMesh@Jet@@QBA_N_N@Z");
    Indices&(__cdecl* indices)(Mesh*, bool) = Proc<decltype(indices)>(module, "?GetIndexArray@VolumeMesh@Jet@@QAAAAV?$Array@G$0IA@@2@_N@Z");
    const Indices&(__cdecl* read)(const Mesh*, bool) = Proc<decltype(read)>(module, "?GetIndexArray@VolumeMesh@Jet@@QBAABV?$Array@G$0IA@@2@_N@Z");
    bool(__cdecl* clip)(Mesh*, const Plane&) = Proc<decltype(clip)>(module, "?Clip@VolumeMesh@Jet@@IAA_NABVPlane@2@@Z");
    Bounds bounds = Proc<Bounds>(module, "?CalculateSphereSize@VolumeMesh@Jet@@IBA?AURect@2@AAVViewPort@2@_N@Z");
    Render render = Proc<Render>(module, "?Render@VolumeMesh@Jet@@QAAXPAVDisplay@2@AAVViewPort@2@AAVMatrix4@2@PBVShadowVolumeGeom@2@@Z");
    Init init = Proc<Init>(module, "?Init@ShadowVolumeGeom@Jet@@QAAXPAVRenderKernel@2@PAVVector3@2@HPAUShadowInfluenceData@2@PAGH1HW4AnimatedShadow@2@_N5@Z");
    Calc calc = Proc<Calc>(module, "?CalcShadowVolume@ShadowVolumeGeom@Jet@@QAAXAAVVolumeMesh@2@ABVSphere@2@ABVVector3@2@2MM_N3@Z");

    int* count = Proc<int*>(module, "?numberVolumeMeshes@VolumeMesh@Jet@@0HA");
    ShadowProgramStore** store = Proc<decltype(store)>(module, "?singleton@ShadowProgramStore@Jet@@1PAV12@A");
    int* numVerts = Proc<int*>(module, "?numClippedVerts@VolumeMesh@Jet@@0HA");
    int* numFaces = Proc<int*>(module, "?numClippedFaces@VolumeMesh@Jet@@0HA");
    StaticShadowArray<Vector3>* vertices = Proc<decltype(vertices)>(module, "?clippedVerts@VolumeMesh@Jet@@0V?$StaticShadowArray@VVector3@Jet@@@2@A");
    StaticShadowArray<SVFace>* faces = Proc<decltype(faces)>(module, "?clippedFaces@VolumeMesh@Jet@@0V?$StaticShadowArray@USVFace@Jet@@@2@A");
    StaticShadowArray<char>* sides = Proc<decltype(sides)>(module, "?vertClip@VolumeMesh@Jet@@0V?$StaticShadowArray@D@2@A");
    PackedVertexPC** pool = Proc<decltype(pool)>(module, "?vertexScratchArray@VolumeMesh@Jet@@0PAUPackedVertexPC@2@A");
    int* poolSize = Proc<int*>(module, "?vertexScratchPoolSize@VolumeMesh@Jet@@0HA");
    bool* twoSided = Proc<bool*>(module, "?twoSidedStencil@VolumeMesh@Jet@@0_NA");
};

struct Probe {
    const Api& api;
    alignas(Mesh) unsigned char storage[sizeof(Mesh)]{};
    unsigned guard = 0xaaff1234;
    Mesh* mesh;

    Probe(const Api& functions, RenderKernel* kernel, int type) : api(functions)
    {
        mesh = api.make(storage, kernel, ShadowType(type), AnimatedShadow(1));
        Check(mesh == reinterpret_cast<Mesh*>(storage) && api.type(mesh) == type, "mesh construction");
    }
    ~Probe()
    {
        api.destroy(mesh);
        Check(guard == 0xaaff1234, "volume object boundary");
    }
};

template <class T>
void Compare(const StaticShadowArray<T>& a, const StaticShadowArray<T>& b, int used, const char* label)
{
    Check(a.count == b.count && used <= a.count && !!a.data == !!b.data, label);
    if (used) Check(!std::memcmp(a.data, b.data, used * sizeof(T)), label);
}

void CompareMesh(const Mesh& a, const Mesh& b)
{
    Check(a.shadowType == b.shadowType && a.zPass == b.zPass && a.zPassValid == b.zPassValid
          && a.zFailValid == b.zFailValid, "mesh type and algorithm flags");
    Check(!std::memcmp(&a.buffer, &b.buffer, 0x58), "render data and program selection");
    Check(a.vertexCount == b.vertexCount && a.faceCount == b.faceCount && a.capVertexCount == b.capVertexCount
          && a.capCount == b.capCount, "software vertex/face counts");
    Compare(a.vertices, b.vertices, a.vertexCount, "volume vertices");
    Compare(a.faces, b.faces, a.faceCount, "volume faces");
    const auto compareIndices = [](const Indices& x, const Indices& y) {
        Check(x.count == y.count && x.capacity == y.capacity && !!x.data == !!y.data, "index allocation");
        if (x.count) Check(!std::memcmp(x.data, y.data, x.count * sizeof(unsigned short)), "index content");
    };
    compareIndices(a.zPassIndices, b.zPassIndices);
    compareIndices(a.zFailIndices, b.zFailIndices);
}

void CompareClip(const Probe& a, const Probe& b, const Plane& plane)
{
    const bool visible = a.api.clip(a.mesh, plane);
    Check(visible == b.api.clip(b.mesh, plane), "plane crossing");
    Compare(*a.api.sides, *b.api.sides, a.mesh->vertexCount, "vertex classification");
    Check(*a.api.numVerts == *b.api.numVerts && *a.api.numFaces == *b.api.numFaces, "clipped counts");
    Compare(*a.api.vertices, *b.api.vertices, *a.api.numVerts, "clipped vertices");
    Compare(*a.api.faces, *b.api.faces, *a.api.numFaces, "clipped face winding");
}

void Geometry(const Probe& a, const Probe& b, RenderKernel* kernel, ViewPort& port)
{
    const Vector3 points[] = {{-1, 0, -3}, {1, -2, 1}, {2, 2, -2}, {0, 0, 2}};
    const unsigned short triangles[] = {0, 1, 2, 2, 1, 3, 0, 2, 3, 0, 3, 1};
    const Sphere bounds({1, -2, -4}, 2.5f);
    const PString name("VolumeMesh tetrahedron");
    alignas(Geom) unsigned char storage[2][sizeof(Geom)]{};
    Geom* objects[2];
    int index = 0;
    for (const Probe* probe : {&a, &b}) {
        const Api& api = probe->api;
        using Make = Geom*(__thiscall*)(void*, const PString&);
        auto* object = Proc<Make>(api.module, "??0ShadowVolumeGeom@Jet@@QAE@ABVPString@1@@Z")(storage[index], name);
        objects[index++] = object;
        auto* vertices = static_cast<Vector3*>(Alloc::New(sizeof(points)));
        auto* faces = static_cast<unsigned short*>(Alloc::New(sizeof(triangles)));
        std::memcpy(vertices, points, sizeof(points));
        std::memcpy(faces, triangles, sizeof(triangles));
        api.init(object, kernel, vertices, 4, nullptr, faces, 12, nullptr, 4, AnimatedShadow(1), false, true);
        api.calc(object, *probe->mesh, bounds, {0, 0, 1}, {0, 0, -1}, -4, 6, true, true);
    }
    CompareMesh(*a.mesh, *b.mesh);
    Check(a.mesh->faceCount && a.mesh->vertexCount, "generated tetrahedron shadow");
    CompareClip(a, b, Plane({0, 0, 1}, 0));
    CompareClip(a, b, Plane({0.6f, -0.8f, 0}, 0.125f));
    CompareClip(a, b, Plane({0, 1, 0}, 100));

    // Exercise every odd vertex of a straddling face and the coplanar classification.
    for (auto* mesh : {a.mesh, b.mesh}) {
        mesh->vertexCount = mesh->vertices.count = 4;
        mesh->faceCount = mesh->faces.count = 4;
        mesh->capCount = 1;
        std::memcpy(mesh->vertices.data, points, sizeof(points));
        std::memcpy(mesh->faces.data, triangles, sizeof(triangles));
    }
    for (int mask = 0; mask < 16; ++mask) {
        for (int i = 0; i < 4; ++i)
            a.mesh->vertices.data[i].z = b.mesh->vertices.data[i].z = mask & (1 << i) ? 2.0f : -2.0f;
        CompareClip(a, b, Plane({0, 0, 1}, 0));
    }
    CompareClip(a, b, Plane({1, 0, 0}, 0));

    Display* display = kernel->GetDisplay();
    Matrix4 matrix{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    for (int mode = 0; mode < 4; ++mode) {
        index = 0;
        for (const Probe* probe : {&a, &b}) {
            *probe->api.twoSided = (mode & 1) != 0;
            probe->api.use(probe->mesh, (mode & 2) != 0);
            probe->mesh->vertices.data[0].z = mode ? -2.0f : 2.0f;
            probe->api.render(probe->mesh, display, port, matrix, objects[index++]);
        }
        Check(*a.api.poolSize > 0 && *a.api.poolSize == *b.api.poolSize, "scratch pool growth");
        Check(!std::memcmp(*a.api.pool, *b.api.pool, *a.api.poolSize * sizeof(PackedVertexPC)), "packed draw vertices");
    }
    for (Geom* object : objects) {
        using Destroy = void*(__thiscall*)(Geom*, unsigned);
        (*reinterpret_cast<Destroy**>(object))[1](object, 0);
    }
}

void Mutations(const Probe& a, const Probe& b, ViewPort& port)
{
    for (bool pass : {true, false}) {
        for (const Probe* probe : {&a, &b}) {
            auto& indices = probe->api.indices(probe->mesh, pass);
            Check(&indices == &probe->api.read(probe->mesh, pass), "mutable and const index array");
            for (int i = 0; i < (pass ? 131 : 9); ++i) indices.Add(static_cast<unsigned short>(i * 3));
            probe->api.set(probe->mesh, pass, {4, 2, -1}, Sphere({1, 2, 3}, 2), {-1, 0, 0}, nullptr, 7, 11);
            Check(probe->api.valid(probe->mesh, pass), "valid selection");
            probe->api.use(probe->mesh, !pass);
        }
        CompareMesh(*a.mesh, *b.mesh);
    }
    a.api.clear(a.mesh);
    b.api.clear(b.mesh);
    CompareMesh(*a.mesh, *b.mesh);
    const Vector3 directions[] = {{0, 0, -1}, {0, 1, 0}, {-0.6f, 0, -0.8f}, {0.12f, -0.05f, 0.991f}};
    for (const Vector3& direction : directions) {
        for (int i = -12; i <= 12; ++i) {
            const Sphere sphere({0.21f * i, -0.33f, i * 0.625f}, 1.25f);
            for (const Probe* probe : {&a, &b}) {
                probe->mesh->height = i & 1 ? -2.1f : -100.0f;
                probe->api.set(probe->mesh, false, {4, 3, 2}, sphere, direction, nullptr, -7, 6.5f);
            }
            for (bool extrude : {false, true}) {
                Rect expected, actual;
                Check(a.api.bounds(a.mesh, &expected, port, extrude) == &expected
                      && b.api.bounds(b.mesh, &actual, port, extrude) == &actual, "scissor result pointer");
                Check(!std::memcmp(&expected, &actual, sizeof(Rect)), "projected and clipped bounds");
            }
        }
    }
}

void Switches(const Api& retail, const Api& local)
{
    struct Flag { const char* set; const char* get; };
    const Flag flags[] = {
        {"?ShowShadowVolumes@VolumeMesh@Jet@@SAX_N@Z", "?GetShowShadowVolumes@VolumeMesh@Jet@@SA_NXZ"},
        {"?SetCumulativeVolumes@VolumeMesh@Jet@@SAX_N@Z", "?GetCumulativeVolumes@VolumeMesh@Jet@@SA_NXZ"},
        {"?SetWireframeVolumes@VolumeMesh@Jet@@SAX_N@Z", "?GetWireframeVolumes@VolumeMesh@Jet@@SA_NXZ"},
        {"?SetScissorTestMode@VolumeMesh@Jet@@SAX_N@Z", "?GetScissorTestMode@VolumeMesh@Jet@@SA_NXZ"},
        {"?SetShowScissorArea@VolumeMesh@Jet@@SAX_N@Z", "?GetShowScissorArea@VolumeMesh@Jet@@SA_NXZ"}
    };
    for (const auto& flag : flags) {
        using Set = void(__cdecl*)(bool);
        using Get = bool(__cdecl*)();
        auto original = Proc<Get>(retail.module, flag.get), rebuilt = Proc<Get>(local.module, flag.get);
        Check(original() == rebuilt(), flag.get);
        for (bool value : {false, true}) {
            Proc<Set>(local.module, flag.set)(value);
            Proc<Set>(retail.module, flag.set)(value);
            Check(original() == value && rebuilt() == value, flag.set);
        }
    }
}

void Copies(const Probe& a, const Probe& b, RenderKernel* kernel)
{
    Probe first(a.api, kernel, 1), second(b.api, kernel, 1);
    for (const Probe* probe : {&first, &second}) {
        probe->mesh->vertices.Resize(4);
        probe->mesh->faces.Resize(4);
        std::memset(probe->mesh->vertices.data, 0x45, 4 * sizeof(Vector3));
    }
    Check(&a.api.assign(first.mesh, *a.mesh) == first.mesh && &b.api.assign(second.mesh, *b.mesh) == second.mesh,
          "assignment result");
    CompareMesh(*first.mesh, *second.mesh);
    Check(second.mesh->vertices.data != b.mesh->vertices.data && second.mesh->zPassIndices.data != b.mesh->zPassIndices.data,
          "separate software storage and copied indices");
    a.api.assign(first.mesh, *first.mesh);
    b.api.assign(second.mesh, *second.mesh);
    CompareMesh(*first.mesh, *second.mesh);

    // Retail does not acquire a store or mesh reference on copy. Balance its destructor explicitly.
    auto checkOwners = [&] {
        for (const Api* api : {&a.api, &b.api})
            Check(*api->count == 2 && *api->store && (*api->store)->GetReferenceCount() == 2,
                  "only the two constructed meshes own the program store");
    };
    checkOwners();
    alignas(Mesh) unsigned char storage[2][sizeof(Mesh)]{};
    Mesh* left = a.api.copy(storage[0], *a.mesh);
    Mesh* right = b.api.copy(storage[1], *b.mesh);
    checkOwners();
    Check(left->vertices.data == nullptr && right->vertices.data == nullptr && !left->faces.data && !right->faces.data,
          "copy leaves software descriptors alone");
    Check(left->faceCount == right->faceCount && left->vertexCount == right->vertexCount, "copy retains counts");
    left->faceCount = right->faceCount = left->vertexCount = right->vertexCount = 0;
    CompareMesh(*left, *right);
    Check(right->zFailIndices.data != b.mesh->zFailIndices.data, "copied index ownership");
    for (const Api* api : {&a.api, &b.api}) {
        Proc<void(__cdecl*)()>(api->module, "?Reference@ShadowProgramStore@Jet@@SAXXZ")();
        ++*api->count;
    }
    a.api.destroy(left);
    b.api.destroy(right);
    checkOwners();
}

}

int main(int argc, char** argv)
{
    static_assert(sizeof(void*) == 4);
    if (argc < 2) return 2;
    Check(SetDllDirectoryA(argv[1]) != 0, "fixture directory");
    const std::string dir = std::string(argv[1]) + "\\";
    const Api retail{LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str())};
    const Api local{LoadLibraryA((dir + "Render3DFoundation_7c.dll").c_str())};
    Check(retail.make != local.make && retail.clip != local.clip && retail.count != local.count, "separate implementations");
    Kernel fixture;
    Camera camera(1, 1.25f, 2);
    ViewPort port(&camera, {3, 7, 639, 481}, nullptr);
    Switches(retail, local);
    {
        Probe a(retail, fixture.kernel, 3), b(local, fixture.kernel, 3);
        Check(*retail.count == 1 && *local.count == 1, "first mesh");
        CompareMesh(*a.mesh, *b.mesh);
        Mutations(a, b, port);
        Geometry(a, b, fixture.kernel, port);
        Copies(a, b, fixture.kernel);
    }
    Check(!*retail.store && !*local.store, "last mesh releases the program store");
    Check(!*retail.count && !*local.count && !*retail.pool && !*local.pool && !*retail.poolSize && !*local.poolSize,
          "last mesh releases scratch vertices");
    std::printf("VolumeMesh: %u checks, 0 mismatches\n", checks);
}
