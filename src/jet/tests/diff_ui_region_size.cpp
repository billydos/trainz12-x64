// Win32 fixture: exercise exported methods and virtual dispatch on each DLL's own Region objects.
#include <jet/Math.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using Jet::Point;
using Jet::Rect;
using Jet::Size;

void Require(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "Region size: %s\n", message);
        std::exit(1);
    }
}

template<class F>
F Get(HMODULE dll, const char* name)
{
    auto proc = GetProcAddress(dll, name);
    Require(proc != nullptr, name);
    return reinterpret_cast<F>(proc);
}

struct Region { alignas(4) unsigned char storage[0xa8]; };
struct Tree { Region *first, *last; unsigned count; };
static_assert(sizeof(Tree) == 12);
using Link = void(__cdecl*)(Region*, Region*, Tree*);
using Pair = void(__cdecl*)(Region*, int, int);
using ReadPair = void(__cdecl*)(Region*, int&, int&);
using Position = void(__cdecl*)(Region*, const Point&);
using Dimensions = void(__cdecl*)(Region*, const Size&);
using Relative = void(__cdecl*)(Region*, bool, int);
using Action = void(__cdecl*)(Region*);

std::vector<int> Exercise(const char* file)
{
    HMODULE dll = LoadLibraryA(file);
    Require(dll != nullptr, file);
    const auto init = Get<Region*(__thiscall*)(Region*, int)>(dll, "??0Region@UI@Jet@@QAE@XZ");
    const auto drop = Get<void(__thiscall*)(Region*)>(dll, "??_DRegion@UI@Jet@@QAEXXZ");
    const auto add = Get<Link>(dll, "?Add@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    const auto del = Get<Link>(dll, "?Del@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    const auto getPos = Get<ReadPair>(dll, "?GetPos@Region@UI@Jet@@QBAXAAH0@Z");
    const auto getSize = Get<ReadPair>(dll, "?GetSize@Region@UI@Jet@@QBAXAAH0@Z");
    const auto setPos = Get<Pair>(dll, "?SetPos@Region@UI@Jet@@UAAXHH@Z");
    const auto setSize = Get<Pair>(dll, "?SetSize@Region@UI@Jet@@UAAXHH@Z");
    const auto resizeTo = Get<Pair>(dll, "?ResizeTo@Region@UI@Jet@@QAAXHH@Z");
    const auto resize = Get<Dimensions>(dll, "?Resize@Region@UI@Jet@@QAAXABUSize@3@@Z");
    const auto move = Get<Position>(dll, "?Move@Region@UI@Jet@@QAAXABUPoint@3@@Z");
    const auto moveTo = Get<Position>(dll, "?MoveTo@Region@UI@Jet@@UAAXABUPoint@3@@Z");
    const auto moveDelta = Get<Position>(dll, "?MoveDelta@Region@UI@Jet@@UAAXABUPoint@3@@Z");
    const auto moveAbs = Get<Position>(dll, "?MoveToAbs@Region@UI@Jet@@QAAXABUPoint@3@@Z");
    const auto anchor = Get<Action>(dll, "?ResetAnchor@Region@UI@Jet@@QAAXXZ");
    const auto sub = Get<void(__cdecl*)(Region*, bool)>(dll, "?SetSubControl@Region@UI@Jet@@QAAX_N@Z");
    const auto clamp = Get<void(__cdecl*)(Region*, Rect&)>(dll, "?ClampPos@Region@UI@Jet@@UAAXAAURect@3@@Z");
    const auto drag = Get<void(__cdecl*)(Region*, const Point&, int)>(dll, "?Resize@Region@UI@Jet@@QAAXABUPoint@3@W4Handle@Rect@3@@Z");
    const auto lookup = Get<int(__cdecl*)(Region*, const Point&)>(dll, "?LookupResizeHandle@Region@UI@Jet@@QAA?AW4Handle@Rect@3@ABUPoint@3@@Z");
    const auto toggle = Get<void(__cdecl*)(Region*, int)>(dll, "?ToggleRelativeFlag@Region@UI@Jet@@QAAXW4Handle@Rect@3@@Z");
    const auto update = Get<Action>(dll, "?UpdateRelativeFlags@Region@UI@Jet@@QAAXXZ");
    const auto relative = Get<Action>(dll, "?SetRelative@Region@UI@Jet@@QAAXXZ");
    const auto fixed = Get<Action>(dll, "?SetFixed@Region@UI@Jet@@QAAXXZ");
    const auto clear = Get<Action>(dll, "?ClearRelative@Region@UI@Jet@@QAAXXZ");
    const auto layout = Get<Action>(dll, "?Newsize@Region@UI@Jet@@UAAXXZ");
    const auto offsets = Get<Rect&(__cdecl*)(Region*)>(dll, "?GetOffsRect@Region@UI@Jet@@QAAAAURect@3@XZ");
    const auto dirty = Get<bool(__cdecl*)(Region*)>(dll, "?IsDirty@Region@UI@Jet@@QBA_NXZ");
    const auto absolute = Get<Point*(__cdecl*)(Region*, Point*)>(dll, "?GetAbsPos@Region@UI@Jet@@QBA?BUPoint@3@XZ");
    const auto hit = Get<Region*(__cdecl*)(Region*, const Point&, const Rect&, const Rect&, unsigned long)>(
        dll, "?FindRegionAt@Region@UI@Jet@@QAAPAV123@ABUPoint@3@ABURect@3@1K@Z");

    Tree tree{};
    Region parent{}, child{}, sibling{};
    init(&parent, 1);
    init(&child, 1);
    init(&sibling, 1);
    add(&parent, &child, &tree);
    setPos(&parent, 31, 17);
    setSize(&parent, 180, 120);
    setPos(&child, 11, 9);
    setSize(&child, 40, 30);
    std::vector<int> trace;
    auto record = [&](const Rect& r) { trace.insert(trace.end(), {r.x, r.y, r.w, r.h}); };
    auto snapshot = [&](Region* r) {
        Rect bounds{};
        getPos(r, bounds.x, bounds.y);
        getSize(r, bounds.w, bounds.h);
        record(bounds);
        Point p{};
        absolute(r, &p);
        trace.insert(trace.end(), {p.x, p.y, dirty(r)});
    };
    snapshot(&child);
    sub(&child, true);
    anchor(&child);
    move(&child, {9, -15});
    snapshot(&child);
    moveDelta(&child, {-3, 5});
    snapshot(&child);
    moveDelta(&child, {17, 7});
    snapshot(&child);
    moveTo(&child, {141, 91});
    snapshot(&child);
    moveTo(&child, {142, 92});
    snapshot(&child);
    moveAbs(&child, {16, 133});
    snapshot(&child);
    Rect oversized{-5, -6, 200, 125};
    clamp(&child, oversized);
    record(oversized);

    setPos(&child, 13, 7);
    anchor(&child);
    for (int handle : {1, 2, 4, 8, 5, 6, 9, 10, 0, 3, 7}) {
        drag(&child, {3, -4}, handle);
        snapshot(&child);
        drag(&child, {47, 33}, handle);
        snapshot(&child);
    }
    for (Rect r : {Rect{0, 0, 40, 30}, Rect{13, 7, 40, 30}, Rect{2, 2, 9, 7}}) {
        setPos(&child, r.x, r.y);
        setSize(&child, r.w, r.h);
        for (int y : {-2, 0, 4, 5, 6, 7, 10, 15, 25, 26, 29, 36})
            for (int x : {-1, 0, 4, 5, 6, 9, 10, 13, 20, 35, 36, 39, 52})
                trace.push_back(lookup(&child, {31 + r.x + x, 17 + r.y + y}));
    }

    // Test clipping both at the parent's edge and at a narrower incoming clip.
    setPos(&child, 160, 101);
    setSize(&child, 40, 30);
    const Rect screen{0, 0, 640, 480};
    const Rect clip{196, 120, 10, 9};
    Get<void(__cdecl*)(Region*, const Rect&)>(dll, "?SetClipping@Region@UI@Jet@@QAAXABURect@3@@Z")(&child, clip);
    Rect current{};
    Get<Rect*(__cdecl*)(Region*, Rect*)>(dll, "?GetClipping@Region@UI@Jet@@QAA?AURect@3@XZ")(&child, &current);
    record(current);
    for (const Rect& limit : {screen, clip}) {
        for (int y : {117, 118, 120, 128, 129, 136, 137}) {
            for (int x : {190, 191, 195, 196, 205, 206, 210, 211}) {
                Region* found = hit(&parent, {x, y}, screen, limit, 0);
                trace.push_back(found == &child ? 2 : found == &parent ? 1 : 0);
            }
        }
    }

    add(&parent, &sibling, &tree);
    setPos(&sibling, 10, 5);
    setSize(&sibling, 32, 24);
    relative(&sibling);
    record(offsets(&sibling));
    toggle(&child, Rect::Left);  // Subcontrols ignore toggles.
    resizeTo(&parent, 203, 151);
    snapshot(&child);
    snapshot(&sibling);
    sub(&child, false);
    fixed(&child);
    record(offsets(&child));
    resize(&parent, {-21, 17});
    snapshot(&child);
    snapshot(&sibling);
    clear(&child);
    setPos(&child, 15, 20);
    setSize(&child, 60, 35);
    update(&child);
    record(offsets(&child));
    for (int handle : {1, 2, 4, 8, 5, 10, 4, 1, 8, 2}) {
        toggle(&child, handle);
        resize(&parent, {5, 3});
        snapshot(&child);
    }
    Get<Relative>(dll, "?SetRelativeX@Region@UI@Jet@@QAAX_NH@Z")(&child, false, -129);
    Get<Relative>(dll, "?SetRelativeY@Region@UI@Jet@@QAAX_NH@Z")(&child, true, 70);
    Get<Relative>(dll, "?SetRelativeW@Region@UI@Jet@@QAAX_NH@Z")(&child, false, 731);
    Get<Relative>(dll, "?SetRelativeH@Region@UI@Jet@@QAAX_NH@Z")(&child, true, 13);
    setSize(&parent, 317, 293);
    snapshot(&child);
    layout(&parent);
    snapshot(&child);
    snapshot(&sibling);
    del(&parent, &sibling, &tree);
    del(&parent, &child, &tree);
    drop(&sibling);
    drop(&child);
    drop(&parent);
    FreeLibrary(dll);
    return trace;
}
}  // namespace

int main()
{
    const auto expected = Exercise(".\\InterfaceSystem_7c_orig.dll");
    const auto actual = Exercise(".\\InterfaceSystem_7c.dll");
    Require(actual.size() == expected.size(), "trace length");
    for (size_t i = 0; i < expected.size(); ++i) {
        if (expected[i] != actual[i]) {
            std::fprintf(stderr, "Region size [%zu]: expected %d, got %d\n", i, expected[i], actual[i]);
            return 1;
        }
    }
    std::printf("Region size: %zu values matched\n", actual.size());
}
