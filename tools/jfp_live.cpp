// JFP2: ordinary-name Win32 process. Only invoke known signatures, never arbitrary scanned slots.
#include <jet/InputSystem.h>
#include <jet/Modifier.h>
#include <jet/Plugin.h>
#include <jet/VCall.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <new>
#include <string>

using namespace Jet;
static_assert(sizeof(void*) == 4);
using Byte = unsigned char;
struct Registry : PluginBase { using PluginBase::LookupPluginType; };

static void require(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL %s (%lu)\n", message, GetLastError());
        std::exit(2);
    }
}

static unsigned rva(HMODULE m, const void* p)
{
    return reinterpret_cast<unsigned>(p) - reinterpret_cast<unsigned>(m);
}

static bool mapped(const void* p, unsigned bytes, bool code)
{
    MEMORY_BASIC_INFORMATION q{};
    if (!VirtualQuery(p, &q, sizeof q) || q.State != MEM_COMMIT || q.Type != MEM_IMAGE ||
        q.Protect & (PAGE_GUARD | PAGE_NOACCESS) || (code && !(q.Protect & 0xf0))) return false;
    return static_cast<const Byte*>(p) + bytes <= static_cast<Byte*>(q.BaseAddress) + q.RegionSize;
}

// Follow only unconditional near jumps and image-backed absolute import cells.
static const Byte* resolve(const Byte* p)
{
    for (int i = 0; i != 8 && mapped(p, 6, true); ++i) {
        if (*p == 0xe9) {
            int delta;
            std::memcpy(&delta, p + 1, 4);
            p += 5 + delta;
        } else if (p[0] == 0xff && p[1] == 0x25) {
            const Byte** cell;
            std::memcpy(&cell, p + 2, 4);
            if (!mapped(cell, 4, false)) break;
            p = *cell;
        } else break;
    }
    return p;
}

static void address(const Byte* p)
{
    HMODULE owner;
    char path[MAX_PATH];
    if (!mapped(p, 1, true) || !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(p), &owner)) {
        std::printf("\t%s", p ? "noncode" : "null");
        return;
    }
    require(GetModuleFileNameA(owner, path, MAX_PATH) != 0, "owner");
    std::printf("\t%s:%x", std::strrchr(path, '\\') + 1, rva(owner, p));
}

static void dump(unsigned id, HMODULE m, const Byte* const* table, unsigned count)
{
    MEMORY_BASIC_INFORMATION q{};
    require(mapped(table, 4 * count, false) && VirtualQuery(table, &q, sizeof q) && q.AllocationBase == m,
            "table bounds/owner");
    for (unsigned i = 0; i < count; ++i) {
        std::printf("slot\t%u\t%x\t%u", id, rva(m, table), i);
        address(table[i]);
        address(resolve(table[i]));
        std::putchar('\n');
    }
}

static void display(unsigned id, HMODULE m, const char* name, unsigned count)
{
    PluginType* factory = nullptr;
    UId group(count == 155 ? "FA4A2250-6BCC-4642-ADE6-FCDA23A80123" : "6174F22A-5087-4ec6-B82F-1C98A354777A");
    auto result = Registry::LookupPluginType(&factory, group, PString(name));
    require(!result.code && factory && factory->GetName() == PString(name), name);
    auto* p = VCall<Byte*>(factory, 12);
    require(p && !std::strcmp(VCall<const char*>(p, 24), count == 155 ? "DirectX9" : "OpenGL"), name);
    auto* counted = static_cast<ReferenceCount*>(reinterpret_cast<PluginInstance*>(p + 4));
    require(dynamic_cast<void*>(counted) == p, "display complete object");
    dump(id, m, *reinterpret_cast<const Byte* const**>(p), count);
    factory->ReleaseReference();
    require(counted->ReleaseReference(), "display release");
}

#include "jfp_direct.inl"

// Only these DirectInput calls leave Jet. Give each real Jet effect a distinct recorder.
struct JoystickRecorder;
struct ForceRecorder {
    void** table;
    JoystickRecorder* device;
    unsigned starts, releases;
};

struct JoystickRecorder {
    void** table;
    unsigned commands, created, stopped;
    ForceRecorder effects[14];  // cross the 13-pointer list block boundary
};

static HRESULT __stdcall command(JoystickRecorder* device, unsigned value)
{
    constexpr unsigned expected[] = {2, 1, 4, 8, 32, 16};
    require(device->commands < _countof(expected) && value == expected[device->commands++], "force command order");
    if (!device->created) std::printf("command\t%u\n", value);
    return device->created && value == 2 ? E_FAIL : S_OK;
}

static HRESULT __stdcall acquire(void*) { return S_OK; }
static HRESULT __stdcall enumAxes(void*, void*, void*, DWORD) { return S_OK; }

static ULONG __stdcall releaseEffect(ForceRecorder* e)
{
    require(++e->releases == 1, "duplicate effect release");
    return 0;
}

static HRESULT __stdcall startEffect(ForceRecorder* e, DWORD iterations, DWORD solo)
{
    require(iterations == 1 && !solo && ++e->starts == 1, "effect start");
    return S_OK;
}

static HRESULT __stdcall stopEffect(ForceRecorder* e)
{
    auto& device = *e->device;
    require(e->starts == 1 && device.commands == 1 && device.stopped < device.created &&
            e == &device.effects[device.stopped++], "effect stop order");
    return device.stopped == 1 ? E_FAIL : S_OK;  // a failed stop must not end the walk
}

static HRESULT __stdcall createEffect(JoystickRecorder* device, const GUID&, const unsigned* desc,
                                     ForceRecorder** out, void*)
{
    static void* slots[11]{};
    slots[2] = reinterpret_cast<void*>(&releaseEffect);
    slots[7] = reinterpret_cast<void*>(&startEffect);
    slots[8] = reinterpret_cast<void*>(&stopEffect);
    slots[10] = reinterpret_cast<void*>(&acquire);  // Download
    require(desc[0] == 0x38 && desc[7] == 2 && desc[11] == 16 && desc[12] &&
            *reinterpret_cast<const unsigned*>(desc[12]) == 123, "force descriptor");
    require(device->created < _countof(device->effects), "effect count");
    *out = &device->effects[device->created++];
    (*out)->table = slots;
    (*out)->device = device;
    return S_OK;
}

static void joystick(void* table)
{
    auto input = GetModuleHandleA("InputSystem_7c.dll");
    auto ctor = reinterpret_cast<void(__thiscall*)(void*, void*)>(GetProcAddress(input, "??0InputDevice@Jet@@QAE@PAVInputDriver@1@@Z"));
    auto dtor = reinterpret_cast<void(__thiscall*)(void*)>(GetProcAddress(input, "??1InputDevice@Jet@@UAE@XZ"));
    auto attach = reinterpret_cast<bool(__cdecl*)(void*, void*)>(GetProcAddress(input, "?Attach@ForceEffect@Jet@@QAA_NPAV12@@Z"));
    require(ctor && dtor && attach, "input device exports");
    unsigned obj[0x2cc / 4]{};
    ctor(obj, nullptr);
    const unsigned saved = obj[0];
    unsigned caps[][4] = {{7, 0, 1, 2}, {1, ~0u, 4, 0}, {2, 0, 8, 0}, {4, 0, 0, 16},
                          {5, 0, 0x20, ~0x3ffu}, {6, 0, 0x40, 0}, {7, 0, 0, 0x80},
                          {8, 0, 0x100, 0}, {9, 0, 0, 0x200}};
    void* slots[23]{};
    slots[4] = reinterpret_cast<void*>(&enumAxes);
    slots[7] = reinterpret_cast<void*>(&acquire);
    slots[18] = reinterpret_cast<void*>(&createEffect);
    slots[22] = reinterpret_cast<void*>(&command);
    JoystickRecorder device{};
    device.table = slots;
    obj[0] = reinterpret_cast<unsigned>(table);
    obj[0x238 / 4] = reinterpret_cast<unsigned>(&device);
    obj[0x2c8 / 4] = 8;
    require(!VCall<unsigned*>(obj, 28), "empty capabilities");
    obj[0x2b8 / 4] = 1;
    obj[0x2bc / 4] = _countof(caps);
    obj[0x2c0 / 4] = reinterpret_cast<unsigned>(caps);
    for (unsigned flag : {0u, 8u}) {
        obj[0x2c8 / 4] = flag;
        auto* list = VCall<unsigned*>(obj, 28);
        std::printf("enumerate\t%u\t%u\t%u\n", flag, list ? list[0] : 0, list ? list[1] : 0);
        require(flag ? list && list[0] == 7 && list[1] == 18 && !list[2] && !list[3] : !list,
                "enumeration gate and sentinel");
        if (list) Alloc::Delete(list);
        VCall<void>(obj, 32);
        VCall<void>(obj, 36);
        for (unsigned offset : {40u, 44u}) for (bool on : {true, false}) VCall<void>(obj, offset, on);
        require(device.commands == (flag ? 6u : 0u), "empty list command gate");
    }
    device.commands = 0;

    obj[0x238 / 4] = 0;
    obj[0x2b8 / 4] = _countof(caps);
    const unsigned expected[] = {7, 18, 1, 8, 2, 32, 4, 64, 5, 0, 6, 4, 7, 1, 8, 128, 9, 256, 0, 0};
    auto* list = VCall<unsigned*>(obj, 28);
    require(list && !std::memcmp(list, expected, sizeof expected), "capability order, masks and sentinel");
    std::fprintf(stderr, "capabilities");
    for (unsigned i = 0; i < _countof(expected); i += 2) std::fprintf(stderr, "\t%u:%u", list[i], list[i + 1]);
    std::fputc('\n', stderr);
    Alloc::Delete(list);
    obj[0x238 / 4] = reinterpret_cast<unsigned>(&device);

    ForceInfo info;
    info.type = ForceInfo::SAWTOOTH_UP;
    info.params[0] = 123;
    info.params[1] = info.params[2] = info.params[3] = 0;
    info.triggerButton = 1;
    info.triggerRepeat = 500000;
    unsigned* active[_countof(device.effects)]{};
    for (auto& e : active) {
        e = VCall<unsigned*>(obj, 52, &info, 0u);
        require(e && e[3] == 1 && e[0x94 / 4] == 0x3f000000 && VCall<bool>(e, 8) && !VCall<bool>(e, 20),
                "created effect, last matching mask and repeat interval");
        require(VCall<bool>(e, 24, 1u, false) && (e[0x8c / 4] & 12) == 4, "infinite duration");
    }
    require(VCall<bool>(active[0], 36) && !VCall<bool>(active[0], 20), "deferred load");
    obj[0x2c8 / 4] |= 1;
    require(VCall<bool>(active[0], 36) && VCall<bool>(active[0], 20), "downloaded effect");

    // No device, disabled, enabled. Poison the high bytes of the Win32 bool stack words.
    for (unsigned mode : {0u, 1u, 2u}) {
        obj[0x238 / 4] = mode ? reinterpret_cast<unsigned>(&device) : 0;
        obj[0x2c8 / 4] = mode == 1 ? 0 : 8;
        VCall<void>(obj, 32);
        VCall<void>(obj, 36);
        for (unsigned offset : {40u, 44u})
            for (unsigned on : {0xa5a5a501u, 0xa5a5a500u}) VCall<void>(obj, offset, on);
        require(device.commands == (mode == 2 ? 6u : 0u), "command gate");
        require(device.stopped == (mode == 2 ? _countof(active) : 0u), "active list stop gate");
        for (auto* e : active)
            require((reinterpret_cast<Byte*>(e)[0x8c] & 12) == (mode == 2 ? 0 : 4), "restart flags");
    }
    require(attach(active[0], active[1]) && VCall<bool>(active[0], 8), "attached valid effect");
    VCall<void>(active[1], 12);
    require(!VCall<bool>(active[0], 8) && VCall<bool>(active[0], 20), "invalid child, parent still loaded");
    VCall<void>(obj, 64);  // CriticalShutdown removes and invalidates each entry
    require(!obj[0x2c4 / 4] && obj[0x10 / 4] == 1, "empty list and balanced device references");
    for (auto* e : active) {
        require(!VCall<bool>(e, 8) && e[1] == 1, "invalidated effect with only caller reference");
        require(reinterpret_cast<ReferenceCount*>(e)->ReleaseReference(), "final effect release");
    }
    for (const auto& e : device.effects) require(e.releases == 1, "effect release");
    std::fprintf(stderr, "active\t%u\tstopped and released\tchild invalidation\tdeferred and acquired load\n", device.stopped);
    obj[0] = saved;
    dtor(obj);
}

static void effect(void* table)
{
    auto input = GetModuleHandleA("InputSystem_7c.dll");
    auto ctor = reinterpret_cast<void(__thiscall*)(void*, void*)>(GetProcAddress(input, "??0ForceEffect@Jet@@QAE@PAVInputDevice@1@@Z"));
    auto dtor = reinterpret_cast<void(__thiscall*)(void*)>(GetProcAddress(input, "??1ForceEffect@Jet@@MAE@XZ"));
    require(ctor && dtor, "ForceEffect exports");
    unsigned obj[0x9c / 4]{};
    ctor(obj, nullptr);
    unsigned saved = obj[0];
    obj[0] = reinterpret_cast<unsigned>(table);
    for (unsigned flags = 0; flags < 4; ++flags) {
        obj[0x8c / 4] = flags;
        const bool valid = VCall<bool>(obj, 8), loaded = VCall<bool>(obj, 20);
        std::printf("effect\t%u\t%d\t%d\n", flags, valid, loaded);
        require(valid && loaded == (flags == 1), "effect validity independent of loaded flags");
    }
    obj[0] = saved;
    dtor(obj);
}

static void modifiers()
{
    ModifierHost host;
    Modifier modifier;
    PString name("probe");
    auto sample = [&](void* obj, unsigned slot, auto arg) {
        int result = 0x12345678;
        auto* returned = VCall<int*>(obj, slot * 4, &result, arg);
        std::printf("result\t%s\t%u\t%x\t%s\n", obj == &modifier ? "modifier" : "host", slot, result,
                    returned == &result ? "buffer" : returned ? "other" : "null");
        require(!returned && result == 0x12345678, "base modifier must not construct a hidden result");
    };
    sample(&host, 2, &modifier);
    sample(&host, 7, &name);
    sample(&host, 8, &modifier);
    sample(&host, 10, 0.25f);
    sample(&modifier, 8, 0.25f);
}

int main(int argc, char** argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    const bool local = argc == 2 && !std::strcmp(argv[1], "solo");
    char name[256], action[64], path[MAX_PATH], expected[MAX_PATH];
    unsigned id, offset, count;
    while (scanf_s("%255s", name, unsigned(sizeof name)) == 1 && std::strcmp(name, "end")) {
        HMODULE m = LoadLibraryA(name);
        require(m && GetModuleFileNameA(m, path, MAX_PATH) && GetFullPathNameA(name, MAX_PATH, expected, nullptr)
                && !_stricmp(path, expected), name);
        std::printf("module\t%s\t%s\n", name, path);
    }
    PluginCollection keep(UId(0));
    modifiers();
    while (scanf_s("%u%255s%x%u%63s", &id, name, unsigned(sizeof name), &offset, &count,
                   action, unsigned(sizeof action)) == 5) {
        auto m = GetModuleHandleA(name);
        require(m != nullptr, name);
        auto* p = reinterpret_cast<Byte*>(m) + offset;
        if (!std::strcmp(action, "vb")) {
            require((count == 2 || count == 3) && mapped(p, 4 * count, false), "vbtable");
            auto* values = reinterpret_cast<int*>(p);
            std::printf("vb\t%u", id);
            for (unsigned i = 0; i != count; ++i) std::printf("\t%d", values[i]);
            std::putchar('\n');
        } else if (!std::strcmp(action, "slots")) {
            dump(id, m, reinterpret_cast<const Byte* const*>(p), count);
        } else if (!std::strcmp(action, "effect")) effect(p);
        else if (!std::strcmp(action, "joystick")) {
            packets(p, DEVICE_JOYSTICK, local);
            joystick(p);
        } else if (!std::strcmp(action, "mouseData")) packets(p, DEVICE_MOUSE, local);
        else if (!std::strcmp(action, "keyData")) packets(p, DEVICE_KEYBOARD, local);
        else display(id, m, action, count);
    }
    std::puts("complete");
}
