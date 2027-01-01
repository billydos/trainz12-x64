// Build twice: the x86 host and a passive DLL loaded between KernelStandard and DebugInterface.
#include <windows.h>
#include <jet/PString.h>

using Cache = Jet::PStringCache;
static_assert(sizeof(void*) == 4 && offsetof(Cache, liveRefs) == 4 && offsetof(Cache, bucketCount) == 0x1c);

struct Watch {
    HANDLE output;
    HANDLE nodes;
    Cache** slot;
    Cache* initial;
};

#ifdef JFP_DETACH
extern "C" {
__declspec(dllexport) Watch jfpWatch{};
}

static bool saveNodes(const Cache* cache)
{
    int total = 0;
    for (int i = 0; i < cache->bucketCount; ++i) {
        const auto& bucket = cache->buckets[i];
        auto* node = bucket.head;
        for (int j = 0; j < bucket.count; ++j, node = node->next) {
            if (!node || node->refs < 0) return false;
            if (!node->refs) continue;
            DWORD header[] = {DWORD(node->refs), node->length};
            DWORD written;
            if (!WriteFile(jfpWatch.nodes, header, sizeof header, &written, nullptr) || written != sizeof header ||
                !WriteFile(jfpWatch.nodes, node->text, node->length, &written, nullptr) || written != node->length)
                return false;
            total += node->refs;
        }
    }
    return total == cache->liveRefs;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID reserved)
{
    // Normal process termination only. No loader calls, Jet calls, locks or CRT output here.
    if (reason == DLL_PROCESS_DETACH && reserved && jfpWatch.output) {
        char record[] = "event\tsame_cache\tlive_refs_hex\nprocess-detach\t0\t--------\n";
        if (*jfpWatch.slot == jfpWatch.initial) {
            if (!saveNodes(jfpWatch.initial)) return TRUE;
            unsigned refs = jfpWatch.initial->liveRefs;
            char* digits = record + sizeof(record) - 10;
            digits[-2] = '1';
            for (int i = 7; i >= 0; --i, refs >>= 4) digits[i] = "0123456789abcdef"[refs & 15];
        }
        DWORD written;
        WriteFile(jfpWatch.output, record, sizeof(record) - 1, &written, nullptr);
    }
    return TRUE;
}
#else
#include <cstdio>
#include <cstdlib>
#include <cstring>

static void check(bool ok, const char* what)
{
    if (ok) return;
    std::fprintf(stderr, "Failed: %s (last Win32 error: %lu)\n", what, GetLastError());
    std::exit(1);
}

static void owner(HMODULE module, const void* address)
{
    HMODULE image = nullptr;
    check(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             static_cast<const char*>(address), &image) && image == module, "export owner");
}

static HMODULE load(const char* name)
{
    const bool present = GetModuleHandleA(name) != nullptr;
    HMODULE module = LoadLibraryA(name);
    check(module != nullptr, name);
    char path[MAX_PATH], expected[MAX_PATH];
    DWORD n = GetModuleFileNameA(module, path, MAX_PATH);
    check(n && n < MAX_PATH, name);
    std::printf("%s\t%s\tpath\t%s\n", present ? "already-mapped" : "load", name, path);
    n = GetFullPathNameA(name, MAX_PATH, expected, nullptr);
    check(n && n < MAX_PATH && !_stricmp(path, expected) && GetModuleHandleA(name) == module, name);
    std::printf("owner\t%s\tbase\t%p\n", name, static_cast<void*>(module));
    FARPROC first = GetProcAddress(module, MAKEINTRESOURCEA(1));
    check(first != nullptr, "ordinal 1");
    owner(module, reinterpret_cast<const void*>(first));
    std::printf("owner\t%s\tordinal_1_rva\t%lx\n", name, DWORD(first) - DWORD(module));
    return module;
}

template <class T>
static T symbol(HMODULE module, const char* name)
{
    auto address = reinterpret_cast<void*>(GetProcAddress(module, name));
    check(address != nullptr, name);
    owner(module, address);
    std::printf("owner\t%p\t%s\t%lx\n", static_cast<void*>(module), name, DWORD(address) - DWORD(module));
    return reinterpret_cast<T>(address);
}

int main(int argc, char** argv)
{
    const bool all = argc >= 2 && !std::strcmp(argv[1], "all");
    check(argc == 1 || (all && argc <= 3), "usage: jfp_startup.exe [all [last.dll]]");
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    check(SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32), "DLL path");
    std::puts("event\tmodule\tfield\tvalue");
    HMODULE crt = GetModuleHandleA("msvcr80.dll");
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(crt, path, MAX_PATH);
    check(crt && n && n < MAX_PATH, "VC80 preload");
    std::printf("preload\tmsvcr80.dll\tpath\t%s\n", path);

    const char* ksName = "KernelStandard_7c.dll";
    const char* diName = "DebugInterface_7c.dll";
    check(!GetModuleHandleA(ksName) && !GetModuleHandleA(diName), "clean graph");
    HMODULE ks = load(ksName);
    auto slot = symbol<Cache**>(ks, "?cache@PString@Jet@@0PAVPStringCache@2@A");
    auto tls = symbol<void**>(ks, "?singleton@ThreadLocalStorage@Jet@@0PAV12@A");
    auto tid = symbol<DWORD*>(ks, "?mainThreadId@Thread@Jet@@0IA");
    auto done = symbol<bool*>(ks, "?isFinished@PString@Jet@@0_NA");
    Cache* cache = *slot;
    void* singleton = *tls;
    check(cache && singleton && cache->bucketCount == 997, "cache and TLS");
    std::printf("attach\t%s\tbuckets\t%d\nattach\t%s\tmain_tid\t%lu\n", ksName, cache->bucketCount, ksName, *tid);
    auto snapshot = [&](const char* name) {
        check(*slot == cache && *tls == singleton && *tid == GetCurrentThreadId() && !*done, "foundation state");
        std::printf("snapshot\t%s\tlive_refs\t%d\n", name, cache->liveRefs);
        std::fflush(stdout);
        return cache->liveRefs;
    };
    const int baseline = snapshot(ksName);
    auto watch = symbol<Watch*>(load("jfp_detach.dll"), "jfpWatch");
    auto attach = [&] {
        HMODULE di = load(diName);
        check(snapshot(diName) == baseline + 1, "DebugInterface retain");
        auto state = symbol<bool*>(di, "?portalState@DebugAccess@Jet@@1_NA");
        auto toggle = symbol<bool(__cdecl*)()>(di, "?TogglePortalState@DebugAccess@Jet@@SA_NXZ");
        check(*state, "fresh portal state");
        if (!all) check(!toggle() && !*state, "portal state write");
        std::printf("attach\t%s\tportal_true_then_toggle\t%s\n", diName, all ? "not toggled" : "false");
        return di;
    };
    HMODULE di = attach();
    if (!all) {
        // Only this leaf, before registration of any cameras, controllers or dependent DLLs.
        check(FreeLibrary(di) && !GetModuleHandleA(diName), "DebugInterface unload");
        check(snapshot("after-unload") == baseline, "DebugInterface release");
        attach();
    } else {
        const char* rest[] = {
            "Kernel_7c.dll", "KernelResource_7c.dll", "KernelResources_7c.dll", "InputSystem_7c.dll",
            "InputWin32_7c.dll", "InputDirectX_7c.dll", "RenderSystem_7c.dll", "Render2DCore_7c.dll",
            "Render3DCore_7c.dll", "Render3DFoundation_7c.dll", "Render3DExtension_7c.dll", "WaterSystem_7c.dll",
            "RenderDirectX9_7c.dll", "RenderOpenGL_7c.dll", "InterfaceResources_7c.dll", "InterfaceSystem_7c.dll",
            "DebugSupport_7c.dll"
        };
        bool reached = argc == 2;
        for (auto name : rest) {
            load(name);
            snapshot(name);
            if (argc == 3 && !_stricmp(name, argv[2])) {
                reached = true;
                break;
            }
        }
        check(reached, "unknown last DLL");
    }
    HANDLE output = CreateFileA("exit.tsv", GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    check(output != INVALID_HANDLE_VALUE, "fresh exit.tsv");
    HANDLE nodes = CreateFileA("nodes.bin", GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    check(nodes != INVALID_HANDLE_VALUE, "fresh nodes.bin");
    *watch = {output, nodes, slot, cache}; // Held until process termination.
    std::printf("return\thost\tmode\t%s\n", all ? "all" : "leaf");
    return 0;
}
#endif
