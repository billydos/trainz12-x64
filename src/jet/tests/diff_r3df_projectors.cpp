#include "../graphics/Render3DFoundation_7c/LightTarget.h"
#include "../graphics/Render3DFoundation_7c/ObjectLOD.h"
#include "../graphics/Render3DFoundation_7c/Projector.h"

#include <jet/Render3DCoreCaches.h>
#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreLights.h>
#include <jet/RenderSystem.h>

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace Jet;
static_assert(sizeof(void*) == 4);
HMODULE module, original;
unsigned checks;
std::vector<unsigned char> trace;
size_t cursor;

void Check(bool ok, const char* label)
{
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "%s at check %u, trace offset %zu\n", label, checks, cursor);
        std::exit(1);
    }
}

template<class T>
T Proc(const char* name)
{
    FARPROC p = GetProcAddress(module, name);
    Check(p && (module == original || p != GetProcAddress(original, name)), name);
    return reinterpret_cast<T>(p);
}

void Bytes(const char* label, const void* data, size_t count)
{
    const auto* p = static_cast<const unsigned char*>(data);
    if (module == original) trace.insert(trace.end(), p, p + count);
    else {
        Check(cursor + count <= trace.size(), label);
        for (size_t i = 0; i < count; ++i) {
            if (trace[cursor + i] == p[i]) continue;
            std::fprintf(stderr, "%s[%zu]: retail %02x, rebuilt %02x\n", label, i, trace[cursor + i], p[i]);
            Check(false, label);
        }
        cursor += count;
    }
}

template<class T> void Record(const char* label, const T& value) { Bytes(label, &value, sizeof(value)); }

template<class T> struct Storage {
    alignas(T) unsigned char bytes[sizeof(T)]{};
    T* get() { return reinterpret_cast<T*>(bytes); }
};
using Ctor = void*(__thiscall*)(void*);
using Copy = void*(__thiscall*)(void*, const void*);
using Dtor = void(__thiscall*)(void*);
using Scalar = void(__cdecl*)(void*, float);
using Pair = void(__cdecl*)(void*, float, float);
using Flag = void(__cdecl*)(void*, bool);
using Instance = void(__cdecl*)(void*, void*);

void TestLOD(Camera& camera)
{
    Storage<ObjectLOD> first, second;
    auto* lod = first.get();
    auto* copy = second.get();
    Proc<Ctor>("??0ObjectLOD@Jet@@QAE@XZ")(lod);
    auto destroy = Proc<Dtor>("??1ObjectLOD@Jet@@UAE@XZ");
    using Init = bool(__cdecl*)(ObjectLOD*, const Array<float, 128>&, int);
    auto init = Proc<Init>("?Init@ObjectLOD@Jet@@QAA_NABV?$Array@M$0IA@@2@W4CalcPoint@12@@Z");
    auto setPoint = Proc<void(__cdecl*)(void*, int)>("?SetCalcPoint@ObjectLOD@Jet@@QAAXW4CalcPoint@12@@Z");
    auto offset = Proc<Scalar>("?SetPopOffset@ObjectLOD@Jet@@QAAXM@Z");
    auto last = Proc<float(__cdecl*)(void*)>("?GetLastLOD@ObjectLOD@Jet@@QBAMXZ");
    Array<float, 128> levels;
    Check(!init(lod, levels, 2), "empty levels");
    for (unsigned i = 1; i <= 141; ++i) levels.Add(i / 128.0f);
    Check(init(lod, levels, 0) && !init(lod, levels, 1), "initialize once");
    Proc<Scalar>("?SetCalcMultiplier@ObjectLOD@Jet@@QAAXM@Z")(lod, 1.375f);
    for (float pop : {0.0f, 0.015625f, -0.003f}) {
        offset(lod, pop);
        for (float value : {0.0f, 0.5f, 0.5f, 0.49f, 0.52f, 0.53125f, 1.5f, -1.0f})
            Record("LOD threshold", VCall<unsigned>(lod, 8, value));
        for (int point : {0, 1, 2, 3}) {
            setPoint(lod, point);
            for (float z : {0.0f, 0.5f, 5.0f, -10.0f, -7.0f, -2.0f, 100.5f, -152.125f}) {
                Sphere sphere({2, -3, z}, 2.625f);
                Record("projected size", VCall<float>(lod, 4, &sphere, &camera));
                Record("projected index", VCall<unsigned>(lod, 12, &sphere, &camera));
                Record("cached size", last(lod));
            }
        }
    }
    Proc<Copy>("??0ObjectLOD@Jet@@QAE@ABV01@@Z")(copy, lod);
    Check(*reinterpret_cast<void**>(second.bytes + 12) != *reinterpret_cast<void**>(first.bytes + 12), "owned levels");
    Record("independent index", VCall<unsigned>(copy, 8, 0.945f));
    Proc<Instance>("?InitInstance@ObjectLOD@Jet@@IBAXAAV12@@Z")(lod, copy);
    Bytes("LOD clone", second.bytes + 16, 24);
    Proc<Copy>("??4ObjectLOD@Jet@@QAEAAV01@ABV01@@Z")(copy, copy);
    Bytes("LOD self assignment", second.bytes + 4, 8);
    destroy(copy);
    destroy(lod);
}

struct Chunk {
    FARPROC* table;
    int id;
};

void TestLights(Display* display, ViewPort* port, const Matrix4& model)
{
    Storage<LightTarget> first, second;
    auto* target = first.get();
    auto* copy = second.get();
    Proc<Ctor>("??0LightTarget@Jet@@QAE@XZ")(target);
    auto destroy = Proc<Dtor>("??1LightTarget@Jet@@QAE@XZ");
    Light enabled(DLIGHT_DEFAULT), disabled(DLIGHT_DEFAULT);
    enabled.SetEnabled(true);
    disabled.SetEnabled(false);
    target->SetUpdateLighting(false);
    target->ClearLights();
    Record("empty clear", target->GetUpdateLighting());
    for (int i = 0; i < 29; ++i) target->AddLight(i % 2 ? &enabled : &disabled);
    target->RemoveLight(&enabled);
    target->RemoveLight(&disabled);
    Proc<Copy>("??0LightTarget@Jet@@QAE@ABV01@@Z")(copy, target);
    target->ClearLights();
    target->SetUpdateLighting(false);
    target->RemoveLight(&enabled);
    Record("absent removal", target->GetUpdateLighting());
    Record("copy membership", copy->HasLight(&enabled));
    for (auto i = copy->lights.First(); i != copy->lights.End(); ++i) {
        Record("light chunk", i.chunk->count);
        Record("light order", *i == &enabled);
    }
    Proc<Instance>("?InitInstance@LightTarget@Jet@@IBAXAAV12@@Z")(copy, target);
    Record("instance update", target->GetUpdateLighting());
    Proc<Copy>("??4LightTarget@Jet@@QAEAAV01@ABV01@@Z")(target, copy);
    FARPROC slots[58]{};
    slots[57] = reinterpret_cast<FARPROC>(+[](Chunk* c, Display*, Material*, const Color& ambient) {
        Record("ambient chunk", c->id);
        Record("ambient color", ambient);
    });
    slots[56] = reinterpret_cast<FARPROC>(+[](Chunk* c, Display*, DisplayLight* light, Material*,
                                            const Matrix4& view, const Matrix4& matrix) {
        Record("lit chunk", c->id);
        Record("enabled light", static_cast<Light*>(light)->GetEnabled());
        Record("view", view);
        Record("model", matrix);
    });
    Chunk a{slots, 1}, b{slots, 2};
    struct Block { int refs, count, pad[2]; void* values[2]; };
    Block data{1, 2, {}, {&a, &b}}, materials{1, 2, {}, {}};
    Block *chunks = &data, *mats = &materials;
    for (unsigned count : {0u, 2u}) VCall<void>(target, 28, display, port, &model, count, &chunks, &mats);
    destroy(copy);
    destroy(target);
}

struct Probe {
    FARPROC* table;
    int refs = 1;
};
Probe context{}, surface{};
bool supported;

template<unsigned Slot, class... Args>
void __cdecl State(void*, Args... args)
{
    Record("display slot", Slot);
    (Record("state", args), ...);
}

void* __fastcall DropSurface(void* self, void*, unsigned flags)
{
    Record("surface release", flags);
    return self;
}

void Install(FARPROC* slots)
{
    slots[7] = reinterpret_cast<FARPROC>(+[](Display*, int id) { Record("capability", id); return supported; });
    slots[20] = reinterpret_cast<FARPROC>(State<20>);
    slots[21] = reinterpret_cast<FARPROC>(+[](Display*, const Matrix4& m) { Record("model view", m); });
    slots[29] = reinterpret_cast<FARPROC>(+[](Display*, int stage, const Matrix4& m) {
        Record("matrix stage", stage);
        Record("texture matrix", m);
    });
    slots[30] = reinterpret_cast<FARPROC>(State<30, int>);
    slots[33] = reinterpret_cast<FARPROC>(+[](Display*, int, const Matrix4& m, const Vector4& plane) {
        Record("clip model", m);
        Record("clip plane", plane);
    });
    slots[34] = reinterpret_cast<FARPROC>(State<34, int, bool>);
    slots[38] = reinterpret_cast<FARPROC>(+[](Display*) { return &surface; });
    slots[42] = reinterpret_cast<FARPROC>(+[](Display*) { return true; });
    slots[43] = reinterpret_cast<FARPROC>(State<43, bool>);
    slots[44] = reinterpret_cast<FARPROC>(+[](Display*) { ++context.refs; return &context; });
    slots[49] = reinterpret_cast<FARPROC>(State<49, int, bool, bool>);
    slots[50] = reinterpret_cast<FARPROC>(+[](Display*, Matrix4& output, const Matrix4& bias, const Matrix4& projection,
                                            const Matrix4& view, const Matrix4& model) {
        Record("bias", bias);
        Record("projection", projection);
        Record("view", view);
        Record("model", model);
        output = bias;
    });
    slots[51] = reinterpret_cast<FARPROC>(+[](Display*, const DisplayMaterial& m) { Record("material", m); });
    slots[52] = reinterpret_cast<FARPROC>(State<52, int>);
    slots[60] = reinterpret_cast<FARPROC>(+[](Display*, int declaration, int, int count, void* vertices, int n,
                                            void* indices, int indexCount) {
        Check(n == 8 && indexCount == 24 && count == 12, "debug frustum counts");
        Record("declaration", declaration);
        Bytes("vertices", vertices, n * 16);
        Bytes("indices", indices, indexCount * 2);
    });
    slots[67] = reinterpret_cast<FARPROC>(+[](Display*, int format) { return format + 123; });
    slots[71] = reinterpret_cast<FARPROC>(+[](Display*, int index, const TextureArgs* c, const TextureArgs* a) {
        for (auto* args : {c, a}) {
            Record("mode", args->GetMode());
            Record("operation", args->GetFn());
            Record("stage", args->GetStage());
            for (int i = 0; i < args->GetNumArgs(); ++i) {
                Record("argument", args->GetArgMode(i));
                Record("source", args->GetLoc(i));
            }
        }
        return reinterpret_cast<void*>(index + 10);
    });
    slots[73] = reinterpret_cast<FARPROC>(State<73, void*>);
    slots[74] = reinterpret_cast<FARPROC>(State<74, void*>);
    slots[75] = reinterpret_cast<FARPROC>(State<75, int>);
    slots[98] = reinterpret_cast<FARPROC>(State<98, float, float, float, float>);
    slots[100] = reinterpret_cast<FARPROC>(+[](Display*, const Rect& rect) { Record("viewport", rect); });
    slots[101] = slots[100];
    slots[105] = reinterpret_cast<FARPROC>(State<105, float>);
    slots[107] = reinterpret_cast<FARPROC>(State<107, int, unsigned>);
    slots[109] = reinterpret_cast<FARPROC>(State<109, bool>);
    slots[116] = reinterpret_cast<FARPROC>(+[](Display*, void* value, unsigned) { Record("render target", value != nullptr); });
    slots[121] = reinterpret_cast<FARPROC>(State<121, bool>);
    slots[122] = reinterpret_cast<FARPROC>(State<122, int, float>);
    slots[124] = reinterpret_cast<FARPROC>(State<124, bool>);
    slots[141] = reinterpret_cast<FARPROC>(State<141, float, float>);
    slots[142] = reinterpret_cast<FARPROC>(State<142, int, bool>);
}

struct Target {
    FARPROC* table;
    Matrix4 matrix;
    int id;
};

void TestProjectors(Display* display, ViewPort* port, Matrix4 model)
{
    FARPROC textureSlots[22]{};
    textureSlots[13] = reinterpret_cast<FARPROC>(+[](Probe*, Size* out) { *out = {96, 80}; return out; });
    textureSlots[15] = reinterpret_cast<FARPROC>(State<15, int>);
    textureSlots[17] = reinterpret_cast<FARPROC>(State<17, unsigned>);
    textureSlots[21] = reinterpret_cast<FARPROC>(+[](Probe*) { return &surface; });
    Probe image{textureSlots}, depth{textureSlots};
    FARPROC geometry[4]{};
    geometry[1] = reinterpret_cast<FARPROC>(+[](Target* t, Display*, ViewPort*, const Matrix4& m, bool lit) {
        Record("target", t->id);
        Record("lit", lit);
        Record("object transform", m);
    });
    geometry[2] = reinterpret_cast<FARPROC>(+[](Target* t, Display*) { return t->id == 1; });
    geometry[3] = reinterpret_cast<FARPROC>(+[](Target* t, Sphere* out, bool) {
        out->center = {0, 0, t->id == 2 ? 100.0f : -2.0f};
        out->radius = 1;
    });
    Target targets[]{{geometry, model, 0}, {geometry, model, 1}, {geometry, model, 2}};
    FARPROC managerSlots[7]{};
    managerSlots[4] = reinterpret_cast<FARPROC>(+[](Probe*, Texture* t) {
        const char* name = t->GetName().Text();
        Bytes("depth texture name", name, std::strlen(name) + 1);
    });
    managerSlots[6] = reinterpret_cast<FARPROC>(State<6>);
    Probe manager{managerSlots};
    FARPROC surfaceSlots[2]{reinterpret_cast<FARPROC>(DropSurface)};
    surfaceSlots[1] = reinterpret_cast<FARPROC>(+[](Probe*, const Size& size, const DisplayFormat& format, int,
        unsigned, int, unsigned, float anisotropy, int, int min, int mag, int mip, int s, int t,
        const RenderTextureConstruct& construct) {
        Record("depth size", size);
        Record("depth format", format.id);
        State<1>(nullptr, anisotropy, min, mag, mip, s, t, construct.GetRenderType(), construct.GetCreateContext());
        return true;
    });
    surface.table = surfaceSlots;
    struct Kernel {
        unsigned char pad[0x6c]{};
        RenderingCacheManager caches;
        Display* display;
        unsigned char gap[0x14]{};
        Probe* manager;
    } kernel;
    kernel.display = display;
    kernel.manager = &manager;
    auto* owner = reinterpret_cast<RenderKernel*>(&kernel);
    using Make = void*(__thiscall*)(void*, RenderKernel*, bool, Probe*, bool, bool, bool);
    using MakeDepth = void*(__thiscall*)(void*, RenderKernel*, bool, Probe*, bool, bool, bool, bool);
    using SetDepth = void(__cdecl*)(void*, Probe*, bool);
    auto add = Proc<Instance>("?AddTarget@TextureProjector@Jet@@QAAXPBVGeometry@2@@Z");
    auto remove = Proc<Instance>("?RemoveTarget@TextureProjector@Jet@@QAAXPBVGeometry@2@@Z");
    auto setDepth = Proc<SetDepth>("?SetDepthTexture@OccludedTextureProjector@Jet@@QAAXPAVTexture@2@_N@Z");
    int* objects = Proc<int*>("?numObjects@OccludedTextureProjector@Jet@@1HA");
    for (int mode = 0; mode < 4; ++mode) {
        const bool occluded = mode >= 2;
        const bool lit = (mode & 1) != 0;
        Storage<OccludedTextureProjector> storage;
        auto* p = storage.get();
        if (occluded) {
            auto create = Proc<MakeDepth>("??0OccludedTextureProjector@Jet@@QAE@PAVRenderKernel@1@_NPBVTexture@1@1111@Z");
            create(p, owner, lit, &image, true, false, lit, true);
            Storage<OccludedTextureProjector> concurrent;
            create(concurrent.get(), owner, lit, &image, false, false, lit, false);
            Record("concurrent projectors", *objects);
            Record("concurrent context references", context.refs);
            Proc<Dtor>("??1OccludedTextureProjector@Jet@@UAE@XZ")(concurrent.get());
            Size size{128, 64};
            PString name;
            for (bool allowed : {false, true}) {
                supported = allowed;
                Check(VCall<bool>(p, 32, &size, &name) == allowed, "depth initialization");
            }
            setDepth(p, &depth, !lit);
            Record("shared context references", context.refs);
            Record("object count", *objects);
        } else {
            Proc<Make>("??0TextureProjector@Jet@@QAE@PAVRenderKernel@1@_NPBVTexture@1@111@Z")(
                p, owner, lit, &image, true, false, lit);
        }
        auto* particle = reinterpret_cast<Particle*>(storage.bytes + 4);
        Record("projector ID", particle->GetID());
        Record("projector type", particle->IsOfType(27));
        Proc<Pair>("?SetFov@TextureProjector@Jet@@QAAXMM@Z")(p, 72.5f, 0);
        Proc<Pair>("?ChangeFov@TextureProjector@Jet@@QAAXMM@Z")(p, -9.375f, 13.75f);
        Proc<Scalar>("?ChangeFov@TextureProjector@Jet@@QAAXM@Z")(p, 1.75f);
        Proc<Scalar>("?SetScale@TextureProjector@Jet@@QAAXM@Z")(p, 1.125f);
        Proc<Scalar>("?SetAmount@TextureProjector@Jet@@QAAXM@Z")(p, 0.635f);
        Color tint{0.25f, 0.5f, 0.75f, 1};
        const unsigned signaling = 0x7f800123;
        std::memcpy(&tint.a, &signaling, sizeof(signaling));
        Proc<Instance>("?SetColor@TextureProjector@Jet@@QAAXABVColor@2@@Z")(p, &tint);
        Proc<Color*(__cdecl*)(void*, Color*)>("?GetColor@TextureProjector@Jet@@QBA?AVColor@2@XZ")(p, &tint);
        Record("x87 color copy", tint);
        Proc<Flag>("?ShowFrustum@TextureProjector@Jet@@QAAX_N@Z")(p, !lit);
        VCall<void>(p, 8, 13.625f);
        for (auto& target : targets) add(p, &target);
        add(p, &targets[0]);
        remove(p, &targets[0]);
        Array<VisibleElement, 128> visible;
        ViewPoint view(&visible, owner, port);
        particle->Cull(view, model);
        Check(visible.Count() == 1 && visible[0].element == particle, "cull registration");
        if (lit) particle->SetOrientation({0.157f, -0.244f, 0.28f, 0.915f});
        particle->Render(display, *port, model);
        Bytes("projector matrices", storage.bytes + 0x134, 0xc0);
        Bytes("projector properties", storage.bytes + 0x1f8, 0x2a);
        Bytes("projector planes", storage.bytes + 0x228, 0x58);
        auto* cache = kernel.caches.FindCache(PString("ProjectorCache"));
        Check(cache != nullptr, "projector cache registered");
        cache->End(display, port);
        cache->Reset();
        Record("dirty after draw", storage.bytes[0x21f]);
        using Inverse = void*(__cdecl*)(void*, Matrix4*, float, float, float, float, float, float);
        Matrix4 inverse;
        Proc<Inverse>("?InverseFrustum@TextureProjector@Jet@@IBA?AVMatrix4@2@MMMMMM@Z")(
            p, &inverse, -1.5f, 2.5f, 0.35f, 1.25f, 0.33f, 901.0f);
        Record("inverse frustum", inverse);
        Particle* instance = particle->CreateInstance();
        Record("instance references", image.refs);
        Bytes("instance settings", reinterpret_cast<char*>(instance) + 0x1f4, 0x2a);
        VDelete(instance);
        if (occluded) Proc<Dtor>("??1OccludedTextureProjector@Jet@@UAE@XZ")(p);
        else Proc<Dtor>("??1TextureProjector@Jet@@UAE@XZ")(p);
        Check(context.refs == 1 && manager.refs == 1 && image.refs == 1 && depth.refs == 1 && !*objects,
              "projector lifetime");
    }
}

void Run(HMODULE side)
{
    module = side;
    FARPROC slots[155]{};
    Install(slots);
    alignas(8) unsigned char state[0x400]{};
    alignas(8) unsigned char displayStorage[0x400]{};
    *reinterpret_cast<FARPROC**>(displayStorage) = slots;
    *reinterpret_cast<void**>(displayStorage + 0x54) = state;
    auto* display = reinterpret_cast<Display*>(displayStorage);
    *reinterpret_cast<Color*>(state + 0xa4) = {0.125f, 0.25f, 0.75f, 1};
    Camera camera(0.625f, 0.75f, 1.375f);
    camera.SetReferenceFrame({0.25f, 0.375f, 1.5f}, {0.25f, -0.125f, 0.3125f, 0.9f});
    camera.GetViewTransform();
    Storage<ViewPort> port;
    *reinterpret_cast<Camera**>(port.bytes + 0x20) = &camera;
    *reinterpret_cast<float*>(port.bytes + 0x64) = 0.4f;
    Matrix4 model{{0.8f, -0.6f, 0, 0, 0.6f, 0.8f, 0, 0, 0, 0, 1, 0, 5, 6, 7, 1}};
    TestLOD(camera);
    TestLights(display, port.get(), model);
    TestProjectors(display, port.get(), model);
}
}

int main(int argc, char** argv)
{
    Check(argc > 1 && SetDllDirectoryA(argv[1]), "fixture directory");
    const std::string dir = std::string(argv[1]) + "\\";
    original = LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str());
    HMODULE local = LoadLibraryA((dir + "Render3DFoundation_7c.dll").c_str());
    Check(original && local && local != original, "load both foundation modules");
    Run(original);
    Run(local);
    Check(cursor == trace.size(), "complete trace");
    std::printf("Projectors, LightTarget, ObjectLOD: %u checks, %zu trace bytes, 0 mismatches\n", checks, cursor);
}
