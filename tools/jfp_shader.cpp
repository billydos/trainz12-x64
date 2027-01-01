// Win32 61388: real display slot 85 loaders without an effect, then RS cache ownership
// with typed recording factories. No display, device, context or base factory call.
#include <jet/GfxLanguage.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Jet;
static_assert(sizeof(void*) == 4);

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "shader:%d: %s\n", __LINE__, #expr); std::exit(2); } } while (0)

// The local display tables are populated at runtime. Resolve just the installed
// function from the same-link map, not an address from a previous build.
static unsigned factoryRva(const IMAGE_NT_HEADERS& nt, const char* path, const char* prefix)
{
    FILE* file;
    CHECK(fopen_s(&file, path, "r") == 0);
    unsigned stamp = 0, address = 0;
    char line[1024], symbol[512];
    while (std::fgets(line, sizeof line, file)) {
        if (sscanf_s(line, " Timestamp is %x", &stamp) == 1) continue;
        if (sscanf_s(line, " 0001:%*x %511s %x", symbol, unsigned(sizeof symbol), &address) == 2 &&
            !std::strncmp(symbol, prefix, std::strlen(prefix))) break;
        address = 0;
    }
    CHECK(std::fclose(file) == 0 && stamp && stamp == nt.FileHeader.TimeDateStamp);
    const unsigned rva = address - nt.OptionalHeader.ImageBase;
    CHECK(address && rva < nt.OptionalHeader.SizeOfImage);
    return rva;
}

static void rejected(CGShaderLoader& loader)
{
    CHECK(!loader.GetShader("shade"));
    CHECK(!std::strcmp(loader.GetLastError(), "Cannot find/create technique named [shade]"));
    CHECK(!loader.GetShaderConstant("shade"));
    CHECK(!std::strcmp(loader.GetLastError(), "Failed to find/create shader constant [shade]"));
}

static void driver(bool gl)
{
    const char* dll = gl ? ".\\RenderOpenGL_7c.dll" : ".\\RenderDirectX9_7c.dll";
    const auto module = LoadLibraryA(dll);
    CHECK(module);
    const auto* base = reinterpret_cast<const unsigned char*>(module);
    const auto& nt = *reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    unsigned rva;
    if (nt.FileHeader.TimeDateStamp == (gl ? 0x5276f6ecu : 0x5276f6fcu)) {
        rva = gl ? 0xb680 : 0xb8e0;
        CHECK(*reinterpret_cast<const void* const*>(base + (gl ? 0x2d1f0 : 0x14f50)) == base + rva);
    } else {
        rva = gl ? factoryRva(nt, "RenderOpenGL_7c.map", "?SlotCreateShaderLoader@?")
                 : factoryRva(nt, "RenderDirectX9_7c.map", "?CreateShaderLoader@?");
    }
    // DX stores the display pointer without dereferencing it; GL ignores it.
    using Factory = CGShaderLoader*(__cdecl*)(void*);
    auto* loader = reinterpret_cast<Factory>(base + rva)(nullptr);
    CHECK(loader);
    const auto slots = *reinterpret_cast<const char* const* const*>(loader);
    for (int i = 4; i <= 5; ++i) {
        HMODULE owner;
        CHECK(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                 slots[i], &owner) && owner == module);
    }
    unsigned before, after;
    __asm mov before, esp
    auto* t = loader->CreateTechnique("shade");
    __asm mov after, esp
    CHECK(before == after && !t);
    std::printf("%s slot4 esp-delta=%u %s\n", dll, after - before, static_cast<const char*>(loader->GetLastError()));
    __asm mov before, esp
    auto* c = loader->CreateConstant("shade");
    __asm mov after, esp
    CHECK(before == after && !c);
    std::printf("%s slot5 esp-delta=%u %s\n", dll, after - before, static_cast<const char*>(loader->GetLastError()));
    rejected(*loader);
    delete loader;
    CHECK(FreeLibrary(module));
}

// Sequence numbers, not addresses: Jet can immediately reuse a released block.
static unsigned created, destroyed;
struct Lifetime {
    unsigned id = ++created;
    ~Lifetime() { destroyed = 10 * destroyed + id; }
};

// Non-exported virtuals outside the lookup contract must not be entered.
[[noreturn]] static void unexpectedSlot() { std::fputs("unexpected shader slot\n", stderr); std::exit(2); }
struct Technique final : CGShaderTechnique {
    Lifetime life;
    bool __cdecl BeginPass() override { unexpectedSlot(); }
    bool __cdecl EndPass() override { unexpectedSlot(); }
    bool __cdecl ApplyPass() override { unexpectedSlot(); }
    bool __cdecl Slot3() override { unexpectedSlot(); }
    int __cdecl IsValid() override { unexpectedSlot(); }
};
struct Constant final : CGShaderConstant {
    Lifetime life;
    int __cdecl IsValid() override { unexpectedSlot(); }
};
struct Recorder final : CGShaderLoader {
    bool bound = false;
    unsigned attempts = 0;
    bool __cdecl LoadEffect(const char*, const char* const*) override { unexpectedSlot(); }
    String* __cdecl GetProfile(String*, int) override { unexpectedSlot(); }
    void UnloadEffect() override { unexpectedSlot(); }
    CGShaderTechnique* CreateTechnique(const char* name) override
    {
        std::printf("technique %s bound=%d\n", name, bound);
        ++attempts;
        return bound ? new Technique : nullptr;
    }
    CGShaderConstant* CreateConstant(const char* name) override
    {
        std::printf("constant %s bound=%d\n", name, bound);
        ++attempts;
        return bound ? new Constant : nullptr;
    }
    void counts(unsigned n) const { CHECK(techniques.size == n && constants.size == n); }
};

static void cache()
{
    Recorder loader;
    rejected(loader);
    loader.counts(0);
    loader.bound = true;
    char key[] = "shade";
    auto* c = loader.GetShaderConstant(key);
    auto* t = loader.GetShader(key);
    CHECK(c && t);
    key[0] = 'S';
    auto* upperT = loader.GetShader(key);
    auto* upperC = loader.GetShaderConstant(key);
    CHECK(upperT && upperC && upperT != t && upperC != c);
    loader.counts(2);
    loader.bound = false;
    CHECK(loader.GetShader("shade") == t && loader.GetShaderConstant("shade") == c);
    CHECK(loader.GetShader("Shade") == upperT && loader.GetShaderConstant("Shade") == upperC);
    CHECK(loader.attempts == 6 && created == 4 && !destroyed);
    loader.Release();
    loader.counts(0);
    CHECK(destroyed == 3241); // techniques first, then constants; each in strcmp order
    loader.Release();
    CHECK(destroyed == 3241);
    CHECK(!std::strcmp(loader.GetLastError(), "Failed to find/create shader constant [shade]"));
    std::printf("cache hits=4 release=%u error=%s\n", destroyed, static_cast<const char*>(loader.GetLastError()));
    loader.bound = true;
    CHECK(loader.GetShader("shade") && loader.GetShaderConstant("shade"));
    loader.counts(1);
    CHECK(loader.attempts == 8 && created == 6);
}

int main()
{
    driver(false);
    driver(true);
    cache();
    CHECK(destroyed == 324156);
    std::printf("rebind created=%u destruction=%u\n", created, destroyed);
    std::puts("complete");
}
