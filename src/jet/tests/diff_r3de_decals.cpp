#include "../graphics/Render3DExtension_7c/Decal.h"

#include <jet/Render3DCoreCamera.h>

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
        std::fprintf(stderr, "Decal: %s\n", label);
        std::exit(1);
    }
}

template <class T>
T Proc(HMODULE module, const char* name)
{
    auto address = GetProcAddress(module, name);
    MEMORY_BASIC_INFORMATION info{};
    Check(address && VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) &&
              info.AllocationBase == module, name);
    return reinterpret_cast<T>(address);
}

// Observe the cache's state changes and draw order without creating a graphics device.
struct FormatDisplay {
    FARPROC* table;
    VertexType* type;
    char padding[0x54 - 2 * sizeof(void*)]{};
    unsigned char* state = storage;
    alignas(float) unsigned char storage[0xcc]{};
    unsigned draws = 0;
    unsigned transitions = 0;
    static void __cdecl Depth(FormatDisplay* d, int mode, unsigned on)
    {
        Check(mode == 2 && d->transitions == (on ? 3 : 0), "depth write order");
        ++d->transitions;
    }
    static void __cdecl Offset(FormatDisplay* d, float factor, float units)
    {
        Check(d->transitions == 1 && factor == -1 && units == -2, "polygon offset");
        ++d->transitions;
    }
    static void __cdecl Enable(FormatDisplay* d, DPolygonOffsetMode mode, bool on)
    {
        Check(static_cast<int>(mode) == 2 && d->transitions == (on ? 2 : 4), "offset toggle order");
        ++d->transitions;
    }
    static void __cdecl Draw(Material*, FormatDisplay* d, ViewPort*, GeometryChunk* chunk,
                             const DisplayLightPtrList* lights, const Matrix4* matrix, int pass)
    {
        Check(d->transitions == 3 && pass == -1 && matrix->m[0] == d->draws && lights->Count() == 17 &&
              chunk->GetOpacity() == 0.375f, "ordered cache draw");
        ++d->draws;
    }
    static VertexType* __cdecl Lookup(FormatDisplay* display, VertexTypeID id)
    {
        Check(id == display->type->GetVertexTypeID(), "position/normal format");
        return display->type;
    }
};

struct Kernel {
    char prefix[0x6c]{};
    RenderingCacheManager caches;
    FormatDisplay* display;
};
static_assert(offsetof(Kernel, display) == 0x7c);

struct Snapshot {
    std::vector<unsigned char> bytes;
    void Save(const void* p, unsigned n)
    {
        auto first = static_cast<const unsigned char*>(p);
        bytes.insert(bytes.end(), first, first + n);
    }
    void Chunk(GeometryChunk* chunk)
    {
        const unsigned counts[] = {chunk->GetNumVertices(), chunk->GetNumIndices(), chunk->GetNumPrimitives(),
                                   static_cast<unsigned>(chunk->GetFlags()), chunk->GetVertexDataDirty(0, 0)};
        Save(counts, sizeof(counts));
        Save(chunk->GetIndexArray(), 2 * counts[1]);
        for (int type : {1, 4}) {
            auto item = chunk->GetVector3Array(static_cast<VertexItemType>(type), 0);
            for (unsigned i = 0; i < counts[0]; ++i)
                Save(reinterpret_cast<const char*>(item.data) + i * item.stride, sizeof(Vector3));
        }
    }
};

Snapshot Exercise(HMODULE module)
{
    Snapshot snapshot;
    AutoReference<VertexType> format;
    format = new VertexType(PackedVertexPN::GetVertexTypeID());
    format.Get()->CreateStreams(1);
    format.Get()->CreateItems(0, 2);
    for (int item : {1, 4})
        format.Get()->AddItem(0, static_cast<VertexItemType>(item), 3, static_cast<DVertexItemDataType>(7),
                              static_cast<VertexItemSemanticType>(1), PString(), -1, static_cast<VertexType::BoolEnum>(-1));
    FARPROC slots[143]{};
    slots[107] = reinterpret_cast<FARPROC>(&FormatDisplay::Depth);
    slots[141] = reinterpret_cast<FARPROC>(&FormatDisplay::Offset);
    slots[142] = reinterpret_cast<FARPROC>(&FormatDisplay::Enable);
    slots[67] = reinterpret_cast<FARPROC>(&FormatDisplay::Lookup);
    FormatDisplay display{slots, format.Get()};
    Kernel kernel;
    kernel.display = &display;
    auto* owner = reinterpret_cast<RenderKernel*>(&kernel);
    TextureManager textures;
    MaterialManager manager(&textures);
    manager.Init(owner);
    using MakeMaterial = Material*(__thiscall*)(void*, MaterialManager*, void*, void*, bool);
    const auto make = Proc<MakeMaterial>(GetModuleHandleA("Render3DCore_7c.dll"),
        "??0NoTextureMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@PAVAlphaBlendCache@1@@Z");
    AutoReference<Material> material;
    material = make(Alloc::New(sizeof(NoTextureMaterial)), &manager, nullptr, nullptr, true);

    alignas(PointDecal) unsigned char storage[sizeof(PointDecal)]{};
    alignas(ProjectedDecal) unsigned char projectedStorage[sizeof(ProjectedDecal)]{};
    auto* point = Proc<PointDecal*(__thiscall*)(void*, RenderKernel*)>(module,
        "??0PointDecal@Jet@@QAE@PAVRenderKernel@1@@Z")(storage, owner);
    auto* projected = Proc<ProjectedDecal*(__thiscall*)(void*, RenderKernel*)>(module,
        "??0ProjectedDecal@Jet@@QAE@PAVRenderKernel@1@@Z")(projectedStorage, owner);
    auto* queue = kernel.caches.FindCache(*Proc<PString*>(module, "?DecalCacheID@DecalCache@Jet@@2VPString@2@A"));
    Check(queue && queue->GetPriority() == 15 && queue->GetReferenceCount() == 2, "shared cache");
    Particle* particle = point;
    Check(particle->GetID() == 28 && particle->IsOfType(1) && particle->IsOfType(28) && !particle->IsOfType(27),
          "particle table");
    Check(particle->GetOpacity() == 1 && particle->GetName() == PString("Decal"), "empty particle");
    auto chunk = Proc<AutoReference<GeometryChunk>&(__cdecl*)(Decal*)>(module,
        "?GetGeometryChunk@Decal@Jet@@QAAAAV?$AutoReference@VGeometryChunk@Jet@@@2@XZ");
    auto normalize = Proc<void(__cdecl*)(const Decal*, GeometryChunk*)>(module,
        "?NormalizeChunk@Decal@Jet@@QBAXPAVGeometryChunk@2@@Z");
    auto clip = Proc<bool(__cdecl*)(Decal*, Plane, bool, GeometryChunkCreateHint*)>(module,
        "?ClipGeometryToPlane@Decal@Jet@@QAA_NVPlane@2@_NPAVGeometryChunkCreateHint@2@@Z");
    auto merge = Proc<bool(__cdecl*)(Decal*, unsigned, Decal**, bool, GeometryChunkCreateHint*)>(module,
        "?MergeDecalGeometry@Decal@Jet@@QAA_NIPAPAV12@_NPAVGeometryChunkCreateHint@2@@Z");
    auto init = Proc<bool(__cdecl*)(PointDecal*, const Vector3*, const Vector3&, Material*, float, bool, bool,
                                    GeometryChunkCreateHint*)>(module,
        "?Init@PointDecal@Jet@@QAA_NQBVVector3@2@ABV32@PAVMaterial@2@M_N3PAVGeometryChunkCreateHint@2@@Z");
    const Vector3 basis[] = {{1.25f, 0.125f, -2}, {0, 1, 0}, {-1.5f, 0, 2.75f}};
    for (bool normals : {false, true}) {
        Check(init(point, basis, {0.25f, 0.125f, 2}, material.Get(), 2, normals, false, nullptr), "point init");
        auto* g = chunk(point).Get();
        auto view = g->GetVector3Array(static_cast<VertexItemType>(4), 0);
        for (int i = 0; i < 4; ++i)
            *reinterpret_cast<Vector3*>(reinterpret_cast<char*>(view.data) + view.stride * i) =
                i ? Vector3(1.3f * i, 0.07f, -4.25f) : Vector3(0, 0, 0);
        normalize(point, g);
        snapshot.Chunk(g);
    }
    particle->SetOpacity(0.375f);
    Check(particle->GetOpacity() == 0.375f, "particle opacity");
    for (int i = 0; i < 17; ++i) point->GetDecalLights()->Add(reinterpret_cast<DisplayLight*>(i + 1));
    Particle* clone = particle->CreateInstance();
    auto* copy = static_cast<PointDecal*>(clone);
    Check(copy->GetDecalLights()->Count() == 17 && copy->GetDecalLights() != point->GetDecalLights() &&
          chunk(copy).Get() == chunk(point).Get() && clone->GetOpacity() == 0.375f, "instance ownership");
    delete clone;
    Array<VisibleElement, 128> visible;
    ViewPoint viewPoint(&visible, owner, nullptr);
    Matrix4 matrices[16]{};
    particle->SetLastCulledFrame(839);
    particle->Cull(viewPoint, matrices[0]);
    Check(visible.count == 1 && visible.data[0].element == static_cast<Decal*>(point) &&
          visible.data[0].element->GetLastCulledFrame() == 839, "cull from secondary base");
    auto add = Proc<void(__cdecl*)(RenderingCache*, Decal*, const Matrix4*)>(module,
        "?AddDecal@DecalCache@Jet@@QAAXPAVDecal@2@PBVMatrix4@2@@Z");
    add(queue, projected, matrices);
    queue->Reset();
    for (unsigned i = 0; i < 16; ++i) {
        matrices[i].m[0] = static_cast<float>(i);
        add(queue, point, &matrices[i]);
    }
    auto& materialTable = *reinterpret_cast<FARPROC**>(material.Get());
    auto saved = materialTable;
    FARPROC observed[23];
    std::memcpy(observed, saved, sizeof(observed));
    observed[15] = reinterpret_cast<FARPROC>(&FormatDisplay::Draw);
    materialTable = observed;
    display.state[0xa0] = 2;
    queue->End(reinterpret_cast<Display*>(&display), nullptr);
    materialTable = saved;
    Check(display.draws == 16 && display.transitions == 5 && display.state[0xa0] == 2, "flush and restore");
    chunk(point).Get()->SetVertexType(format.Get(), 0);
    Check(clip(point, Plane({1, 0, 0}, 0.0f), false, nullptr), "crossing edges");
    snapshot.Chunk(chunk(point).Get());
    const Vector3 down(0, 0, -1);
    const Vector3 triangle[] = {{0, 0, 0}, {2, 0, 0}, {0, 2, 0}};
    Line lines[] = {Line(down, {-1, -1, 3}), Line(down, {1, -1, 2}),
                    Line(down, {1, 1, 4}), Line(down, {-1, 1, 1})};
    auto project = Proc<bool(__cdecl*)(ProjectedDecal*, const Line*, const Vector3*, Material*, unsigned,
                                       const Plane*, const Vector3&, bool, GeometryChunkCreateHint*)>(module,
        "?Init@ProjectedDecal@Jet@@QAA_NQBVLine@2@QBVVector3@2@PAVMaterial@2@IPBVPlane@2@ABV42@_NPAVGeometryChunkCreateHint@2@@Z");
    Check(!project(projected, lines, triangle, material.Get(), 0, nullptr, {0, 0, 1}, false, nullptr), "back face");
    Check(project(projected, lines, triangle, material.Get(), 0, nullptr, down, false, nullptr), "projection");
    auto* g = chunk(projected).Get();
    auto view = g->GetVector3Array(static_cast<VertexItemType>(4), 0);
    for (unsigned i = 0; i < 4; ++i)
        *reinterpret_cast<Vector3*>(reinterpret_cast<char*>(view.data) + view.stride * i) = {0, 0, 1};
    snapshot.Chunk(g);
    auto polygon = Proc<unsigned(__cdecl*)(Decal*, unsigned, const Vector3*, unsigned, bool, GeometryChunkCreateHint*)>(
        module, "?ClipGeometryToPolygon@Decal@Jet@@QAAIIPBVVector3@2@I_NPAVGeometryChunkCreateHint@2@@Z");
    const Vector3 bounds[] = {{-0.5f, -0.5f, 0}, {0.5f, -0.5f, 0}, {0.5f, 0.5f, 0}, {-0.5f, 0.5f, 0}};
    Check(polygon(projected, 4, bounds, 2, false, nullptr) == 13, "skipped polygon edge");
    snapshot.Chunk(chunk(projected).Get());
    Decal* sources[] = {projected, point};
    Check(merge(point, 2, sources, false, nullptr), "merge into source");
    snapshot.Chunk(chunk(point).Get());
    Check(!clip(projected, Plane({1, 0, 0}, 10.0f), false, nullptr) && !chunk(projected).Get(), "rejected quad");
    Check(!merge(point, 0, nullptr, false, nullptr) && !chunk(point).Get(), "empty merge");
    Proc<void(__thiscall*)(ProjectedDecal*)>(module, "??1ProjectedDecal@Jet@@UAE@XZ")(projected);
    Check(queue->GetReferenceCount() == 1, "last cache reference");
    Proc<void(__thiscall*)(PointDecal*)>(module, "??1PointDecal@Jet@@UAE@XZ")(point);
    Check(!kernel.caches.FindCache(PString("DecalCache")) && material.Get()->GetReferenceCount() == 1, "release");
    return snapshot;
}
}  // namespace

int main(int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    SetDllDirectoryA(dir.c_str());
    HMODULE retail = LoadLibraryA((dir + "\\Render3DExtension_7c_orig.dll").c_str());
    HMODULE local = LoadLibraryA((dir + "\\Render3DExtension_7c.dll").c_str());
    Check(retail && local, "load modules");
    auto expected = Exercise(retail);
    Check(expected.bytes == Exercise(local).bytes, "indices, flags, positions and normals");
    std::printf("Decal: %zu matching geometry bytes\n", expected.bytes.size());
}
