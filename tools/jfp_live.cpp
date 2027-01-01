// JFP2: ordinary-name Win32 process. Only invoke known signatures, never arbitrary scanned slots.
#include <jet/Modifier.h>
#include <jet/Plugin.h>
#include <jet/VCall.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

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

static HRESULT __stdcall command(void*, unsigned value)
{
    std::printf("command\t%u\n", value);
    return S_OK;
}

static void joystick(void* table)
{
    // Controlled receiver storage, one capability, empty effect list, recording device only.
    unsigned obj[0x2cc / 4]{}, caps[] = {7, 0, 1, 2};
    void* slots[23]{};
    slots[22] = reinterpret_cast<void*>(&command);
    void** device = slots;
    obj[0] = reinterpret_cast<unsigned>(table);
    obj[0x238 / 4] = reinterpret_cast<unsigned>(&device);
    obj[0x2b8 / 4] = 1;
    obj[0x2c0 / 4] = reinterpret_cast<unsigned>(caps);
    for (unsigned flag : {0u, 8u}) {
        obj[0x2c8 / 4] = flag;
        auto* list = VCall<unsigned*>(obj, 28);
        std::printf("enumerate\t%u\t%u\t%u\n", flag, list ? list[0] : 0, list ? list[1] : 0);
        if (list) Alloc::Delete(list);
        VCall<void>(obj, 32);
        VCall<void>(obj, 36);
        for (unsigned offset : {40u, 44u}) for (bool on : {true, false}) VCall<void>(obj, offset, on);
    }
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
        std::printf("effect\t%u\t%d\t%d\n", flags, VCall<bool>(obj, 8), VCall<bool>(obj, 20));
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
    };
    sample(&host, 2, &modifier);
    sample(&host, 7, &name);
    sample(&host, 8, &modifier);
    sample(&host, 10, 0.25f);
    sample(&modifier, 8, 0.25f);
}

int main()
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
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
        else if (!std::strcmp(action, "joystick")) joystick(p);
        else display(id, m, action, count);
    }
    std::puts("complete");
}
