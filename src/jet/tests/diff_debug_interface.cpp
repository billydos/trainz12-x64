// Run once per Win32 fixture, with the original DLL names in both directories.
#include <jet/FastDynamicArray.h>
#include <jet/Math.h>
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
unsigned checks;

void Check(bool ok, const char* what)
{
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s (%u)\n", what, checks);
        std::exit(1);
    }
}

template<class T>
T Get(HMODULE dll, const char* name)
{
    auto entry = GetProcAddress(dll, name);
    Check(entry != nullptr, name);
    return reinterpret_cast<T>(entry);
}

// Both objects consist only of the vptr. Call the exports directly, including protected members.
struct Object { FARPROC* table; };
using Init = Object*(__thiscall*)(Object*);
using Copy = Object*(__thiscall*)(Object*, const Object*);
using Delete = void*(__thiscall*)(Object*, unsigned);
using Cameras = Jet::FastDynamicArray<Object*, 13>;
static_assert(sizeof(Cameras::Chunk) == 0x40);

void CheckObject(Object& object, FARPROC* table, Copy copy, Copy assign, const char* name)
{
    Check(object.table == table, "constructor vptr");
    const auto* locator = reinterpret_cast<const unsigned*>(table[-1]);
    const auto* type = reinterpret_cast<const char*>(locator[3]);
    Check(!locator[1] && !locator[2] && !std::strcmp(type + 8, name), "RTTI name and offset");
    Object source{nullptr};
    Object target{};
    Check(copy(&target, &source) == &target && target.table == table, "copy installs class vptr");
    Check(assign(&source, &object) == &source && !source.table, "assignment preserves destination vptr");
}

void CheckCameras(HMODULE dll)
{
    auto make = Get<Init>(dll, "??0DebugAccess@Jet@@IAE@XZ");
    auto destroy = Get<void(__thiscall*)(Object*)>(dll, "??1DebugAccess@Jet@@MAE@XZ");
    auto accessTable = Get<FARPROC*>(dll, "??_7DebugAccess@Jet@@6B@");
    Object access{};
    Check(make(&access) == &access, "access constructor");
    CheckObject(access, accessTable, Get<Copy>(dll, "??0DebugAccess@Jet@@QAE@ABV01@@Z"),
                Get<Copy>(dll, "??4DebugAccess@Jet@@QAEAAV01@ABV01@@Z"), ".?AVDebugAccess@Jet@@");
    auto deleting = reinterpret_cast<Delete>(accessTable[0]);
    auto* scalar = static_cast<Object*>(Jet::Alloc::New(sizeof(Object)));
    Check(deleting(make(scalar), 1) == scalar, "scalar deletion");
    auto* block = static_cast<unsigned*>(Jet::Alloc::New(sizeof(unsigned) + 2 * sizeof(Object)));
    *block = 2;
    auto* first = reinterpret_cast<Object*>(block + 1);
    make(first);
    make(first + 1);
    Check(deleting(first, 3) == block, "vector deletion returns allocation base");

    auto camera = Get<Init>(dll, "??0DebugResetCamera@Jet@@QAE@XZ");
    auto table = Get<FARPROC*>(dll, "??_7DebugResetCamera@Jet@@6B@");
    Object objects[29];
    for (auto& obj : objects) camera(&obj);
    CheckObject(objects[0], table, Get<Copy>(dll, "??0DebugResetCamera@Jet@@QAE@ABV01@@Z"),
                Get<Copy>(dll, "??4DebugResetCamera@Jet@@QAEAAV01@ABV01@@Z"), ".?AVDebugResetCamera@Jet@@");
    Check(table[0] == Get<FARPROC>(dll, "?ResetCamera@DebugResetCamera@Jet@@UAAXABVVector3@2@0@Z") &&
          table[1] == Get<FARPROC>(dll, "?ResetCamera@DebugResetCamera@Jet@@UAAXXZ"), "camera slots");
    using Reset = void(__cdecl*)(Object*, const Jet::Vector3&, const Jet::Vector3&);
    reinterpret_cast<Reset>(table[0])(objects, {1, 2, 3}, {4, 5, 6});
    reinterpret_cast<void(__cdecl*)(Object*)>(table[1])(objects);
    Check(objects[0].table == table, "default callbacks preserve object");

    using Change = void(__cdecl*)(Object*, Object*);
    auto add = Get<Change>(dll, "?AddResetCameraObject@DebugAccess@Jet@@QAAXPAVDebugResetCamera@2@@Z");
    auto remove = Get<Change>(dll, "?RemoveResetCameraObject@DebugAccess@Jet@@QAAXPAVDebugResetCamera@2@@Z");
    auto& ring = *Get<Cameras*>(dll, "?resetCameraArray@DebugAccess@Jet@@1V?$FastDynamicArray@PAVDebugResetCamera@Jet@@$0N@U?$Less@PAVDebugResetCamera@Jet@@PAV12@@2@@2@A");
    Check(!ring.head, "initially empty");
    add(&access, nullptr);
    add(&access, nullptr);
    Check(ring.head->count == 1 && !ring.head->data[0], "unique null");
    remove(&access, nullptr);
    for (int i = 0; i < 28; ++i) add(&access, objects + i);
    add(&access, objects + 14);
    remove(&access, objects + 28);
    auto* a = ring.head;
    auto* b = a->next;
    auto* c = b->next;
    Check(a->prev == c && b->prev == a && c->prev == b && c->next == a, "three linked chunks");
    Check(a->count == 13 && b->count == 13 && c->count == 2, "growth and duplicate suppression");
    int n = 0;
    for (auto i = ring.First(); i != ring.End(); ++i) Check(*i == objects + n++, "registration order");
    remove(&access, objects + 17);
    add(&access, objects + 17);
    Check(b->count == 12 && b->data[4] == objects + 18 && c->count == 3 && c->data[2] == objects + 17,
          "only the affected chunk shifts; reinsertion appends");
    for (int i = 13; i < 26; ++i) remove(&access, objects + i);
    Check(a->next == c && c->prev == a, "unlink middle");
    for (int i = 0; i < 13; ++i) remove(&access, objects + i);
    Check(ring.head == c && c->prev == c && c->next == c, "advance head");
    remove(&access, objects + 27);
    remove(&access, objects + 26);
    Check(!ring.head, "remove last");
    for (auto& obj : objects) add(&access, &obj);
    destroy(&access);
    Check(access.table == accessTable && ring.head && ring.head->prev->count == 3, "ring outlives access");
    // Leave the non-owning ring populated for the DLL's exit handler.
}

using SetBool = void(__cdecl*)(bool);
using GetBool = bool(__cdecl*)();
using SetMask = void(__cdecl*)(unsigned long);
using GetMask = unsigned long(__cdecl*)();

struct Flag {
    bool& data;
    SetBool set;
    GetBool toggle;
    GetBool get;
};

void CheckFlags(HMODULE dll)
{
#define FLAG(name, field) { *Get<bool*>(dll, "?" #field "@DebugAccess@Jet@@1_NA"), \
                            Get<SetBool>(dll, "?Set" #name "@DebugAccess@Jet@@SAX_N@Z"), \
                            Get<GetBool>(dll, "?Toggle" #name "@DebugAccess@Jet@@SA_NXZ"), \
                            Get<GetBool>(dll, "?Get" #name "@DebugAccess@Jet@@SA_NXZ") }
    const Flag switches[] = {FLAG(PortalState, portalState), FLAG(PortalDebugMode, portalDebugMode),
                             FLAG(WireOnTexture, wireOnTexture), FLAG(GlobalBoundingVolumes, globalBoundingVolumes)};
#undef FLAG
    for (int i = 0; i < 4; ++i)
        Check(switches[i].data == (i == 0) && switches[i].get() == (i == 0), "initial flag");
    for (int bits = 0; bits < 16; ++bits) {
        for (int i = 0; i < 4; ++i) switches[i].set((bits & (1 << i)) != 0);
        for (int i = 0; i < 4; ++i) {
            const auto& flag = switches[i];
            const bool value = (bits & (1 << i)) != 0;
            Check(flag.data == value && flag.get() == value, "independent flags");
            Check(flag.toggle() != value && flag.data != value, "toggle returns new state");
            flag.data = value;
            Check(flag.get() == value, "flag data write");
        }
    }
    auto& mask = *Get<unsigned long*>(dll, "?boundingVolumeMask@DebugAccess@Jet@@1KA");
    auto get = Get<GetMask>(dll, "?GetBoundingVolumeMask@DebugAccess@Jet@@SAKXZ");
    auto set = Get<SetMask>(dll, "?SetBoundingVolumeMask@DebugAccess@Jet@@SAXK@Z");
    auto test = Get<bool(__cdecl*)(unsigned long)>(dll, "?CheckBoundingVolumeMask@DebugAccess@Jet@@SA_NK@Z");
    Check(!get() && !mask, "initial mask");
    set(0x80000005);
    Check(mask == 0x80000005 && test(0x80000000) && test(6) && !test(2) && !test(0), "mask intersection");
    auto flags = Get<int*>(dll, "?controlFlags@DebugAccess@Jet@@1PAHA");
    auto read = Get<int(__cdecl*)(int)>(dll, "?GetControlFlag@DebugAccess@Jet@@SAHH@Z");
    auto write = Get<void(__cdecl*)(int, int)>(dll, "?SetControlFlag@DebugAccess@Jet@@SAXHH@Z");
    Check(read(-2) == 0x010101, "packed debug switches");
    for (int i = 0; i < 10; ++i) {
        Check(!flags[i] && !read(i), "initial control flag");
        write(i, -500 - i);
        Check(flags[i] == -500 - i, "control flag storage");
        flags[i] = 100 + i;
        Check(read(i) == 100 + i, "control flag data write");
    }
    write(10, 123);
    Check(!read(10) && !read(100) && read(9) == 109, "upper bound");
    Check(static_cast<unsigned long>(read(-1)) == mask, "preceding mask word");
    write(-1, 41);
    Check(get() == 41, "signed flag index");
}

void CheckRender(HMODULE dll)
{
    HMODULE render = LoadLibraryA("Render3DCore_7c.dll");
    Check(render != nullptr, "Render3DCore_7c");
    auto& show = *Get<bool*>(dll, "?globalBoundingVolumes@DebugAccess@Jet@@1_NA");
    auto& mask = *Get<unsigned long*>(dll, "?boundingVolumeMask@DebugAccess@Jet@@1KA");
    show = true;
    mask = 0xf0000111;
    Check(Get<GetBool>(render, "?GetShowAllBoundingVolumes@DebugRender@Jet@@SA_NXZ")() &&
          Get<GetMask>(render, "?GetShowAllBoundingTestMask@DebugRender@Jet@@SAKXZ")() == mask,
          "Render3DCore reads exported data");
    Get<SetBool>(render, "?SetShowAllBoundingVolumes@DebugRender@Jet@@SAX_N@Z")(false);
    Get<SetMask>(render, "?SetBoundingVolumesTestMask@DebugRender@Jet@@SAXK@Z")(0x4321);
    Check(!show && mask == 0x4321, "Render3DCore writes exported data");
    FreeLibrary(render);
}
}  // namespace

int main()
{
    Jet::PString name("NULL");
    Check(name.node != nullptr, "KernelStandard cache");
    const int refs = name.node->refs;
    HMODULE dll = LoadLibraryA("DebugInterface_7c.dll");
    Check(dll && name.node->refs == refs + 1, "module attach interns NULL");
    Get<void(__cdecl*)()>(dll, "JetGetPluginsDebugInterface")();
    CheckFlags(dll);
    CheckCameras(dll);
    Check(FreeLibrary(dll) && name.node->refs == refs, "detach releases NULL");
    dll = LoadLibraryA("DebugInterface_7c.dll");
    Check(dll && name.node->refs == refs + 1, "reattach");
    CheckRender(dll);
    FreeLibrary(dll);
    std::printf("DebugInterface: %u checks\n", checks);
}
