#include <windows.h>
#include "../ui/InterfaceSystem_7c/Region.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
using Jet::CallBack;
using Jet::Point;
using Jet::PString;
using Jet::UI::Region;

void Check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "Region input: %s\n", message);
        std::exit(1);
    }
}

template<class T> T Get(HMODULE dll, const char* name)
{
    auto proc = GetProcAddress(dll, name);
    Check(proc != nullptr, name);
    return reinterpret_cast<T>(proc);
}

using Toggle = void(__cdecl*)(Region*, bool);
using Query = bool(__cdecl*)(const Region*);
struct Tree { Region *first, *last; unsigned count; };
using Link = void(__cdecl*)(Region*, Region*, Tree*);

// Keep the module's actual vtable except for the virtual being observed.
void**& Table(Region* region) { return *reinterpret_cast<void***>(region); }

struct Travel {
    Region* recipient;
    Region** remaining;
    const Point* point;
    bool click;
    unsigned calls;
};
Travel travel;

bool __cdecl Receive(Region* self, Region** path, const Point& point)
{
    Check(self == travel.recipient && path == travel.remaining && &point == travel.point, "dispatch path and point identity");
    ++travel.calls;
    return true;
}

bool __cdecl ReceiveUp(Region* self, Region** path, const Point& point, bool click)
{
    Check(click == travel.click, "LUp click argument");
    return Receive(self, path, point);
}

void TestTravel(Region* root, Region* middle, Region* leaf)
{
    void** original = Table(leaf);
    void* slots[74];
    std::memcpy(slots, original, sizeof slots);
    Table(leaf) = slots;
    Region* path[] = {nullptr, leaf, middle};
    const Point point{-41, 301};
    using Mouse = bool(__cdecl*)(Region*, Region**, const Point&);
    using Up = bool(__cdecl*)(Region*, Region**, const Point&, bool);
    for (unsigned i = 0; i < 10; ++i) {
        travel = {leaf, path, &point, false, 0};
        if (i == 5) {
            auto up = reinterpret_cast<Up>(Table(root)[i]);
            Check(!up(root, path + 2, point, true), "unhandled LUp");
            slots[i] = reinterpret_cast<void*>(&ReceiveUp);
            Check(up(root, path + 2, point, false), "LUp false flag");
            travel.click = true;
            Check(up(root, path + 2, point, true) && travel.calls == 2, "LUp true flag");
        } else {
            auto event = reinterpret_cast<Mouse>(Table(root)[i]);
            Check(!event(root, path + 2, point), "unhandled mouse event");
            slots[i] = reinterpret_cast<void*>(&Receive);
            Check(event(root, path + 2, point) && travel.calls == 1, "mouse slot and return propagation");
        }
        slots[i] = original[i];
    }
    Table(leaf) = original;
}

struct Focus {
    Region* region;
    Query focused;
    unsigned& order;
    unsigned id;
    void __cdecl Got() { Check(focused(region), "focus before callback"); order = order * 10 + id; }
    void __cdecl Lost() { Check(!focused(region), "blur before callback"); order = order * 10 + id + 2; }
};

void TestFocus(HMODULE dll, Region* root, Region* child)
{
    auto focused = Get<Query>(dll, "?IsFocus@Region@UI@Jet@@QBA_NXZ");
    const PString got("OnGotFocus"), lost("OnLostFocus");
    unsigned order = 0;
    Focus a{root, focused, order, 1}, b{child, focused, order, 2};
    CallBack onGot(&a, &Focus::Got), onLost(&a, &Focus::Lost);
    root->SetCallback(got, onGot);
    root->SetCallback(lost, onLost);
    root->SetCallback(PString("OnClick"), onLost);
    child->SetCallback(got, CallBack(&b, &Focus::Got));
    child->SetCallback(lost, CallBack(&b, &Focus::Lost));
    Check(onGot.Target()->refs == 2 && onLost.Target()->refs == 2, "focus callback ownership");
    Check(!root->GetCallback(got) && !root->GetCallback(lost), "base callback lookup");
    Region* path[] = {nullptr, child};
    Check(!root->GotFocus(path + 1) && !root->GotFocus(path + 1) && order == 1212, "repeated focus notification");
    Check(!root->LostFocus(path + 1) && order == 121234, "focus loss order");
    root->SetDisabled(true);
    order = 0;
    Check(!root->GotFocus(path + 1) && focused(root) && order == 2, "disabled still forwards focus");
    Check(!root->LostFocus(path + 1) && !focused(root) && order == 24, "disabled still forwards blur");
    root->SetDisabled(false);
    root->SetCallback(got, {});
    root->SetCallback(lost, {});
    child->SetCallback(got, {});
    child->SetCallback(lost, {});
    Check(onGot.Target()->refs == 1 && onLost.Target()->refs == 1, "clearing callbacks releases ownership");
}

struct FocusTarget { void** table; Region* target; unsigned calls; };
void __cdecl SetTarget(FocusTarget* desktop, Region* target)
{
    desktop->target = target;
    ++desktop->calls;
}

void TestKeyboard(HMODULE dll, Region* root, Region* child)
{
    auto setDesktop = Get<void(__cdecl*)(void*)>(dll, "?SetDesktop@Region@UI@Jet@@SAXPAVDesktop@23@@Z");
    auto previous = Get<void*(__cdecl*)()>(dll, "?GetDesktop@Region@UI@Jet@@SAPAVDesktop@23@XZ")();
    auto accept = Get<Toggle>(dll, "?SetAcceptKeyFocus@Region@UI@Jet@@QAAX_N@Z");
    auto accepted = Get<Query>(dll, "?IsAcceptKeyFocus@Region@UI@Jet@@QBA_NXZ");
    auto focus = Get<Toggle>(dll, "?SetKeyFocus@Region@UI@Jet@@QAAX_N@Z");
    void* slots[22]{};
    slots[21] = reinterpret_cast<void*>(&SetTarget);
    FocusTarget desktop{slots, child, 0};
    setDesktop(&desktop);
    Check(!root->GotKeyFocus() && !desktop.target && desktop.calls == 1, "parentless key focus");
    Check(!child->GotKeyFocus() && desktop.target == root && desktop.calls == 2, "delegate to parent");
    accept(child, false);
    Check(!accepted(child) && desktop.calls == 2, "unfocused rejection");
    focus(child, true);
    accept(child, false);
    Check(!desktop.target && desktop.calls == 3, "reject while focused");
    accept(child, true);
    focus(child, false);
    Check(accepted(child) && desktop.calls == 3, "accept does not acquire focus");
    setDesktop(previous);
    Check(child->LostKeyFocus() && !child->KeyPress({0x1e0001}) && !child->CharInput({1, 'a'}), "keyboard defaults");
    Check(child->Timer() && child->IsOpaque() && !child->DragGotFocus(nullptr, true), "timer, opacity and drag defaults");
}

unsigned initOrder;
bool __cdecl FailChild(Region*) { initOrder = initOrder * 10 + 1; return false; }
bool __cdecl InitParent(Region*) { initOrder = initOrder * 10 + 2; return true; }

void Run(HMODULE dll)
{
    auto init = Get<Region*(__thiscall*)(void*, int)>(dll, "??0Region@UI@Jet@@QAE@XZ");
    auto destroy = Get<void(__thiscall*)(Region*)>(dll, "??_DRegion@UI@Jet@@QAEXXZ");
    auto add = Get<Link>(dll, "?Add@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    auto del = Get<Link>(dll, "?Del@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    alignas(Region) unsigned char storage[3][sizeof(Region)]{};
    Region *root = init(storage[0], 1), *a = init(storage[1], 1), *b = init(storage[2], 1);
    Tree tree{};
    add(root, a, &tree);
    add(root, b, &tree);
    TestTravel(root, a, b);
    TestFocus(dll, root, a);
    TestKeyboard(dll, root, a);

    auto disabled = Get<Query>(dll, "?IsDisabled@Region@UI@Jet@@QBA_NXZ");
    Get<Toggle>(dll, "?SetSubControl@Region@UI@Jet@@QAAX_N@Z")(b, true);
    root->SetDisabled(true);
    Check(disabled(root) && !disabled(a) && disabled(b), "only subcontrols inherit disabled");
    root->SetDisabled(false);
    Check(!disabled(root) && !disabled(b), "re-enable subcontrol");
    auto stipple = Get<Toggle>(dll, "?SetStippled@Region@UI@Jet@@QAAX_N@Z");
    auto stippled = Get<Query>(dll, "?IsStippled@Region@UI@Jet@@QBA_NXZ");
    stipple(root, true);
    Check(stippled(root) && !stippled(a) && !stippled(b), "stipple is local");
    stipple(root, false);
    Check(!stippled(root), "clear stipple");

    void** original = Table(root);
    void* slots[74];
    std::memcpy(slots, original, sizeof slots);
    slots[24] = reinterpret_cast<void*>(&InitParent);
    Table(root) = slots;
    void* childSlots[74];
    std::memcpy(childSlots, original, sizeof childSlots);
    childSlots[25] = reinterpret_cast<void*>(&FailChild);
    Table(a) = Table(b) = childSlots;
    initOrder = 0;
    Check(root->InitAll() && initOrder == 12, "failed child stops siblings but not parent Init");
    Table(root) = Table(a) = Table(b) = original;
    del(root, b, &tree);
    del(root, a, &tree);
    destroy(b);
    destroy(a);
    destroy(root);
}
}  // namespace

int main()
{
    HMODULE retail = LoadLibraryA("InterfaceSystem_7c_orig.dll");
    HMODULE local = LoadLibraryA("InterfaceSystem_7c.dll");
    Check(retail && local && retail != local, "load both UI modules");
    Run(retail);
    Run(local);
    std::puts("Region: mouse paths, focus, callbacks, keyboard and child dispatch passed");
}
