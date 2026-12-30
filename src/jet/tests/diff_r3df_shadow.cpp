#include "../graphics/Render3DFoundation_7c/ShadowVolumeGeom.h"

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
using Geom = ShadowVolumeGeom;
using Mapping = StaticShadowArray<SVFaceEdge>;
using Destructor = void(__thiscall*)(void*);
using Operation = void(__cdecl*)(Geom*);
using Triangle = void(__cdecl*)(Geom*, const Vector3&, const Vector3&, const Vector3&, Vector3&);
using Extension = void(__cdecl*)(Geom*, const Vector3&, const Vector3&, Vector3&, float);
using Visibility = void(__cdecl*)(Geom*, bool, int, const Vector3&, const Vector3&);
using Init = void(__cdecl*)(Geom*, RenderKernel*, Vector3*, int, ShadowInfluenceData*, unsigned short*, int,
                           Vector3*, int, AnimatedShadow, bool, bool);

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
        auto result = Proc<Function>(module, name);
        if (original) Check(result != Proc<Function>(original, name), name);
        return result;
    }

    Triangle triangle = Resolve<Triangle>("?CalcTriNormalNotUnitLength@ShadowVolumeGeom@Jet@@IAAXABVVector3@2@00AAV32@@Z");
    Extension extend = Resolve<Extension>("?CalcExtensionVec@ShadowVolumeGeom@Jet@@IAAXABVVector3@2@0AAV32@M@Z");
    Operation origin = Resolve<Operation>("?CalcOrigin@ShadowVolumeGeom@Jet@@IAAXXZ");
    Operation normals = Resolve<Operation>("?CalcFaceNormals@ShadowVolumeGeom@Jet@@IAAXXZ");
    Visibility visibility = Resolve<Visibility>("?CalcFaceVisFlags@ShadowVolumeGeom@Jet@@IAAX_NHABVVector3@2@1@Z");
    void(__cdecl* reset)(Geom*, int) =
        Resolve<decltype(reset)>("?ResetVolumeOrigExtIndexArray@ShadowVolumeGeom@Jet@@IAAXH@Z");
    Operation begin = Resolve<Operation>("?BeginEdgeConstruction@ShadowVolumeGeom@Jet@@IAAXXZ");
    int(__cdecl* add)(Geom*, unsigned short, unsigned short, int, bool) =
        Resolve<decltype(add)>("?AddUniqueEdge@ShadowVolumeGeom@Jet@@IAAHGGH_N@Z");
    Operation end = Resolve<Operation>("?EndEdgeConstruction@ShadowVolumeGeom@Jet@@IAAXXZ");
    void(__cdecl* construct)(Geom*, Mapping*) =
        Resolve<decltype(construct)>("?ConstructEdgeList@ShadowVolumeGeom@Jet@@IAAXPAV?$StaticShadowArray@USVFaceEdge@Jet@@@2@@Z");
    const PString&(__cdecl* name)(const Geom*) =
        Resolve<decltype(name)>("?GetShadowName@ShadowVolumeGeom@Jet@@QBAABVPString@2@XZ");
    AnimatedShadow(__cdecl* animation)(const Geom*) =
        Resolve<decltype(animation)>("?GetAnimatedShadowType@ShadowVolumeGeom@Jet@@QBA?AW4AnimatedShadow@2@XZ");
    ShadowInfluenceMesh*(__cdecl* influence)(const Geom*) =
        Resolve<decltype(influence)>("?GetInfluenceMesh@ShadowVolumeGeom@Jet@@QBAPAVShadowInfluenceMesh@2@XZ");
    void(__cdecl* setHeight)(Geom*, float) = Resolve<decltype(setHeight)>("?SetHeight@ShadowVolumeGeom@Jet@@QAAXM@Z");
    float(__cdecl* height)(const Geom*) = Resolve<decltype(height)>("?GetHeight@ShadowVolumeGeom@Jet@@QBAMXZ");
    void(__cdecl* setForce)(Geom*, bool) = Resolve<decltype(setForce)>("?SetForceZFail@ShadowVolumeGeom@Jet@@QAAX_N@Z");
    bool(__cdecl* force)(const Geom*) = Resolve<decltype(force)>("?GetForceZFail@ShadowVolumeGeom@Jet@@QBA_NXZ");
    StaticShadowArray<unsigned char>* flags =
        Resolve<decltype(flags)>("?faceVisFlags@ShadowVolumeGeom@Jet@@1V?$StaticShadowArray@E@2@A");
    StaticShadowArray<SVOrigExtIndices>* indices =
        Resolve<decltype(indices)>("?volumeOrigExtIndices@ShadowVolumeGeom@Jet@@1V?$StaticShadowArray@USVOrigExtIndices@Jet@@@2@A");
    StaticShadowArray<SVEdge>* temp =
        Resolve<decltype(temp)>("?tempEdges@ShadowVolumeGeom@Jet@@1V?$StaticShadowArray@USVEdge@Jet@@@2@A");
    int* unique = Resolve<int*>("?numUniqueEdges@ShadowVolumeGeom@Jet@@1HA");
};

struct Fixture {
    HMODULE original;
    HMODULE standard = GetModuleHandleA("KernelStandard_7c.dll");
    HMODULE render = GetModuleHandleA("RenderSystem_7c.dll");
    alignas(void*) unsigned char osStorage[sizeof(OS)]{};
    alignas(void*) unsigned char kernelStorage[0xe8]{};
    RenderKernel* kernel;
    void*(__cdecl* allocate)(unsigned) = Proc<decltype(allocate)>(standard, "?New@Alloc@Jet@@SAPAXI@Z");
    Init init = Proc<Init>(original, "?Init@ShadowVolumeGeom@Jet@@QAAXPAVRenderKernel@2@PAVVector3@2@HPAUShadowInfluenceData@2@PAGH1HW4AnimatedShadow@2@_N5@Z");
    const PString& name = Proc<const PString&(__cdecl*)(int)>(render,
        "?GetDefaultVertexItemName@VertexType@Jet@@SAABVPString@2@W4VertexItemType@2@@Z")(1);

    explicit Fixture(HMODULE module) : original(module)
    {
        using MakeOS = OS*(__thiscall*)(void*, const char*, const char*, void*, HWND);
        OS* os = Proc<MakeOS>(standard, "??0OS@Jet@@QAE@PBD0PAXPAUHWND__@@@Z")(osStorage, "shadow", "", nullptr, nullptr);
        auto* options = Proc<Options*(__cdecl*)(const OS*)>(standard, "?GetOptions@OS@Jet@@QBAPAVOptions@2@XZ")(os);
        Proc<void(__cdecl*)(Options*, const char*)>(standard, "?ProcessRaw@Options@Jet@@QAAXPBD@Z")(
            options, "-NullRender -noHWShadow -noVolumeShadows");
        using MakeKernel = RenderKernel*(__thiscall*)(void*, void*, float);
        kernel = Proc<MakeKernel>(render, "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z")(kernelStorage, nullptr, 0.0f);
        auto* slots = *reinterpret_cast<FARPROC**>(kernel);
        Check(slots == Proc<FARPROC*>(render, "??_7RenderKernel@Jet@@6BTask@1@@"), "render kernel vptr");
        Check(slots[5] == Proc<FARPROC>(render, "?Init@RenderKernel@Jet@@UAA_NPAVOS@2@PAVDisplaySelector@2@@Z"),
              "render kernel Init slot");
        using InitKernel = bool(__cdecl*)(RenderKernel*, OS*, void*);
        Check(reinterpret_cast<InitKernel>(slots[5])(kernel, os, nullptr), "null renderer");
        Proc<void(__cdecl*)(RenderKernel*)>(original, "?CheckSupport@ShadowTypes@Jet@@SAXPAVRenderKernel@2@@Z")(kernel);
        Check(!Proc<bool(__cdecl*)(RenderKernel*)>(original,
              "?GetShadowVertexProgramSupport@ShadowTypes@Jet@@SA_NPAVRenderKernel@2@@Z")(kernel), "software shadows");
    }

    ~Fixture()
    {
        Proc<Destructor>(render, "??1RenderKernel@Jet@@UAE@XZ")(kernel);
        Proc<Destructor>(standard, "??1OS@Jet@@QAE@XZ")(osStorage);
    }
};

struct ShadowProbe {
    const Api& api;
    alignas(Geom) unsigned char storage[sizeof(Geom)]{};
    unsigned guard = 0xabcdef01;
    Geom* object;
    FARPROC* slots;

    ShadowProbe(const Fixture& fixture, const Api& functions) : api(functions)
    {
        using Make = Geom*(__thiscall*)(void*, const PString&);
        object = Proc<Make>(fixture.original, "??0ShadowVolumeGeom@Jet@@QAE@ABVPString@1@@Z")(storage, fixture.name);
        Check(static_cast<void*>(object) == storage && guard == 0xabcdef01, "geometry constructor");
        slots = *reinterpret_cast<FARPROC**>(object);
        Check(slots == Proc<FARPROC*>(fixture.original, "??_7ShadowVolumeGeom@Jet@@6B@"), "geometry vptr");
        const auto base = reinterpret_cast<uintptr_t>(fixture.original);
        Check(reinterpret_cast<uintptr_t>(slots[0]) == base + 0x310f8, "DeleteThis thunk");
        Check(reinterpret_cast<uintptr_t>(slots[1]) == base + 0x27f50, "deleting destructor");
        Check(&api.name(object) == &object->name && api.name(object).node == fixture.name.node, "shadow name");
        Check(api.influence(object) == nullptr && api.animation(object) == 0, "initial animation");
    }

    ~ShadowProbe()
    {
        Check(*reinterpret_cast<FARPROC**>(object) == slots && guard == 0xabcdef01, "geometry boundary and vptr");
        using Destroy = void*(__thiscall*)(Geom*, unsigned);
        Check(reinterpret_cast<Destroy>(slots[1])(object, 0) == storage && guard == 0xabcdef01, "geometry destructor");
    }

    Vector3* InitMesh(const Fixture& fixture, const std::vector<Vector3>& input,
                      const std::vector<unsigned short>& triangles, bool forward)
    {
        const unsigned vertexBytes = input.size() * sizeof(Vector3);
        const unsigned indexBytes = triangles.size() * sizeof(unsigned short);
        auto* vertices = static_cast<Vector3*>(fixture.allocate(vertexBytes));
        auto* indices = static_cast<unsigned short*>(fixture.allocate(indexBytes));
        std::memcpy(vertices, input.data(), vertexBytes);
        std::memcpy(indices, triangles.data(), indexBytes);
        const int count = static_cast<int>(triangles.size() / 3);
        fixture.init(object, fixture.kernel, vertices, static_cast<int>(input.size()), nullptr, indices,
                     static_cast<int>(triangles.size()), nullptr, count, static_cast<AnimatedShadow>(1), !forward, forward);
        Check(api.animation(object) == 1 && api.force(object) == !forward, "software Init");
        Check(object->vertices.data == vertices && object->vertices.count == static_cast<int>(input.size()),
              "retained input vertices");
        Check(object->faces.count == count && object->normals.count == count, "face and normal arrays");
        return vertices;
    }
};

void Compare(const Vector3& expected, const Vector3& actual, const char* label)
{
    Check(!std::memcmp(&expected, &actual, sizeof(Vector3)), label);
}

void CheckMath(const ShadowProbe& geometry, Vector3 first, Vector3 second, Vector3 third, float distance,
               Vector3& normal, Vector3& extension)
{
    const auto& api = geometry.api;
    api.triangle(geometry.object, first, second, third, normal);
    api.extend(geometry.object, first, second, extension, distance);
    api.triangle(geometry.object, first, second, third, third);
    Compare(normal, third, "aliased triangle");
    api.extend(geometry.object, first, second, first, distance);
    Compare(extension, first, "aliased extension");
}

void CheckLeaves(const Fixture& fixture, const Api& retail, const Api& local, int rounds)
{
    ShadowProbe original(fixture, retail), replacement(fixture, local);
    for (ShadowProbe* geometry : {&original, &replacement}) {
        using MakeInfluence = ShadowInfluenceMesh*(__thiscall*)(void*);
        auto* mesh = Proc<MakeInfluence>(fixture.original, "??0ShadowInfluenceMesh@Jet@@QAE@XZ")(fixture.allocate(0x14));
        Proc<void(__cdecl*)(Geom*, ShadowInfluenceMesh*)>(fixture.original,
            "?SetInfluenceMesh@ShadowVolumeGeom@Jet@@QAAXPAVShadowInfluenceMesh@2@@Z")(geometry->object, mesh);
        Check(geometry->api.influence(geometry->object) == mesh, "influence pointer");
        geometry->api.origin(geometry->object);
        geometry->api.normals(geometry->object);
        geometry->api.construct(geometry->object, nullptr);
    }
    Compare(original.object->origin, replacement.object->origin, "empty origin");
    std::mt19937 random(61388);
    std::uniform_real_distribution<float> number(-700.0f, 700.0f);
    const auto vector = [&] { return Vector3{number(random), number(random), number(random)}; };
    const auto compareMath = [&](Vector3 first, Vector3 second, Vector3 third, float scale) {
        Vector3 normal, extension, otherNormal, otherExtension;
        CheckMath(original, first, second, third, scale, normal, extension);
        CheckMath(replacement, first, second, third, scale, otherNormal, otherExtension);
        Compare(normal, otherNormal, "triangle normal");
        Compare(extension, otherExtension, "extension vector");
        retail.setHeight(original.object, scale);
        local.setHeight(replacement.object, scale);
        Check(std::bit_cast<unsigned>(retail.height(original.object)) == std::bit_cast<unsigned>(local.height(replacement.object))
              && !std::memcmp(&original.object->height, &replacement.object->height, sizeof(float)), "height bits");
        retail.setForce(original.object, scale < 0);
        local.setForce(replacement.object, scale < 0);
        Check(retail.force(original.object) == local.force(replacement.object)
              && original.object->forceZFail == replacement.object->forceZFail, "force Z fail");
    };
    compareMath({1, 2, 3}, {1, 2, 3}, {5, 6, 7}, -0.0f);
    compareMath({-0.0f, 0, 0}, {0, 2, 0}, {0, 0, -3}, -7.5f);
    compareMath({0, 0, 0}, {1e-21f, -2e-21f, 4e-22f}, {1, 2, 3}, 1e15f);
    compareMath({0, 0, 0}, {3e24f, -2e26f, 1}, {4, 8, 2}, 10.0f);
    compareMath({0, 1, 2}, {std::bit_cast<float>(0x7fc00123u), 5, 6},
                {8, std::bit_cast<float>(0xffc00456u), 10}, 3.25f);
    for (int round = 0; round < rounds; ++round) compareMath(vector(), vector(), vector(), number(random));
}

void CompareEdges(const StaticShadowArray<SVEdge>& expected, const StaticShadowArray<SVEdge>& actual)
{
    Check(expected.count == actual.count && !!expected.data == !!actual.data, "edge allocation");
    for (int index = 0; index < expected.count; ++index) {
        const SVEdge& left = expected.data[index];
        const SVEdge& right = actual.data[index];
        Check(left.start == right.start && left.end == right.end && left.firstFace == right.firstFace
              && left.secondFace == right.secondFace && left.split == right.split, "edge winding and adjacency");
    }
}

std::vector<SVFaceEdge> MapEdges(const ShadowProbe& geometry)
{
    std::vector<SVFaceEdge> links(geometry.object->faces.count, SVFaceEdge{{-2, -2, -2}});
    alignas(Mapping) unsigned char storage[sizeof(Mapping)];
    auto* mapping = ::new (storage) Mapping;
    mapping->data = links.data();
    mapping->count = static_cast<int>(links.size());
    geometry.api.construct(geometry.object, mapping);
    return links;
}

void CheckEdges(const ShadowProbe& original, const ShadowProbe& replacement)
{
    const Api& retail = original.api;
    const Api& local = replacement.api;
    Geom* left = original.object;
    Geom* right = replacement.object;
    const auto mapping = MapEdges(original);
    const auto otherMapping = MapEdges(replacement);
    Check(!std::memcmp(mapping.data(), otherMapping.data(), mapping.size() * sizeof(SVFaceEdge)), "face edge mapping");
    CompareEdges(left->edges, right->edges);
    retail.begin(left);
    local.begin(right);
    CompareEdges(*retail.temp, *local.temp);
    for (int index = 0; index < left->faces.count; ++index) {
        const auto& face = left->faces.data[index].vertices;
        for (int corner = 0; corner < 3; ++corner) {
            const auto start = face[corner];
            const auto end = face[(corner + 1) % 3];
            const int expected = retail.add(left, start, end, index, true);
            Check(local.add(right, start, end, index, true) == expected, "unique edge index");
            Check(*retail.unique == *local.unique && left->splitCount == right->splitCount, "split counters");
        }
    }
    CompareEdges(*retail.temp, *local.temp);
    retail.end(left);
    local.end(right);
    Check(!*retail.unique && !*local.unique && !retail.temp->data && !local.temp->data, "edge scratch released");
    CompareEdges(left->edges, right->edges);
    retail.construct(left, nullptr);
    local.construct(right, nullptr);
    Check(left->splitCount == right->splitCount, "edge list splits");
    CompareEdges(left->edges, right->edges);
}

void CheckMesh(const Fixture& fixture, const Api& retail, const Api& local,
               const std::vector<unsigned short>& triangles, bool forward)
{
    ShadowProbe original(fixture, retail), replacement(fixture, local);
    const std::vector<Vector3> input{{0, 0, 0}, {3, 0, 0}, {0, 2, 0}, {0, 0, 4}, {1, 2, -3},
                                     {-2.25f, 4.8f, 0.2f}, {11.6f, -4.28f, -7.05f}};
    Vector3* first = original.InitMesh(fixture, input, triangles, forward);
    Vector3* second = replacement.InitMesh(fixture, input, triangles, forward);
    Geom* left = original.object;
    Geom* right = replacement.object;
    CheckEdges(original, replacement);
    const int count = left->faces.count;
    for (const Vector3& vertex : {input[0], Vector3{3.23f, -0.0007f, 7.41f}}) {
        first[0] = second[0] = vertex;
        retail.origin(left);
        local.origin(right);
        Compare(left->origin, right->origin, "animated origin");
        retail.normals(left);
        local.normals(right);
        for (int index = 0; index < count; ++index)
            Compare(left->normals.data[index], right->normals.data[index], "animated normal");
        const Vector3 lights[] = {{0, 0, 0}, {0, 0, 1}, {0, 0, -1}, {1.7f, -3, 2.1f},
                                  {std::bit_cast<float>(0x7fc00042u), 0, 0}};
        for (bool directional : {true, false}) {
            for (const Vector3& light : lights) {
                const Vector3 unused{5, -2, -6};
                const Vector3& position = directional ? unused : light;
                const Vector3& direction = directional ? light : unused;
                const int request = retail.flags->count >= count && directional ? count - 1 : count;
                auto* previous = local.flags->data;
                const int capacity = local.flags->count;
                retail.visibility(left, directional, request, position, direction);
                local.visibility(right, directional, request, position, direction);
                Check(retail.flags->count >= count && retail.flags->count == local.flags->count, "visibility capacity");
                if (request <= capacity) Check(local.flags->data == previous, "visibility buffer reused");
                Check(!std::memcmp(retail.flags->data, local.flags->data, retail.flags->count),
                      directional ? "directional flags" : "point flags");
            }
        }
    }
    for (int size : {0, 3, 17, 7, 17, 29}) {
        const int previous = local.indices->count;
        auto* address = local.indices->data;
        retail.reset(left, size);
        local.reset(right, size);
        Check(retail.indices->count == local.indices->count && local.indices->count >= size, "index capacity");
        if (size <= previous) Check(local.indices->data == address, "index buffer reused");
        for (int index = 0; index < local.indices->count; ++index)
            Check(retail.indices->data[index].index == local.indices->data[index].index, "original/extruded index");
    }
}

}

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: diff_r3df_shadow <fixture directory> [rounds]\n");
        return 2;
    }
    const int rounds = argc > 2 ? std::atoi(argv[2]) : 256;
    Check(rounds > 0 && SetDllDirectoryA(argv[1]), "fixture directory and rounds");
    const std::string dir = std::string(argv[1]) + "\\";
    HMODULE original = LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str());
    Check(original != nullptr, "load original");
    HMODULE rebuilt = LoadLibraryA((dir + "Render3DFoundation_7c.dll").c_str());
    Check(rebuilt && rebuilt != original, "load local");
    const Api retail{original, nullptr}, local{rebuilt, original};
    {
        Fixture fixture(original);
        Check(fixture.name.node != nullptr, "fixture string");
        const int references = fixture.name.node->refs;
        CheckLeaves(fixture, retail, local, rounds);
        CheckMesh(fixture, retail, local, {0, 1, 2, 2, 1, 3, 0, 2, 3, 0, 3, 1}, false);
        CheckMesh(fixture, retail, local, {0, 1, 2, 1, 0, 3, 0, 1, 4, 1, 0, 5, 2, 3, 4, 3, 3, 5}, true);
        CheckMesh(fixture, retail, local, {0, 1, 2, 1, 0, 3, 1, 0, 4}, false);
        Check(fixture.name.node->refs == references, "shadow name references released");
    }
    std::printf("ShadowVolumeGeom: %u checks, %d rounds, 0 mismatches\n", checks, rounds);
    return 0;
}
