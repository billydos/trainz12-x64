#include "../graphics/Render3DFoundation_7c/ShadowPass.h"

#include <jet/Render3DCoreCamera.h>
#include <jet/RenderSystem.h>
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace Jet;
using Store = ShadowProgramStore;
static_assert(sizeof(void*) == 4);
unsigned checks;

void Check(bool ok, const char* message)
{
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s (check %u)\n", message, checks);
        std::exit(1);
    }
}

template <class T>
T Proc(HMODULE module, const char* name)
{
    auto entry = GetProcAddress(module, name);
    Check(entry != nullptr, name);
    return reinterpret_cast<T>(entry);
}

template <class T>
T& Field(void* object, unsigned offset)
{
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(object) + offset);
}

struct Fixture {
    HMODULE render = GetModuleHandleA("RenderSystem_7c.dll");
    OS os{"shadowpass", "", nullptr, nullptr};
    alignas(void*) unsigned char storage[0xe8]{};
    RenderKernel* kernel;
    Display* display;

    Fixture()
    {
        os.GetOptions()->ProcessRaw("-NullRender -noHWShadow -noVolumeShadows");
        kernel = Proc<RenderKernel*(__thiscall*)(void*, void*, float)>(render,
            "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z")(storage, nullptr, 0.0f);
        Check(Proc<bool(__cdecl*)(RenderKernel*, OS*, void*)>(render,
            "?Init@RenderKernel@Jet@@UAA_NPAVOS@2@PAVDisplaySelector@2@@Z")(kernel, &os, nullptr), "null display");
        display = kernel->GetDisplay();
    }

    ~Fixture() { Proc<void(__thiscall*)(void*)>(render, "??1RenderKernel@Jet@@UAE@XZ")(kernel); }
};

struct Probe {
    void** table;
    int index;
    ViewPort* viewport;
    std::vector<int>* calls;

    static void __cdecl Render(Probe* self, Display*, ViewPort* view)
    {
        Check(view == self->viewport, "view passed to shadow callback");
        self->calls->push_back(self->index);
    }
};

std::vector<int> CheckCache(HMODULE dll, Fixture& f)
{
    const auto init = Proc<void(__cdecl*)(RenderKernel*, void*)>(dll,
        "?Init@ShadowCache@Jet@@SAXPAVRenderKernel@2@PAVShadowDarkLayer@2@@Z");
    const auto unref = Proc<void(__cdecl*)()>(dll, "?Unref@ShadowCache@Jet@@SAXXZ");
    const auto get = Proc<RenderingCache*(__cdecl*)()>(dll, "?GetShadowCache@ShadowCache@Jet@@SAPAV12@XZ");
    const auto add = Proc<void(__cdecl*)(Probe*)>(dll, "?AddToCache@ShadowCache@Jet@@SAXPAVShadow@2@@Z");
    const auto direct = Proc<void(__cdecl*)(RenderingCache*, Probe*)>(dll, "?Add@ShadowCache@Jet@@QAAXPAVShadow@2@@Z");
    const auto setMode = Proc<void(__cdecl*)(int)>(dll, "?SetShadowMode@ShadowCache@Jet@@SAXW4Mode@12@@Z");
    const auto getMode = Proc<int(__cdecl*)()>(dll, "?GetShadowMode@ShadowCache@Jet@@SA?AW4Mode@12@XZ");
    const auto setLayer = Proc<void(__cdecl*)(RenderingCache*, void*)>(dll,
        "?SetShadowDarkLayer@ShadowCache@Jet@@QAAXPAVShadowDarkLayer@2@@Z");
    auto** layer = Proc<void**>(dll, "?shadowLayer@ShadowCache@Jet@@1PAVShadowDarkLayer@2@A");
    auto* refs = Proc<int*>(dll, "?refCount@ShadowCache@Jet@@1HA");
    auto& host = Field<RenderingCacheManager>(f.kernel, 0x6c);
    add(nullptr);
    init(f.kernel, nullptr);
    auto* cache = get();
    init(f.kernel, nullptr);
    Check(cache && cache == get() && *refs == 2 && cache->GetHost() == &host, "cache registration");
    Check(host.FindCache(PString("ShadowCache")) == cache && cache->GetPriority() == 40.0f &&
          !cache->GetRendersGeometry(), "cache pass priority and filter");
    Check(Field<void*>(cache, 0) == Proc<void*>(dll, "??_7ShadowCache@Jet@@6BRenderingCache@1@@") &&
          Field<void*>(cache, 0x2c) == Proc<void*>(dll, "??_7ShadowCache@Jet@@6BReferenceCount@1@@") &&
          Field<void*>(cache, 0xc) == Proc<void*>(dll, "??_8ShadowCache@Jet@@7B@"), "cache tables");
    setLayer(cache, nullptr);
    Check(*layer && Field<float>(*layer, 4) == 0.7f && Field<float>(*layer, 16) == 1, "default dark layer");
    Camera camera;
    ViewPort view;
    view.SetCamera(&camera);
    std::vector<int> trace;
    void* slots[] = {nullptr, nullptr, reinterpret_cast<void*>(&Probe::Render)};
    Probe items[23];
    for (int mode : {0, 1, 2, 3, -1}) {
        setMode(mode);
        Check(getMode() == mode, "shadow mode");
        for (int i = 0; i < 23; ++i) {
            items[i] = {slots, i, &view, &trace};
            if (i % 2) direct(cache, items + i);
            else add(items + i);
        }
        cache->Reset();
        cache->Begin(f.display, &view);
        Check(Field<int>(cache, 0x24) == 30 && Field<int>(cache, 0x28) == 23, "queue preserved until End");
        auto start = trace.size();
        cache->End(f.display, &view);
        cache->End(f.display, &view);
        Check(Field<int>(cache, 0x28) == 0 && trace.size() == start + ((mode == 1 || mode == 2) ? 23 : 0),
              "draw enabled modes once");
    }
    unref();
    Check(get() == cache && *refs == 1, "shared cache");
    unref();
    Check(!get() && !*layer && !*refs && !host.FindCache(PString("ShadowCache")), "cache teardown");
    return trace;
}

auto* Builtins(Fixture& f)
{
    return Proc<Array<VertexProgramManager::ProgramItem, 128>*>(f.render,
        "?builtInProgramList@VertexProgramManager@Jet@@1V?$Array@UProgramItem@VertexProgramManager@Jet@@$0IA@@2@A");
}

void CheckRegistration(HMODULE dll, HMODULE retail, Fixture& f)
{
    const auto get = Proc<Store*(__cdecl*)()>(dll, "?Get@ShadowProgramStore@Jet@@SAPAV12@XZ");
    const auto add = Proc<void(__cdecl*)()>(dll, "?Reference@ShadowProgramStore@Jet@@SAXXZ");
    const auto release = Proc<void(__cdecl*)()>(dll, "?UnReference@ShadowProgramStore@Jet@@SAXXZ");
    auto& store = *Proc<Store**>(dll, "?singleton@ShadowProgramStore@Jet@@1PAV12@A");
    auto* all = Builtins(f);
    const unsigned start = all->Count();
    auto* first = get();
    Check(first && first == get() && first->GetReferenceCount() == 1, "Get lazily creates one store");
    add();
    Check(first == store && store->GetReferenceCount() == 2, "store reference");
    unsigned fixed = 0, animated = 0;
    unsigned fixedLists = 0, animatedLists = 0;
    for (unsigned i = start; i < all->Count(); ++i) {
        const auto& item = (*all)[i];
        const bool isFixed = !std::strcmp(item.name.Text(), "VolumeShadows");
        Check(isFixed || !std::strcmp(item.name.Text(), "VolumeAnimatedShadows"), "program list name");
        const auto* expected = reinterpret_cast<const char*>(retail) + (isFixed ? 0x57358 : 0x57ac0);
        Check(item.text && !std::strcmp(item.text, expected), "registered program source");
        // The quick parser registers each vertexProgram list under its own name as well as its variants.
        if (item.program == item.name) ++(isFixed ? fixedLists : animatedLists);
        else ++(isFixed ? fixed : animated);
    }
    Check(fixedLists == 1 && animatedLists == 1, "shadow program list registration");
    Check(fixed == 4 && animated == 10, "shadow program registration");
    release();
    release();
    Check(!store, "released program store");
}

// Register real RenderSystem program instances under the manager's keys. No graphics API is needed to exercise
// the pass's name/define selection, cache misses, register limit and program ownership.
VertexProgram* Register(Fixture& f, VertexProgramManager& manager, const std::string& key)
{
    using Make = VertexProgram*(__thiscall*)(void*, Display*, VertexType*, int);
    auto* p = Proc<Make>(f.render, "??0VertexProgram@Jet@@IAE@PAVDisplay@1@PAVVertexType@1@@Z")(
        Alloc::New(sizeof(VertexProgram)), f.display, nullptr, 1);
    p->SetRegisteredName(PString(key.c_str()));
    Check(manager.Register(p).code == 0, "register program");
    return p;
}

void CheckPrograms(HMODULE dll, Fixture& f, ShadowHWChunk* chunk, Store* store, bool local)
{
    const auto fixed = Proc<VertexProgram*(__cdecl*)(Store*, RenderKernel*, int, bool)>(dll,
        "?GetNonAnimatedProgram@ShadowProgramStore@Jet@@QBAPAVVertexProgram@2@PAVRenderKernel@2@W4ShadowProgramTypes@12@_N@Z");
    const auto animated = Proc<VertexProgram*(__cdecl*)(Store*, RenderKernel*, bool, int, int)>(dll,
        "?GetAnimatedProgram@ShadowProgramStore@Jet@@QBAPAVVertexProgram@2@PAVRenderKernel@2@_NHH@Z");
    const auto initialize = Proc<bool(__cdecl*)(ShadowHWChunk*, RenderKernel*)>(dll,
        "?InitializeVertexPrograms@ShadowHWChunk@Jet@@QAA_NPAVRenderKernel@2@@Z");
    auto* names = Proc<PString*>(dll, "?programNameMap@ShadowProgramStore@Jet@@1QAY01$$CBVPString@2@A");
    auto& managerSlot = Field<VertexProgramManager*>(f.display, 0x224);
    auto* saved = managerSlot;
    VertexProgramManager manager(f.display);
    managerSlot = &manager;
    auto& limit = *Proc<int*>(f.render, "?maxLocalRegs@VertexProgram@Jet@@1HA");
    const int oldLimit = limit;
    limit = 59;
    Check(!fixed(store, nullptr, 0, false) && !fixed(store, nullptr, 3, true), "unknown fixed program");
    if (local) {
        // Retail dereferences the failed lookup. Restore the list before testing a retry.
        auto* all = Builtins(f);
        const auto count = all->count;
        all->count = 0;
        Check(!fixed(store, f.kernel, 1, false), "missing fixed program");
        all->count = count;
    }
    const char* keys[] = {"triangleExtrude", "triangleExtrudeCol", "quadExtrudePoint", "quadExtrudePointCol"};
    for (int i = 0; i < 4; ++i) {
        Check(names[i].Text() && !std::strcmp(names[i].Text(), keys[i]), "program name map");
        auto* p = Register(f, manager, std::string(":") + keys[i]);
        Check(fixed(store, f.kernel, 1 + i / 2, i % 2) == p && p->GetReferenceCount() == 3, "fixed program creation");
        p->ReleaseReference();
        Check(fixed(store, nullptr, 1 + i / 2, i % 2) == p && p->GetReferenceCount() == 3, "fixed program reuse");
        p->ReleaseReference();
    }
    Check(!animated(store, f.kernel, false, 2, 15), "equal register limit rejected");
    VertexProgram* entries[15];
    for (int i = 0; i < 15; ++i) {
        auto* p = Register(f, manager, ":animParallel2Extrude:%MAXCONST:" + std::to_string(14 + i * 3));
        entries[i] = p;
        Check(animated(store, f.kernel, false, 2, i) == p && p->GetReferenceCount() == 4, "animated program creation");
        p->ReleaseReference();
    }
    for (int i = 14; i >= 0; --i) {
        Check(animated(store, nullptr, false, 2, i) == entries[i], "animated ring lookup");
        entries[i]->ReleaseReference();
    }
    auto* debug = Register(f, manager, ":animParallel2ExtrudeCol:%MAXCONST:20");
    Check(initialize(chunk, f.kernel) && chunk->GetVertexProgram(0) == entries[2] &&
          chunk->GetDebugVertexProgram() == debug, "normal and debug binding");
    if (local) {
        // Retail writes beyond the store for four weights. The local fourth row must be independent of row 2.
        auto* four = Register(f, manager, ":animParallel4Extrude:%MAXCONST:20");
        Check(animated(store, f.kernel, false, 4, 2) == four && animated(store, nullptr, false, 4, 2) == four,
              "four-weight program and cache hit");
        auto* fourColor = Register(f, manager, ":animParallel4ExtrudeCol:%MAXCONST:20");
        Check(animated(store, f.kernel, true, 4, 2) == fourColor && fourColor->GetReferenceCount() == 4,
              "four-weight color program");
        for (int invalid : {-1, 0, 5})
            Check(!animated(store, f.kernel, false, invalid, 2), "reject invalid weight count");
        Check(animated(store, nullptr, false, 2, 2) == entries[2] &&
              animated(store, nullptr, true, 2, 2) == debug, "two-weight cache survives four weights");
        entries[2]->ReleaseReference();
        debug->ReleaseReference();
        fourColor->ReleaseReference();
        fourColor->ReleaseReference();
        four->ReleaseReference();
        four->ReleaseReference();
        four->ReleaseReference();
    }
    chunk->ReleaseReference();
    Check(debug->GetReferenceCount() == 2, "debug reference release");
    debug->ReleaseReference();
    for (auto* p : entries) {
        Check(p->GetReferenceCount() == 2, "animated entry release");
        p->ReleaseReference();
    }
    managerSlot = saved;
    limit = oldLimit;
}

std::vector<unsigned> CheckChunks(HMODULE dll, Fixture& f, bool local)
{
    Vector3 positions[3]{};
    PackedVertexPWb4IN packed[3]{};
    auto* sw = Proc<ShadowSWChunk*(__thiscall*)(void*, Vector3*, int)>(dll,
        "??0ShadowSWChunk@Jet@@QAE@PAVVector3@1@H@Z")(Alloc::New(sizeof(ShadowSWChunk)), positions, 3);
    auto* hw = Proc<ShadowHWChunk*(__thiscall*)(void*, PackedVertexPWb4IN*, int)>(dll,
        "??0ShadowHWChunk@Jet@@QAE@PAUPackedVertexPWb4IN@1@H@Z")(Alloc::New(sizeof(ShadowHWChunk)), packed, 3);
    auto& store = *Proc<Store**>(dll, "?singleton@ShadowProgramStore@Jet@@1PAV12@A");
    Check(store && store->GetReferenceCount() == 1, "hardware owns program store");
    auto maxWeights = Proc<int(__cdecl*)(ShadowHWChunk*)>(dll, "?GetMaxInfluencePerVertex@ShadowHWChunk@Jet@@QBAHXZ");
    auto reset = Proc<void(__cdecl*)(ShadowHWChunk*)>(dll, "?ResetInfluenceArray@ShadowHWChunk@Jet@@QAAXXZ");
    Proc<void(__cdecl*)(ShadowHWChunk*, int)>(dll, "?SetInfluenceParameters@ShadowHWChunk@Jet@@QAAXH@Z")(hw, 2);
    hw->AddInfluenceMatrix(8);
    hw->AddInfluenceMatrix(11);
    Check(maxWeights(hw) == 2 && hw->GetInfluenceArray().Count() == 2, "packed matrix metadata");
    std::vector<unsigned> trace;
    for (GeometryChunk* chunk : {static_cast<GeometryChunk*>(sw), static_cast<GeometryChunk*>(hw)}) {
        void* data = chunk == hw ? static_cast<void*>(packed) : static_cast<void*>(positions);
        Check(chunk->GetVertexArray(2, 3) == data && chunk->GetNumVertices() == 3, "borrowed vertices");
        Check(chunk->AssignVertexType(f.display) == Field<void*>(f.display, 0x80 + (chunk == hw ? 32 : 0)),
              "display vertex declaration");
        Check(!chunk->InitializeBuffers(f.display, true) && !chunk->LoadBuffers(f.display) &&
              !chunk->CreateInstance(1, 2, 3, 4), "no owned buffers");
        chunk->DuplicateVertexArray(f.display, 3, 4);
        trace.push_back(chunk->GetVertexSize(1));
        trace.push_back(chunk->GetFlags());
        struct View { unsigned stride; void* data; };
        using Get = View*(__cdecl*)(GeometryChunk*, View*, int, int);
        for (int slot = 46; slot <= 55; ++slot) {
            for (int type : {0, 1, 2, 10, 11}) {
                View view{~0u, data};
                Check(Field<Get*>(chunk, 0)[slot](chunk, &view, type, 7) == &view, "vertex view result ABI");
                trace.push_back(view.stride);
                trace.push_back(view.data ? reinterpret_cast<unsigned>(view.data) - reinterpret_cast<unsigned>(data) : ~0u);
            }
        }
        auto* copy = chunk->CreateInstance();
        Check(copy && copy->GetVertexArray(0, 0) == data && copy->GetNumVertices() == 3, "shared instance vertices");
        if (chunk == hw) {
            Check(store->GetReferenceCount() == 2 && !maxWeights(static_cast<ShadowHWChunk*>(copy)), "instance defaults");
            auto& maps = copy->GetInfluenceArray();
            auto* block = maps.data;
            Check(maps.Count() == 2 && maps[0] != hw->GetInfluenceArray()[0], "instance matrix maps");
            reset(static_cast<ShadowHWChunk*>(copy));
            Check(!maps.Count() && maps.data == block && !block[0] && !block[1], "retained empty matrix block");
        }
        copy->ReleaseReference();
    }
    sw->ReleaseReference();
    CheckPrograms(dll, f, hw, store, local);
    Check(!store, "last chunk releases singleton");
    return trace;
}
}

int main(int argc, char** argv)
{
    if (argc != 2 || !SetDllDirectoryA(argv[1])) return 2;
    const std::string dir = std::string(argv[1]) + "\\";
    auto retail = LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str());
    auto local = LoadLibraryA((dir + "Render3DFoundation_7c.dll").c_str());
    Check(retail && local && retail != local, "load both DLLs");
    Fixture fixture;
    CheckRegistration(local, retail, fixture);
    const auto chunks = CheckChunks(local, fixture, true);
    Check(chunks == CheckChunks(retail, fixture, false), "vertex views and flags");
    const auto queue = CheckCache(local, fixture);
    Check(queue == CheckCache(retail, fixture), "cached shadow order");
    std::printf("Shadow pass: %u checks, 0 mismatches\n", checks);
}
