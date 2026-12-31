// Run in the isolated Win32 fixture. Use a real render kernel and its root layer, without a window.
#include "UiRenderFixture.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

unsigned checks;

void Check(bool ok, const char* what)
{
    ++checks;
    if (!ok) {
        std::printf("Failed: %s\n", what);
        std::exit(1);
    }
}

template <class F>
F Get(HMODULE dll, const char* name)
{
    auto entry = GetProcAddress(dll, name);
    Check(entry != nullptr, name);
    return reinterpret_cast<F>(entry);
}

// Win32 ABI, independent of the rebuilt UI class and array implementations.
struct Sprite {
    FARPROC* table;
    void *next, *prev;
    const char* nameNode;
    int priority;
    unsigned flags;
    void *kernel, *group;
    unsigned overlayFlags;
    unsigned overlay[6];
    unsigned spriteCount, spriteCapacity;
    void* sprites;
    unsigned managerFlags;
    unsigned count, capacity;
    void** controls;
};
static_assert(sizeof(Sprite) == 0x58);

using Init = void*(__thiscall*)(void*);
using Copy = void*(__thiscall*)(void*, const void*);
using Drop = void(__thiscall*)(void*);
using Change = void(__thiscall*)(Sprite*, void*);
using Dispatch = void(__cdecl*)(Sprite*);
using Deleting = void*(__thiscall*)(void*, unsigned);

void TestArray(Init create, FARPROC* table, unsigned stride)
{
    auto* storage = static_cast<unsigned*>(Jet::Alloc::New(sizeof(unsigned) + 2 * stride));
    *storage = 2;
    auto* first = reinterpret_cast<char*>(storage + 1);
    create(first);
    create(first + stride);
    Check(reinterpret_cast<Deleting>(table[0])(first, 3) == storage, "vector deleting destructor");
}

// Slot 1 can change the list during dispatch. Slot 2 logs the same ID with the opposite sign.
struct Probe {
    Probe(std::vector<int>& log, int id) : log(log), id(id) {}
    virtual ~Probe() = default;
    virtual int Update()
    {
        log.push_back(id);
        if (change) change(sprite, target);
        return id;
    }
    virtual int Visible() { log.push_back(-id); return id; }
    std::vector<int>& log;
    int id;
    Change change = nullptr;
    Sprite* sprite = nullptr;
    Probe* target = nullptr;
};

#define SHARE "?$SharedInstance@VInterfaceSprite@UI@Jet@@UMultiThreaded@SingletonPolicy@3@UDefaultCreate@53@UDefaultDelete@53@@Jet@@"

std::vector<int> Exercise(const char* file, void* kernel)
{
    HMODULE dll = LoadLibraryA(file);
    Check(dll != nullptr, file);
    const auto table = Get<FARPROC*>(dll, "??_7InterfaceSprite@UI@Jet@@6B@");
    const auto controlTable = Get<FARPROC*>(dll, "??_7InterfaceSpriteControl@UI@Jet@@6B@");
    const auto add = Get<Change>(dll, "?AddUIControl@InterfaceSprite@UI@Jet@@IAEXPAVInterfaceSpriteControl@23@@Z");
    const auto remove = Get<Change>(dll, "?RemoveUIControl@InterfaceSprite@UI@Jet@@IAEXPAVInterfaceSpriteControl@23@@Z");
    const auto update = Get<Dispatch>(dll, "?UpdateUIControls@InterfaceSprite@UI@Jet@@QAAXXZ");
    const auto visible = Get<Dispatch>(dll, "?UpdateUIVisible@InterfaceSprite@UI@Jet@@QAAXXZ");
    const auto assign = Get<Copy>(dll, "??4InterfaceSprite@UI@Jet@@QAEAAV012@ABV012@@Z");
    auto& instance = *Get<Sprite**>(dll, "?sharedInstance@" SHARE "0PAVInterfaceSprite@UI@2@A");
    auto& refs = *Get<unsigned long*>(dll, "?referenceCount@" SHARE "0KA");
    Check(!instance && !refs, "initial share");

    Sprite sprite{}, copy{};
    const auto init = Get<Init>(dll, "??0InterfaceSprite@UI@Jet@@IAE@XZ");
    init(&sprite);
    Check(sprite.table == table && sprite.kernel == kernel && sprite.group, "sprite dispatch and parent");
    Check(!std::strcmp(sprite.nameNode + 0x18, "InterfaceSpriteManager") && sprite.priority == 11000,
          "layer name and priority");
    Check((sprite.flags & 3) == 1 && (sprite.overlayFlags & 2) && (sprite.managerFlags & 3) == 2,
          "visibility, viewport and aspect");
    auto& layers = *reinterpret_cast<unsigned*>(static_cast<char*>(sprite.group) + 0x28);
    Check(layers == 1 && !sprite.count && !sprite.capacity && !sprite.controls, "empty layer registered");
    Jet::VCall<void>(&sprite, 0x08, 0.125f);
    Check(Jet::VCall<bool>(&sprite, 0x28), "CanRender");
    Jet::VCall<void>(&sprite, 0x18);
    update(&sprite);
    visible(&sprite);

    std::vector<int> log;
    Probe first(log, 1), middle(log, 2), last(log, 3);
    add(&sprite, &first);
    add(&sprite, &middle);
    Get<Copy>(dll, "??0InterfaceSprite@UI@Jet@@QAE@ABV012@@Z")(&copy, &sprite);
    Check(copy.table == table && copy.controls != sprite.controls && copy.count == 2 && copy.capacity == 128,
          "copy owns a separate pointer array");
    remove(&copy, &last);
    visible(&copy);
    for (unsigned i = 2; i < 128; ++i) add(&sprite, &middle);
    first.sprite = &sprite;
    first.change = add;
    first.target = &last;
    update(&sprite);
    Check(sprite.count == 129 && sprite.capacity == 256 && log.back() == 3, "append across growth during update");
    Check(assign(&copy, &sprite) == &copy && copy.count == 129 && copy.capacity == 256, "assignment grows storage");
    first.change = remove;
    first.target = &first;
    update(&sprite);
    remove(&sprite, &middle);
    Check(sprite.count == 127 && sprite.controls[126] == &last && copy.controls[0] == &first,
          "remove first match only, preserve order and copy");
    visible(&sprite);
    visible(&copy);
    assign(&copy, &copy);
    Check(!copy.count && copy.capacity == 256, "self-assignment clears but keeps storage");
    reinterpret_cast<Deleting>(copy.table[0])(&copy, 0);
    Get<Drop>(dll, "??1InterfaceSprite@UI@Jet@@UAE@XZ")(&sprite);
    TestArray(init, table, sizeof(Sprite));
    Check(!layers && !instance && !refs, "independent sprite released");

    const auto control = Get<Init>(dll, "??0InterfaceSpriteControl@UI@Jet@@QAE@XZ");
    const auto drop = Get<Drop>(dll, "??1InterfaceSpriteControl@UI@Jet@@UAE@XZ");
    const auto acquire = Get<Init>(dll, "??0" SHARE "IAE@XZ");
    const auto release = Get<Drop>(dll, "??1" SHARE "IAE@XZ");
    FARPROC *a, *b, *clone;
    control(&a);
    TestArray(control, controlTable, sizeof(a));
    Sprite* shared = instance;
    Check(shared && shared->table == table && layers == 1 && refs == 1, "first control creates shared sprite");
    Check(Get<Sprite*(__cdecl*)()>(dll, "?Instance@" SHARE "KAAAVInterfaceSprite@UI@2@XZ")() == shared,
          "exported Instance");
    control(&b);
    Check(a == controlTable && b == a && instance == shared && refs == 2 && shared->count == 2 &&
          shared->controls[0] == &a && shared->controls[1] == &b, "controls register in construction order");
    for (unsigned i : {1u, 2u})
        Check(reinterpret_cast<int(__thiscall*)(void*)>(a[i])(&a) == 0, "default control callbacks");
    update(shared);
    visible(shared);
    Get<Copy>(dll, "??0InterfaceSpriteControl@UI@Jet@@QAE@ABV012@@Z")(&clone, &a);
    Check(clone == a && refs == 2 && shared->count == 2, "control copy does not acquire or register");
    Check(Get<Copy>(dll, "??4InterfaceSpriteControl@UI@Jet@@QAEAAV012@ABV012@@Z")(&a, &b) == &a && refs == 2,
          "control assignment");
    // The copied control still releases a share in its destructor. Supply that reference explicitly.
    char extra, hold;
    acquire(&extra);
    acquire(&hold);
    Check(Get<Copy>(dll, "??4" SHARE "QAEAAV01@ABV01@@Z")(&hold, &extra) == &hold && refs == 4,
          "share assignment has no ownership side effect");
    drop(&clone);
    drop(&a);
    Check(refs == 2 && shared->count == 1 && shared->controls[0] == &b, "only the live control remains");
    reinterpret_cast<Deleting>(b[0])(&b, 0);
    Check(refs == 1 && !shared->count && layers == 1, "explicit share keeps the layer alive");
    release(&hold);
    Check(!refs && !layers && instance == shared, "last release removes layer without clearing the data export");
    return log;
}
#undef SHARE

}  // namespace

int main()
{
    UiRenderFixture fixture;
    const auto expected = Exercise("InterfaceSystem_7c_orig.dll", fixture.kernel);
    const auto actual = Exercise("InterfaceSystem_7c.dll", fixture.kernel);
    Check(expected == actual, "callback order including mutation and duplicates");
    std::printf("UI sprite: %u checks, %zu callbacks\n", checks, actual.size());
}
