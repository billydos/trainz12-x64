#include <windows.h>
#include <jet/Config.h>

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
using namespace Jet;

void Require(bool ok, const char* what)
{
    if (!ok) {
        std::printf("Region properties: %s\n", what);
        std::exit(1);
    }
}

template <class F>
F Get(HMODULE dll, const char* name)
{
    auto proc = GetProcAddress(dll, name);
    Require(proc != nullptr, name);
    return reinterpret_cast<F>(proc);
}

struct Region { alignas(4) unsigned char storage[0xa8]{}; };
struct Tree { Region *first, *last; unsigned count; };
static_assert(sizeof(Tree) == 12);

struct Api {
    HMODULE dll;
    // The constructor takes the hidden most-derived flag. Destroy via the complete-object thunk.
    void(__thiscall* init)(Region*, int) = Get<decltype(init)>(dll, "??0Region@UI@Jet@@QAE@XZ");
    void(__thiscall* destroy)(Region*) = Get<decltype(destroy)>(dll, "??_DRegion@UI@Jet@@QAEXXZ");
    bool(__cdecl* get)(const Region*, ConfigData&, bool) = Get<decltype(get)>(dll,
        "?GetProperties@Region@UI@Jet@@UBA_NAAVConfigData@3@_N@Z");
    bool(__cdecl* set)(Region*, const ConfigData&, Tree*) = Get<decltype(set)>(dll,
        "?SetProperties@Region@UI@Jet@@UAA_NABVConfigData@3@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    void(__cdecl* add)(Region*, Region*, Tree*) = Get<decltype(add)>(dll,
        "?AddExisting@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    void(__cdecl* del)(Region*, Region*, Tree*) = Get<decltype(del)>(dll,
        "?Del@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
};

struct Output : ConfigData::Writer {
    std::string bytes;
    unsigned long Write(const void* data, unsigned long size, unsigned long count) override
    {
        bytes.append(static_cast<const char*>(data), size * count);
        return count;
    }
};

void Run(const char* file, Output& output)
{
    HMODULE dll = LoadLibraryA(file);
    Require(dll != nullptr, file);
    Api api{dll};
    Tree tree{};
    Region root, child;
    api.init(&root, 1);
    api.init(&child, 1);
    auto save = [&](bool all, int children) {
        ConfigData data;
        Require(api.get(&root, data, all), "GetProperties");
        Require(data.Count(PString("Node")) == children, "child filtering");
        Require(data.WriteBin(output, 1), "binary snapshot");
        return data;
    };
    save(false, 0);
    save(true, 0);

    ConfigData initial;
    initial(PString("Id")) << 73u;
    Require(api.set(&child, initial, &tree), "child id");
    api.add(&root, &child, &tree);
    ConfigData input;
    input(PString("Id")) << 0xf0000012u;
    input(PString("Name")) << PString("Panel");
    input(PString("ToolTip")) << PString("Open panel");
    input(PString("Mask")) << PString("panel-mask");
    input(PString("DefaultGraphics")) << PString("panel-default");
    input(PString("Region")) << Rect{-91, 13, 420, 252};
    auto& relative = input(PString("Relative"));
    relative(PString("Offset")) << Rect{31, -15, 54, -3};
    relative(PString("FixedX")) << true;
    relative(PString("FixedH")) << true;
    relative(PString("SetY")) << true;
    relative(PString("SetW")) << true;
    auto& flags = input(PString("RegionFlags"));
    flags << 0xb5c9accau;
    flags(PString("RegionFlagsEx")) << 0x80000024u;
    flags(PString("Bool")) << true;
    flags(PString("Masked")) << false;
    flags(PString("Shadow")) << true;
    flags(PString("NoKeyFocus")) << false;
    auto& node = input(PString("Node"), PString("Region"));
    node(PString("Id")) << 73u;
    node(PString("Name")) << PString("Nested");
    node(PString("RegionFlags"))(PString("Sub")) << true;
    Require(api.set(&root, input, &tree), "nested properties");
    ConfigData saved = save(true, 1);
    save(false, 1);

    // Missing keys preserve state, an empty mask clears it, and unknown booleans are false.
    ConfigData patch;
    patch(PString("Mask"));
    patch(PString("Relative"))(PString("SetY")) << PString("invalid");
    patch(PString("RegionFlags"))(PString("Visible")) << false;
    auto& update = patch(PString("Node"), PString("NotARegisteredType"));
    update(PString("Id")) << 73u;
    update(PString("RegionFlags"))(PString("Sub")) << false;
    Require(api.set(&root, patch, &tree), "existing node matched by id");
    save(true, 1);
    save(false, 0);

    // A child's failed load does not abort its parent.
    update(PString("Node"), PString("NotARegisteredType"))(PString("Id")) << 97u;
    Require(api.set(&root, patch, &tree), "nested factory failure");
    save(true, 1);
    Require(api.set(&root, saved, &tree), "restore saved properties");
    save(true, 1);

    // No UI factories registered in this fixture: a new node cannot be materialized.
    ConfigData bad;
    bad(PString("Name")) << PString("BeforeFailure");
    bad(PString("Node"), PString("NotARegisteredType"))(PString("Id")) << 97u;
    Require(!api.set(&root, bad, &tree), "unavailable child factory");
    save(true, 1);
    api.del(&root, &child, &tree);
    api.destroy(&child);
    api.destroy(&root);
    FreeLibrary(dll);
}
}  // namespace

int main()
{
    Output expected, actual;
    Run("InterfaceSystem_7c_orig.dll", expected);
    Run("InterfaceSystem_7c.dll", actual);
    Require(expected.bytes == actual.bytes, "serialized ConfigData mismatch");
    std::puts("Region properties match");
}
