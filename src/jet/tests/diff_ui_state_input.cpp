#include <windows.h>
#include "../ui/InterfaceSystem_7c/Region.h"
#include "../ui/InterfaceSystem_7c/State.h"
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
using namespace Jet;
using namespace Jet::UI;

void Check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

template<class T> T Proc(HMODULE module, const char* name)
{
    auto proc = GetProcAddress(module, name);
    Check(proc != nullptr, name);
    return reinterpret_cast<T>(proc);
}

// State::Add, FindRegionAt and KeyDown only need the context's tree and an empty desktop hotkey list.
// Keep the active state null so no desktop input driver or renderer is involved.
struct Context {
    void* group;
    int width, height;
    void* unused[7];
    Region* first;
    Region* last;
    unsigned count;
};
struct DesktopData {
    void* prefix[4];
    Context* context;
    void* unused[14];
    void* next;
    void* prev;
    unsigned count;
};
static_assert(sizeof(Context) == 0x34 && offsetof(DesktopData, next) == 0x4c);

struct Receiver {
    int calls = 0;
    void __cdecl Handle() { ++calls; }
};

void Run(HMODULE module)
{
    alignas(State) unsigned char storage[sizeof(State)]{};
    alignas(Region) unsigned char regions[2][sizeof(Region)]{};
    auto make = Proc<Region*(__thiscall*)(void*, int)>(module, "??0Region@UI@Jet@@QAE@XZ");
    auto state = Proc<State*(__thiscall*)(void*, const PString&)>(module, "??0State@UI@Jet@@QAE@ABVPString@2@@Z")(
        storage, PString("input"));
    Region* root = make(regions[0], 1);
    Region* child = make(regions[1], 1);
    auto focus = Proc<Region*(__cdecl*)(State*)>(module, "?GetFocus@State@UI@Jet@@QAAPAVRegion@23@XZ");
    auto keyFocus = Proc<Region*(__cdecl*)(State*)>(module, "?GetKeyFocus@State@UI@Jet@@QAAPAVRegion@23@XZ");
    auto focused = Proc<bool(__cdecl*)(const Region*)>(module, "?IsFocus@Region@UI@Jet@@QBA_NXZ");
    auto refresh = Proc<bool(__cdecl*)(State*)>(module, "?IsRefresh@State@UI@Jet@@QAA_NXZ");
    auto delta = Proc<Point*>(module, "?deltaPos@State@UI@Jet@@1UPoint@3@A");
    Check(!focus(state) && !keyFocus(state) && !refresh(state), "initial focus and refresh");
    Mouse mouse{{17, 13}, 0, 0};
    state->Open(mouse, nullptr);
    state->Moved(mouse, {-4, 7});
    state->Moved(mouse, {6, -8});
    Check(delta->x == 2 && delta->y == -1, "net movement");
    state->LDown(mouse);
    Check(!delta->x && !delta->y, "left press starts a new displacement");
    state->UpdateAutomatic(mouse);
    Proc<void(__cdecl*)(State*)>(module, "?Refresh@State@UI@Jet@@QAAXXZ")(state);
    Check(refresh(state), "refresh requested");

    Context context{nullptr, 64, 32};
    DesktopData desktop{};
    desktop.context = &context;
    desktop.next = desktop.prev = &desktop.next;
    auto setDesktop = Proc<void(__cdecl*)(DesktopData*)>(module, "?SetDesktop@State@UI@Jet@@SAXPAVDesktop@23@@Z");
    setDesktop(&desktop);
    auto add = Proc<void(__cdecl*)(State*, Region*, Region*)>(module, "?Add@State@UI@Jet@@IAAXPAVRegion@23@0@Z");
    auto hit = Proc<Region*(__cdecl*)(State*, const Point&, unsigned long)>(module,
        "?FindRegionAt@State@UI@Jet@@IAAPAVRegion@23@ABUPoint@3@K@Z");
    Check(!hit(state, mouse.pos, 0), "empty desktop");
    root->SetSize(70, 30);
    child->SetPos(10, 10);
    child->SetSize(12, 8);
    add(state, root, nullptr);
    add(state, child, root);
    Check(hit(state, mouse.pos, 1) == child && hit(state, {2, 2}, 1) == root, "deepest event target");
    Check(!hit(state, {65, 2}, 0) && !hit(state, mouse.pos, 2), "desktop clipping and droppable filter");

    state->SetFocus(root);
    state->SetFocus(child);
    Check(focus(state) == child && focused(root) && focused(child), "path gains focus");
    state->SetFocus(root);
    Check(focused(root) && !focused(child), "common ancestor retains focus");
    state->SetFocus(child);
    state->LUp(mouse);
    state->RUp(mouse);
    state->CheckFocus(root);
    Check(!focus(state) && !focused(root) && !focused(child), "ancestor invalidation clears path");

    Proc<void(__cdecl*)(Region*, bool)>(module, "?SetAcceptKeyFocus@Region@UI@Jet@@QAAX_N@Z")(child, false);
    state->SetKeyFocus(child);
    Check(!keyFocus(state) && !state->CharInput({0, 'a'}), "rejected key focus and unhandled character");
    Receiver receiver;
    state->BindKey(0x1e, {1}, CallBack(&receiver, &Receiver::Handle));
    Check(!state->KeyDown({0x001e0003}) && !receiver.calls, "modified key falls through");
    Check(state->KeyDown({0x001e0001}) && receiver.calls == 1, "bound state key claims event");
    setDesktop(nullptr);
    Proc<void(__thiscall*)(State*)>(module, "??1State@UI@Jet@@MAE@XZ")(state);
    // Slot 1 on the virtual ReferenceCount base destroys the complete region without freeing stack storage.
    for (Region* region : {child, root}) {
        ReferenceCount* base = region;
        using Destroy = void*(__thiscall*)(ReferenceCount*, unsigned);
        (*reinterpret_cast<Destroy**>(base))[1](base, 0);
    }
}
} // namespace

int main()
{
    auto original = LoadLibraryA("InterfaceSystem_7c_orig.dll");
    auto rebuilt = LoadLibraryA("InterfaceSystem_7c.dll");
    Check(original && rebuilt && original != rebuilt, "interface modules");
    Run(original);
    Run(rebuilt);
    std::puts("State input: motion, hit routing, focus paths and keyboard claims passed");
}
