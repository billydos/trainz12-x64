// Win32 build 61388: resolve slots on constructed objects, not just exported table lengths.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static_assert(sizeof(void*) == 4, "Win32 ABI probe");
using Table = FARPROC*;
static unsigned checks, failures;

static void Check(bool ok, const char* type, int slot, const char* what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("MISMATCH %s slot %d: %s\n", type, slot, what);
    }
}

static FARPROC Need(HMODULE mod, const std::string& name)
{
    FARPROC p = GetProcAddress(mod, name.c_str());
    if (!p) {
        std::printf("missing %s in %p\n", name.c_str(), static_cast<void*>(mod));
        std::exit(2);
    }
    return p;
}

enum Family { Base, Flat, Solid, Strip, Lines };
struct Shape {
    const char* name;
    Family family;
    bool boxVolume = false;
    bool ownCenter = false;
};

static const Shape shapes[] = {
    {"RenderPrimitive", Base}, {"Render2DPrimitive", Flat}, {"Render3DPrimitive", Solid},
    {"RenderCircle", Flat}, {"RenderEllipse", Flat}, {"RenderPlane", Flat, true},
    {"RenderPolygon", Flat, true}, {"RenderBox", Solid, true}, {"RenderSphere", Solid},
    {"RenderCone", Solid, false, true}, {"RenderCylinder", Solid, false, true},
    {"RenderEllipsoid", Solid}, {"RenderTube", Solid, true, true},
    {"RenderPolyline", Strip, true, true}, {"RenderLine", Strip, true, true},
    {"RenderSpline", Strip, true, true}, {"RenderLines", Lines},
};

static void CheckSlots(HMODULE mod, const Shape& s, Table vt, bool retail)
{
    const std::string type = s.name;
    const bool lines = s.family == Lines;
    const bool base = type == "Render2DPrimitive" || type == "Render3DPrimitive" || s.family == Base;
    const bool strip = s.family == Strip;
    auto slot = [&](int n, const std::string& name) {
        Check(vt[n] == Need(mod, name), s.name, n, name.c_str());
    };
    const Table parent = reinterpret_cast<Table>(Need(mod, lines ? "??_7Particle@Jet@@6B@" : "??_7ViewPortParticle@Jet@@6B@"));
    for (int n = 1; n < 48; ++n) {
        if (n == 3 || (lines ? n == 27 || n == 29 : n == 4 || n == 6 || n == 15 || n == 16)) continue;
        Check(vt[n] == parent[n], s.name, n, "inherited slot");
    }
    if (lines) {
        slot(3, "?Cull@RenderLines@Jet@@UAAXAAVViewPoint@2@ABVMatrix4@2@@Z");
        slot(27, "?RemoveAll@RenderLines@Jet@@UAAXXZ");
        slot(29, "?DeleteAll@RenderLines@Jet@@UAAXXZ");
        return;
    }
    slot(3, "?Cull@RenderPrimitive@Jet@@UAAXAAVViewPoint@2@ABVMatrix4@2@@Z");
    slot(4, "?Render@RenderPrimitive@Jet@@MAAXPAVDisplay@2@AAVViewPort@2@AAVMatrix4@2@@Z");
    slot(6, "?CreateInstance@" + (base ? "ViewPortParticle" : type) + "@Jet@@UBAPAVParticle@2@XZ");
    slot(15, "?GetOpacity@RenderPrimitive@Jet@@UBAMXZ");
    slot(16, "?SetOpacity@RenderPrimitive@Jet@@UAAXM@Z");
    slot(48, "?SetScale@RenderPrimitive@Jet@@UAAXABVVector3@2@@Z");
    slot(49, "?GetScale@RenderPrimitive@Jet@@UBAABVVector3@2@XZ");
    slot(50, "?SetGeometryOrientation@RenderPrimitive@Jet@@UAAXABVQuaternion@2@@Z");
    slot(51, "?GetGeometryOrientation@RenderPrimitive@Jet@@UBAABVQuaternion@2@XZ");
    slot(52, "?SetGeometryPosition@RenderPrimitive@Jet@@UAAXABVVector3@2@@Z");
    slot(53, "?GetGeometryPosition@RenderPrimitive@Jet@@UBAABVVector3@2@XZ");
    slot(54, "?Init@RenderPrimitive@Jet@@MAA_NPAVRenderKernel@2@ABVColor@2@H@Z");
    // 0x79e0 clears EAX only. Do not interpret that shared base entry as an x87 float return.
    const std::string geometry = strip ? "RenderPolyline" : type;
    if (base) {
        const Table root = reinterpret_cast<Table>(Need(mod, "??_7RenderPrimitive@Jet@@6B@"));
        Check(vt[55] == (retail ? parent[43] : root[55]), s.name, 55, "base radius");
    } else {
        slot(55, "?GetGeometryRadius@" + geometry + "@Jet@@MBAMXZ");
    }
    slot(56, "?GetGeometryCenter@" + (s.ownCenter ? geometry : "RenderPrimitive") + "@Jet@@MBA?AVVector3@2@XZ");
    // Seven exported box-volume overrides share the tail jump at 0x65d00 in retail.
    slot(57, "?CalculatePrimitiveVolume@" + (s.boxVolume ? type : "RenderPrimitive") + "@Jet@@MAAXXZ");
    if (s.family == Base) return;
    if (strip) {
        slot(58, "?BuildGeometry@RenderPolyline@Jet@@MAA_NPAVRenderKernel@2@ABVColor@2@PBVVector3@2@HH@Z");
        return;
    }
    const bool flat = s.family == Flat;
    const std::string owner = flat ? "Render2DPrimitive" : "Render3DPrimitive";
    slot(58, "?TestCollisionGeometry@" + owner + "@Jet@@UBA_NABVRay@2@MAAVVector3@2@AAVConstFaceDescriptor@2@@Z");
    if (base) {
        if (retail) Check(vt[59] == parent[43], s.name, 59, "retail zero alias");
    } else if (flat) {
        slot(59, "?IsWithin@" + type + "@Jet@@MBA_NABVVector3@2@@Z");
    } else {
        slot(59, "?GeometryTestCollision@" + type + "@Jet@@MBA_NABVRay@2@AAVVector3@2@@Z");
    }
    if (type == "RenderPolygon") slot(60, "?BuildGeometry@RenderPolygon@Jet@@MAA_NPAVRenderKernel@2@ABVColor@2@ABVPolygon@2@H@Z");
    if (type == "RenderPlane") slot(60, "?BuildGeometry@RenderPlane@Jet@@MAA_NPAVRenderKernel@2@ABVColor@2@MMHHH@Z");
}

static void CheckCollision(const Shape& s, Table vt, unsigned char* object, float radius)
{
    const bool flat = s.family == Flat;
    const bool base = std::strstr(s.name, "Primitive") != nullptr;
    if (!base) std::memcpy(object + 0x188, &radius, sizeof radius);
    struct Ray { void* vt; float direction[3], origin[3]; } ray{nullptr, {0, 0, -1}, {0, 0, 4}};
    using Test = bool(__cdecl*)(void*, const Ray*, float, float*, void*);
    const auto test = reinterpret_cast<Test>(vt[58]);
    const float distance = flat ? 4 : 4 - radius;
    for (int i = 0; i < 3; ++i) {
        const int flags = i ? 8 : 0;
        std::memcpy(object + 0x180, &flags, sizeof flags);
        float point[] = {7, 8, 9};
        unsigned char face[64]{};
        const bool hit = test(object, &ray, i == 1 ? distance : 10, point, face);
        Check(hit == (!base && i == 2), s.name, 58, "collision gate and strict distance limit");
        const bool wrote = i && (flat || !base);
        Check(point[0] == (wrote ? 0 : 7) && point[1] == (wrote ? 0 : 8) && point[2] == (wrote ? 4 - distance : 9),
              s.name, 59, "collision output before distance rejection");
    }
}

static void CheckTransform(Table vt, unsigned char* object)
{
    using Set = void(__cdecl*)(void*, const void*);
    using Get = const void*(__cdecl*)(void*);
    const unsigned scale[] = {0x40000000, 0x7fa12345, 0x40800000};
    const unsigned rotation[] = {0xffa12345, 0, 0, 0x3f800000};
    reinterpret_cast<Set>(vt[48])(object, scale);
    reinterpret_cast<Set>(vt[50])(object, rotation);
    const auto* size = static_cast<const unsigned*>(reinterpret_cast<Get>(vt[49])(object));
    const auto* q = static_cast<const unsigned*>(reinterpret_cast<Get>(vt[51])(object));
    Check(size[1] == 0x7fe12345 && q[0] == 0xffe12345, "RenderSphere", 48, "x87 setter copies");
    const float normalScale[] = {2, 3, 4}, orientation[] = {0, 0, 1, 0}, offset[] = {1, 2, 3};
    reinterpret_cast<Set>(vt[48])(object, normalScale);
    reinterpret_cast<Set>(vt[50])(object, orientation);
    reinterpret_cast<Set>(vt[52])(object, offset);
    reinterpret_cast<Set>(vt[52])(object, offset);
    const auto* pos = static_cast<const float*>(reinterpret_cast<Get>(vt[53])(object));
    Check(pos[0] == 2 && pos[1] == 4 && pos[2] == 6, "RenderSphere", 53, "relative translation");
    float matrix[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    using Render = void(__cdecl*)(void*, void*, void*, float*);
    unsigned char port[4]{};
    reinterpret_cast<Render>(vt[4])(object, nullptr, port, matrix);
    const float expected[16] = {-2,0,0,0, 0,-3,0,0, 0,0,4,0, 2,4,6,1};
    for (int i = 0; i < 16; ++i) Check(matrix[i] == expected[i], "RenderSphere", 4, "model-view transform");
}

// CacheChunk may replace the active material. Retail reloads material[0] at 0x68b63 for each chunk.
struct CacheObserver {
    Table vt;
    void** material;
    CacheObserver* next;
    unsigned calls;
};

static void __cdecl CacheChunk(CacheObserver* self, void*, void*, void* chunk, const void* lights, const void* matrix)
{
    ++self->calls;
    Check(chunk == self && lights && matrix, "RenderPrimitive", 4, "chunk and material pairing");
    *self->material = self->next;
}

static void CheckCache(Table vt, unsigned char* object)
{
    auto* chunks = *reinterpret_cast<unsigned char**>(object + 0x140);
    auto* materials = *reinterpret_cast<unsigned char**>(object + 0x144);
    auto** active = reinterpret_cast<void**>(materials + 0x10);
    auto** items = reinterpret_cast<void**>(chunks + 0x10);
    FARPROC callbacks[15]{};
    callbacks[14] = reinterpret_cast<FARPROC>(&CacheChunk);
    CacheObserver second{callbacks, active, nullptr, 0}, first{callbacks, active, &second, 0};
    *active = items[0] = &first;
    items[1] = &second;
    auto& count = *reinterpret_cast<unsigned*>(chunks + 4);
    auto& materialCount = *reinterpret_cast<unsigned*>(materials + 4);
    count = 2;
    materialCount = 1;
    float matrix[16]{};
    unsigned char port[4]{};
    using Render = void(__cdecl*)(void*, void*, void*, float*);
    reinterpret_cast<Render>(vt[4])(object, nullptr, port, matrix);
    count = materialCount = 0;
    Check(first.calls == 1 && second.calls == 1, "RenderPrimitive", 4, "per-chunk material dispatch");
}

static void Run(HMODULE mod, const Shape& s, bool retail, int rounds)
{
    const std::string type = s.name;
    const bool polygon = type == "RenderPolygon";
    const bool base = type == "Render2DPrimitive" || type == "Render3DPrimitive";
    const std::string name = polygon ? "??_7RenderPolygon@Jet@@6BRender2DPrimitive@1@@" : "??_7" + type + "@Jet@@6B@";
    alignas(16) unsigned char object[0x1a4]{};
    if (s.family == Base) {
        using Ctor = void(__thiscall*)(void*, int);
        reinterpret_cast<Ctor>(Need(mod, "??0" + type + "@Jet@@QAE@H@Z"))(object, 2);
    } else {
        using Ctor = void(__thiscall*)(void*);
        const auto ctor = base ? "??_F" + type + "@Jet@@QAEXXZ" : "??0" + type + "@Jet@@QAE@XZ";
        reinterpret_cast<Ctor>(Need(mod, ctor))(object);
    }
    const Table vt = *reinterpret_cast<Table*>(object);
    Check(vt == reinterpret_cast<Table>(Need(mod, name)), s.name, 0, "constructed vptr");
    CheckSlots(mod, s, vt, retail);
    if (base || type == "RenderCircle" || type == "RenderSphere") {
        for (int i = 0; i < rounds; ++i) CheckCollision(s, vt, object, 1.0f + (i % 3));
    }
    if (type == "RenderSphere") CheckTransform(vt, object);
    if (s.family == Base) CheckCache(vt, object);
    if (s.family == Lines || type == "RenderSphere") {
        void* volume = *reinterpret_cast<void**>(object + 0x4c);
        const Table bounds = *reinterpret_cast<Table*>(volume);
        using ReadBox = void(__cdecl*)(void*, float*);
        float box[6]{};
        reinterpret_cast<ReadBox>(bounds[11])(volume, box);
        const float extent = s.family == Lines ? 2.0f : 4.0f * (1 + (rounds - 1) % 3);
        for (int i = 0; i < 3; ++i)
            Check(box[i] == -extent && box[i + 3] == extent, s.name, 11, "local bounds after sphere dispatch");
    }
    unsigned char* sub = polygon ? object + 0x188 : object;
    const Table dt = *reinterpret_cast<Table*>(sub);
    if (polygon) Check(dt == reinterpret_cast<Table>(Need(mod, "??_7RenderPolygon@Jet@@6BPolygon@1@@")), s.name, 0, "Polygon vptr");
    using Destroy = void*(__thiscall*)(void*, unsigned);
    Check(reinterpret_cast<Destroy>(dt[0])(sub, 0) == object, s.name, 0, "deleting destructor adjustment");
}

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    const int rounds = argc > 2 ? std::atoi(argv[2]) : 3;
    if (rounds < 1 || !SetDllDirectoryA(argv[1])) return 2;
    const std::string dir = argv[1];
    HMODULE retail = LoadLibraryA((dir + "\\Render3DCore_7c_orig.dll").c_str());
    HMODULE local = LoadLibraryA((dir + "\\Render3DCore_7c.dll").c_str());
    if (!retail || !local || retail == local) return 2;
    for (const Shape& s : shapes) {
        Run(retail, s, true, rounds);
        Run(local, s, false, rounds);
    }
    std::printf("%u checks, %u mismatches\n", checks, failures);
    return failures ? 1 : 0;
}
