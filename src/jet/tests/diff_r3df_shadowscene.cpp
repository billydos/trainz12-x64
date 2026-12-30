#include "../graphics/Render3DFoundation_7c/ShadowScene.h"
#include "../graphics/Render3DFoundation_7c/VolumeMesh.h"

#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreGeometry.h>
#include <jet/Render3DCoreLights.h>
#include <jet/Render3DCoreMaterials.h>
#include <jet/RenderSystem.h>

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace {
using namespace Jet;
static_assert(sizeof(void*) == 4);
unsigned checks;

void Check(bool ok, const char* message)
{
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s (%u)\n", message, checks);
        std::exit(1);
    }
}

template <class F>
F Proc(HMODULE module, const char* name)
{
    const auto address = GetProcAddress(module, name);
    Check(address != nullptr, name);
    return reinterpret_cast<F>(address);
}

struct Fixture {
    OS os{"shadowscene", "", nullptr, nullptr};
    alignas(void*) unsigned char storage[0xe8]{};
    HMODULE render = GetModuleHandleA("RenderSystem_7c.dll");
    RenderKernel* kernel;
    ShadowChunks chunks;
    ShadowMaterials materials;

    Fixture()
    {
        os.GetOptions()->ProcessRaw("-NullRender -noHWShadow -noVolumeShadows");
        using Create = RenderKernel*(__thiscall*)(void*, void*, float);
        kernel = Proc<Create>(render, "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z")(storage, nullptr, 0);
        Check(VCall<bool>(kernel, 0x14, &os, nullptr), "null renderer");
        HMODULE core = GetModuleHandleA("Render3DCore_7c.dll");
        using MakeMaterial = Material*(__thiscall*)(void*, MaterialManager*, void*, void*, bool);
        auto makeMaterial = Proc<MakeMaterial>(core,
            "??0NoTextureMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@PAVAlphaBlendCache@1@@Z");
        using MakeChunk = GeometryChunk*(__thiscall*)(void*, unsigned, unsigned, unsigned, unsigned, unsigned);
        auto makeChunk = Proc<MakeChunk>(core,
            "??0?$GeometryChunkTemplate@UPackedVertexPNTA@Jet@@VGeometryChunkSingleStream@2@@Jet@@QAE@IIIII@Z");
        chunks.block = ShadowChunks::Make(2);
        materials.block = ShadowMaterials::Make(2);
        for (unsigned i = 0; i < 2; ++i) {
            ::new (&materials.Data()[i]) AutoReference<Material>;
            materials.Data()[i] = makeMaterial(Alloc::New(sizeof(NoTextureMaterial)), kernel->GetMaterialManager(),
                                                nullptr, nullptr, true);
            ::new (&chunks.Data()[i]) AutoReference<GeometryChunk>;
            auto* chunk = makeChunk(Alloc::New(sizeof(PackedVertexPNTAGeometryChunk)), 4, 4, 12, 0, 3);
            chunks.Data()[i] = chunk;
            const auto view = chunk->GetVector3Array(VIT_POSITION, 0);
            const float dx = i * 4.1f;
            const Vector3 vertices[] = {{dx, 0, -0.5f}, {dx + 1, 0, -0.5f}, {dx, 1, -0.5f}, {dx, 0, 2.25f}};
            for (unsigned j = 0; j < 4; ++j)
                std::memcpy(reinterpret_cast<char*>(view.data) + view.stride * j, &vertices[j], sizeof(Vector3));
            const unsigned short indices[] = {0, 1, 2, 2, 1, 3, 0, 2, 3, 0, 3, 1};
            std::memcpy(chunk->GetIndexArray(), indices, sizeof(indices));
        }
    }

    ~Fixture()
    {
        Check(chunks.block->refs == 1 && materials.block->refs == 1, "shared arrays released");
        for (unsigned i = 0; i < 2; ++i) {
            materials.Data()[i].~AutoReference<Material>();
            chunks.Data()[i].~AutoReference<GeometryChunk>();
        }
        Proc<void(__thiscall*)(void*)>(render, "??1RenderKernel@Jet@@UAE@XZ")(kernel);
    }
};

struct Snapshot {
    std::vector<unsigned char> data;
    void Save(const void* ptr, unsigned bytes)
    {
        const auto* start = static_cast<const unsigned char*>(ptr);
        if (bytes) data.insert(data.end(), start, start + bytes);
    }
    template <class T> void Value(const T& value) { Save(&value, sizeof(value)); }
};

using Draw = void(__cdecl*)(Display*, int, int, int, const void*, int, const unsigned short*, int);
Draw draw;
Snapshot* trace;
void __cdecl Capture(Display* display, int declaration, int primitive, int triangles, const void* vertices,
                     int count, const unsigned short* indices, int indexCount)
{
    Check(count == 4 && indexCount == 6, "dark layer quad");
    trace->Value(primitive);
    trace->Value(triangles);
    trace->Save(vertices, 16 * count);
    trace->Save(indices, 2 * indexCount);
    draw(display, declaration, primitive, triangles, vertices, count, indices, indexCount);
}

void DarkLayer(HMODULE module, Display* display, Camera& camera, Snapshot& result)
{
    alignas(ShadowDarkLayer) unsigned char storage[sizeof(ShadowDarkLayer)];
    auto* layer = Proc<ShadowDarkLayer*(__thiscall*)(void*)>(module, "??0ShadowDarkLayer@Jet@@QAE@XZ")(storage);
    auto set = Proc<void(__cdecl*)(ShadowDarkLayer*, Color)>(module, "?SetColor@ShadowDarkLayer@Jet@@QAAXVColor@2@@Z");
    auto render = Proc<void(__cdecl*)(ShadowDarkLayer*, Display*, Camera*)>(module,
        "?RenderShadowsOverScreen@ShadowDarkLayer@Jet@@QAAXPAVDisplay@2@PAVCamera@2@@Z");
    auto& table = *reinterpret_cast<Draw**>(display);
    auto* saved = table;
    Draw slots[155];
    std::memcpy(slots, table, sizeof(slots));
    draw = slots[60];
    slots[60] = Capture;
    trace = &result;
    table = slots;
    const auto before = result.data.size();
    for (int i = 0; i < 2; ++i) {
        if (i) set(layer, {0.5f, 0.1f, 0.25f, 0});
        display->SetAlphaTestMode(!i);
        display->SetAlphaBlendMode(i != 0);
        display->SetDepthWriteMode(!i);
        display->SetDepthTestMode(false);
        display->SetLightingMode(i != 0);
        render(layer, display, &camera);
        Check(display->GetAlphaTestMode() == !i && display->GetAlphaBlendMode() == (i != 0) &&
              display->GetDepthWriteMode() == !i && display->GetDepthTestMode() &&
              display->GetLightingMode() == (i != 0) && !display->GetStencilTestMode(), "screen state restore");
    }
    table = saved;
    Check(result.data.size() == before + 2 * (8 + 64 + 12), "both draws captured");
}

Snapshot Exercise(HMODULE module, Fixture& fixture)
{
    Snapshot result;
    using Destructor = void(__thiscall*)(void*);
    auto* kernel = fixture.kernel;
    auto* display = kernel->GetDisplay();
    auto& chunks = fixture.chunks;
    auto& materials = fixture.materials;
    const auto& name = VertexType::GetDefaultVertexItemName(VIT_POSITION);
    Camera camera(1.3f, 0.9f, 0.8f);
    ViewPort port;
    port.SetCamera(&camera);
    ParallelLight light(DLIGHT_DEFAULT);
    const Vector3 direction{0.0f, 0.6f, -0.8f};
    VCall<void>(&light, 0x10, &direction);
    light.SetRange(80.0f);
    DarkLayer(module, display, camera, result);

    alignas(ShadowCaster) unsigned char casterStorage[sizeof(ShadowCaster)]{};
    using MakeCaster = ShadowCaster*(__thiscall*)(void*, const PString&, float, RenderKernel*, const Particle*,
                                                  bool, AnimatedShadow, bool);
    auto* caster = Proc<MakeCaster>(module,
        "??0ShadowCaster@Jet@@QAE@ABVPString@1@MPAVRenderKernel@1@PBVParticle@1@_NW4AnimatedShadow@1@3@Z")(
        casterStorage, name, -12.0f, kernel, &camera, false, static_cast<AnimatedShadow>(2), true);
    const auto fini = Proc<Destructor>(module, "??1ShadowCaster@Jet@@QAE@XZ");
    auto* generator = caster->GetShadowVolumeGenerator();
    const auto mode = static_cast<AnimatedShadow>(0);
    caster->SetGeometry(2, chunks, materials, nullptr, true);
    Check(chunks.block->refs == 2 && materials.block->refs == 2, "caster shares inputs");
    auto* geom = generator->BuildShadowVolumeGeom(name, 2, chunks, materials, nullptr, nullptr, 0, mode, false, true);
    Check(geom && geom->GetReferenceCount() == 1 && geom->vertices.count == 8 && geom->faces.count == 8,
          "two opaque tetrahedra");
    result.Value(geom->height);
    result.Value(geom->origin);
    result.Save(geom->vertices.data, geom->vertices.count * sizeof(Vector3));
    result.Save(geom->faces.data, geom->faces.count * sizeof(SVFace));
    result.Save(geom->normals.data, geom->normals.count * sizeof(Vector3));
    generator->SetShadowVolumeGeom(geom, true);
    caster->AddLight(&light);
    Check(caster->HasLight(&light) && generator->GetShadowVolumeGeom() == geom, "caster light and mesh");
    auto* instance = static_cast<ShadowCaster*>(Proc<LightTarget*(__cdecl*)(const ShadowCaster*, const Particle*)>(
        module, "?CreateInstance@ShadowCaster@Jet@@QBAPAVLightTarget@2@PBVParticle@2@@Z")(caster, nullptr));
    Check(instance->GetShadowVolumeGenerator()->GetShadowVolumeGeom() == geom && geom->GetReferenceCount() == 3 &&
          chunks.block->refs == 3 && !instance->HasLight(&light), "instance shares geometry, not lights");
    fini(instance);
    Alloc::Delete(instance);
    caster->RemoveLight(&light);
    Check(!caster->HasLight(&light) && geom->GetReferenceCount() == 1, "last light releases geometry");

    alignas(ShadowVolume) unsigned char storage[sizeof(ShadowVolume)]{};
    auto* volume = Proc<ShadowVolume*(__thiscall*)(void*, RenderKernel*, Light*, float)>(module,
        "??0ShadowVolume@Jet@@QAE@PAVRenderKernel@1@PAVLight@1@M@Z")(storage, kernel, &light, -5);
    auto visible = Proc<bool(__cdecl*)(const ShadowVolume*, const Camera*, const Sphere&, unsigned long)>(module,
        "?CheckVisibility@ShadowVolume@Jet@@QBA_NPBVCamera@2@ABVSphere@2@K@Z");
    auto algorithm = Proc<bool(__cdecl*)(const ShadowVolume*, ViewPort&, const Sphere&)>(module,
        "?DetermineAlgorithm@ShadowVolume@Jet@@IBA_NAAVViewPort@2@ABVSphere@2@@Z");
    volume->SetMesh(geom, static_cast<ShadowType>(3));
    for (unsigned frame = 1; frame <= 48; ++frame) {
        const float x = 1.01f * static_cast<float>(static_cast<int>(frame % 9) - 4);
        const Sphere bounds({x, 0.5f * x, 3.125f - frame * 0.4f}, 1.02f);
        light.SetRange(frame % 3 == 0 ? 1.0f : frame % 3 == 1 ? 600.0f : 20.25f);
        result.Value(algorithm(volume, port, bounds));
        const bool current = visible(volume, &camera, bounds, frame);
        result.Value(current);
        result.Save(storage + 0x58, 14);
        Check(visible(volume, &camera, Sphere({10000, 0, 0}, 1), frame) == current, "same-frame visibility cache");
    }
    Matrix4 matrix{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 4, 0, -2, 1}};
    const Sphere bounds({0, 0, -5}, 2);
    volume->UpdateShadow(display, port, bounds, matrix, 2, chunks, materials, 15, false);
    auto* mesh = *reinterpret_cast<VolumeMesh**>(storage + 0x14);
    result.Value(mesh->zPass);
    result.Value(mesh->zFailValid);
    result.Value(mesh->vertexCount);
    result.Value(mesh->faceCount);
    result.Save(mesh->vertices.data, mesh->vertexCount * sizeof(Vector3));
    result.Save(mesh->faces.data, mesh->faceCount * sizeof(SVFace));
    Proc<Destructor>(module, "??1ShadowVolume@Jet@@UAE@XZ")(volume);
    Check(geom->GetReferenceCount() == 1, "volume drops mesh reference");
    geom->ReleaseReference();
    fini(caster);

    alignas(ShadowBlobGenerator) unsigned char blobStorage[sizeof(ShadowBlobGenerator)]{};
    auto* blobs = Proc<ShadowBlobGenerator*(__thiscall*)(void*, RenderKernel*)>(module,
        "??0ShadowBlobGenerator@Jet@@QAE@PAVRenderKernel@1@@Z")(blobStorage, kernel);
    auto at = Proc<Shadow*(__cdecl*)(ShadowGenerator*, int)>(module, "?GetShadow@ShadowGenerator@Jet@@QBAPAVShadow@2@H@Z");
    auto source = Proc<Light*(__cdecl*)(Shadow*)>(module, "?GetLight@Shadow@Jet@@QAAPAVLight@2@XZ");
    ParallelLight tail(DLIGHT_DEFAULT);
    for (int i = 0; i < 13; ++i) blobs->Add(nullptr, &light);
    blobs->Add(nullptr, &tail);
    Check(source(at(blobs, 13)) == &tail && source(at(blobs, 12)) == &light, "ring boundary");
    blobs->Remove(&tail);
    Check(source(at(blobs, 12)) == &light, "tail removal");
    Proc<Destructor>(module, "??1ShadowBlobGenerator@Jet@@UAE@XZ")(blobs);
    return result;
}
}

int main(int argc, char** argv)
{
    Check(argc > 1 && SetDllDirectoryA(argv[1]), "fixture directory");
    const std::string dir = std::string(argv[1]) + "\\";
    HMODULE retail = LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str());
    HMODULE local = LoadLibraryA((dir + "Render3DFoundation_7c.dll").c_str());
    Check(retail && local && retail != local, "load both modules");
    Fixture fixture;
    const auto expected = Exercise(retail, fixture);
    const auto actual = Exercise(local, fixture);
    Check(expected.data.size() == actual.data.size(), "snapshot size");
    for (unsigned i = 0; i < expected.data.size(); ++i) {
        if (actual.data[i] != expected.data[i]) {
            std::fprintf(stderr, "snapshot byte %u: retail %02x, local %02x\n", i, expected.data[i], actual.data[i]);
            return 1;
        }
    }
    std::printf("ShadowScene: %u checks, %zu bytes compared\n", checks, expected.data.size());
    return 0;
}
