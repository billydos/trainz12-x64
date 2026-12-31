// Run from the isolated fixture containing both InterfaceResources DLLs and their normal dependencies.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

HMODULE Load(const char* name)
{
    HMODULE module = LoadLibraryA(name);
    if (!module) {
        std::printf("Cannot load %s: %lu\n", name, GetLastError());
        std::exit(2);
    }
    return module;
}

template <class F>
F Get(HMODULE module, const char* name)
{
    auto proc = GetProcAddress(module, name);
    if (!proc) {
        std::printf("Missing %s\n", name);
        std::exit(2);
    }
    return reinterpret_cast<F>(proc);
}

// Read the Win32 ABI independently of the rebuilt array implementation. Ignore tag padding.
struct Color {
    unsigned char open;
    unsigned position, color;
    bool operator==(const Color&) const = default;
};
struct Chunk {
    Chunk *next, *prev;
    unsigned count;
    Color entries[13];
};
struct Info { Chunk* head; };
struct String { void* data; };
static_assert(sizeof(Chunk) == 0xa8 && sizeof(Info) == 4);

struct Kernel {
    HMODULE dll = Load("KernelStandard_7c.dll");
    void(__thiscall* init)(String*, const char*) = Get<decltype(init)>(dll, "??0String@Jet@@QAE@PBD@Z");
    void(__thiscall* destroy)(String*) = Get<decltype(destroy)>(dll, "??1String@Jet@@QAE@XZ");
    const char*(__cdecl* bytes)(const String*) = Get<decltype(bytes)>(dll, "??BString@Jet@@QBAPBDXZ");
    unsigned(__cdecl* length)(const String*) = Get<decltype(length)>(dll, "?Length@AnsiString@Jet@@QBAIXZ");
};

struct Api {
    HMODULE dll;
    void(__thiscall* init)(Info*) = Get<decltype(init)>(dll, "??0FontInformation@Jet@@QAE@XZ");
    void(__thiscall* copy)(Info*, const Info*) = Get<decltype(copy)>(dll, "??0FontInformation@Jet@@QAE@ABV01@@Z");
    Info*(__thiscall* assign)(Info*, const Info*) = Get<decltype(assign)>(dll, "??4FontInformation@Jet@@QAEAAV01@ABV01@@Z");
    void(__thiscall* destroy)(Info*) = Get<decltype(destroy)>(dll, "??1FontInformation@Jet@@QAE@XZ");
    void(__cdecl* extract)(Info*, String*) = Get<decltype(extract)>(dll, "?ExtractTags@FontInformation@Jet@@QAAXAAVString@2@@Z");
    const Info*(__cdecl* list)(const Info*) = Get<decltype(list)>(dll,
        "?GetColorList@FontInformation@Jet@@QBAPBV?$FastDynamicArray@UFontColor@Jet@@$0N@U?$Less@UFontColor@Jet@@U12@@2@@2@XZ");
};

struct Result {
    std::string text;
    bool nullText;
    std::vector<unsigned> chunks;
    std::vector<Color> colors;
    bool operator==(const Result&) const = default;
};

void Require(bool ok, const char* what, const char* input)
{
    if (!ok) {
        std::printf("%s: [%s]\n", what, input);
        std::exit(1);
    }
}

Result Run(const Api& api, const Kernel& kernel, const char* input)
{
    Info source, copy, assigned;
    api.init(&source);
    api.init(&assigned);
    Result result{};
    auto snapshot = [&](const Info& info) {
        const Info* list = api.list(&info);
        Require(list == &info, "list address", input);
        const auto* chunk = list->head;
        if (chunk) {
            do {
                Require(chunk->prev->next == chunk && chunk->next->prev == chunk && chunk->count <= 13,
                        "chunk layout", input);
                result.chunks.push_back(chunk->count);
                result.colors.insert(result.colors.end(), chunk->entries, chunk->entries + chunk->count);
                chunk = chunk->next;
            } while (chunk != list->head);
        }
        result.chunks.push_back(0);
    };
    auto extract = [&](Info& info, const char* value, bool recordText = false) {
        String text;
        kernel.init(&text, value);
        api.extract(&info, &text);
        if (recordText) {
            const char* bytes = kernel.bytes(&text);
            result.nullText = !bytes;
            result.text.assign(bytes ? bytes : "", kernel.length(&text));
        }
        kernel.destroy(&text);
        snapshot(info);
    };

    snapshot(source);
    extract(assigned, "<color:ff112233>old</color>");
    extract(source, input, true);
    api.copy(&copy, &source);
    Require(api.assign(&assigned, &source) == &assigned, "assignment return", input);
    Require(!source.head || (source.head != copy.head && source.head != assigned.head && copy.head != assigned.head),
            "shared color storage", input);
    extract(source, "");
    api.destroy(&source);
    snapshot(copy);
    api.destroy(&copy);
    snapshot(assigned);
    api.assign(&assigned, &assigned);
    snapshot(assigned);
    api.destroy(&assigned);
    return result;
}

} // namespace

int main()
{
    const Kernel kernel;
    const Api original{Load(".\\InterfaceResources_7c_orig.dll")};
    const Api rebuilt{Load(".\\InterfaceResources_7c.dll")};
    std::string many;
    for (unsigned i = 0; i < 21; ++i) many += "<color:10203040>x</color>";
    const char* cases[] = {
        "", "plain", "</color>", "<color:FFabcdef>", "a<color:00000000>b</color>c",
        "<color:80ffffff><color:12345678>x</color></color>",
        "\xd0\x96\xe4\xb8\xad<color:fFeEddCc>\xf0\x9f\x9a\x82</color>!",
        "<color:><color:1><color:abc123><color:123456789A><color:zzzzzzzz>",
        "<COLOR:FF00ff00>X</COLOR><color:#ab12ff><color:0x123456>",
        "<><bad><color><:><color/:FF123456><x/color></color:></><",
        "<<color:ff001122>nested</color>", "before<color:FF00ff00", "after</color", many.c_str()
    };
    unsigned count = 0;
    for (const char* input : cases) {
        const auto expected = Run(original, kernel, input);
        const auto actual = Run(rebuilt, kernel, input);
        Require(expected == actual, "FontInformation mismatch", input);
        ++count;
    }
    FreeLibrary(rebuilt.dll);
    FreeLibrary(original.dll);
    FreeLibrary(kernel.dll);
    std::printf("FontInformation: %u cases passed\n", count);
}
