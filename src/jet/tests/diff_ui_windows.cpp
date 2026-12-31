// Win32: compose the named controls from each DLL, without a plugin registry or a display.
#include "LocalVtable.h"
#include <jet/KernelStandard.h>
#include <jet/Math.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
using Jet::Point;
using Jet::PString;
using Jet::Rect;
using Jet::Size;
using Flag = bool(__cdecl*)(void*);
using SetFlag = void(__cdecl*)(void*, bool);
using SetInt = void(__cdecl*)(void*, int);
using SetText = void(__cdecl*)(void*, const PString&);
using GetText = PString*(__cdecl*)(void*, PString*);
using GetRect = Rect*(__cdecl*)(void*, Rect*);
using ReadPair = void(__cdecl*)(void*, int&, int&);
struct Tree { void *first, *last; unsigned count; };
using Link = void(__cdecl*)(void*, void*, Tree*);
static_assert(sizeof(Tree) == 12);

const char* scenario;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", scenario, __LINE__, #x); std::exit(1); } } while (0)

template<class F> F Get(HMODULE dll, const char* name)
{
    auto proc = GetProcAddress(dll, name);
    if (!proc) {
        std::fprintf(stderr, "%s: missing %s\n", scenario, name);
        std::exit(1);
    }
    return reinterpret_cast<F>(proc);
}

// UI methods are cdecl with self first, then an explicit result buffer for class returns.
template<class R = void, class... A> R Call(void* self, unsigned slot, A... args)
{
    auto table = *static_cast<void***>(self);
    return reinterpret_cast<R(__cdecl*)(void*, A...)>(table[slot])(self, args...);
}

struct Fixture {
    HMODULE dll;
    Tree tree{};
    Link add = Get<Link>(dll, "?Add@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    Link del = Get<Link>(dll, "?Del@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    SetText name = Get<SetText>(dll, "?SetName@Region@UI@Jet@@QAAXABVPString@3@@Z");
    SetFlag sub = Get<SetFlag>(dll, "?SetSubControl@Region@UI@Jet@@QAAX_N@Z");
    Flag visible = Get<Flag>(dll, "?IsVisible@Region@UI@Jet@@QBA_NXZ");
    Flag focus = Get<Flag>(dll, "?IsFocus@Region@UI@Jet@@QBA_NXZ");
    ReadPair pos = Get<ReadPair>(dll, "?GetPos@Region@UI@Jet@@QBAXAAH0@Z");
    ReadPair size = Get<ReadPair>(dll, "?GetSize@Region@UI@Jet@@QBAXAAH0@Z");
    std::vector<int> trace;

    void record(Rect r) { trace.insert(trace.end(), {r.x, r.y, r.w, r.h}); }
    void bounds(void* p)
    {
        Rect r{};
        pos(p, r.x, r.y);
        size(p, r.w, r.h);
        record(r);
    }
};

// The complete-object constructor takes a hidden virtual-base flag. Use the complete
// destructor, not the destructor whose this points into the PluginInstance subobject.
template<unsigned Bytes> struct Widget {
    alignas(4) unsigned char p[Bytes]{};
    Fixture& ui;
    void* parent;
    void (__thiscall* destroy)(void*);

    Widget(Fixture& f, const std::string& type, void* owner = nullptr, const char* part = nullptr)
        : ui(f), parent(owner)
    {
        auto make = Get<void*(__thiscall*)(void*, int)>(ui.dll, ("??0" + type + "@UI@Jet@@QAE@XZ").c_str());
        destroy = Get<void(__thiscall*)(void*)>(ui.dll, ("??_D" + type + "@UI@Jet@@QAEXXZ").c_str());
        CHECK(make(p, 1) == p);
        CHECK(VtableOwner(*reinterpret_cast<void**>(p), ui.dll));
        CHECK(VtableOwner(*reinterpret_cast<void**>(p + Bytes - 8), ui.dll));
        CHECK(*reinterpret_cast<int*>(p + Bytes - 4) == 1);
        if (part) {
            ui.name(p, PString(part));
            ui.sub(p, true);
        }
        if (parent) ui.add(parent, p, &ui.tree);
    }
    Widget(const Widget&) = delete;
    ~Widget()
    {
        if (parent) ui.del(parent, p, &ui.tree);
        destroy(p);
    }
    void init() { CHECK(Call<bool>(p, 24)); }
};

void DialogGrid(Fixture& ui, void* dialog)
{
    auto dll = ui.dll;
    auto active = Get<Flag>(dll, "?IsActive@Dialog@UI@Jet@@QBA_NXZ");
    auto loaded = Get<Flag>(dll, "?IsLoaded@Dialog@UI@Jet@@QBA_NXZ");
    auto edit = Get<Flag>(dll, "?IsEditMode@Dialog@UI@Jet@@QBA_NXZ");
    auto snap = Get<Flag>(dll, "?IsSnapMode@Dialog@UI@Jet@@QBA_NXZ");
    auto mode = Get<SetFlag>(dll, "?SetSnapMode@Dialog@UI@Jet@@QAAX_N@Z");
    auto grid = Get<void(__cdecl*)(void*, Point&)>(dll, "?SnapXYToGrid@Dialog@UI@Jet@@QAAXAAUPoint@3@@Z");
    auto sample = [&] {
        ui.trace.insert(ui.trace.end(), {active(dialog), loaded(dialog), edit(dialog), snap(dialog)});
        for (Point pt : {Point{2, 6}, Point{17, 33}, Point{-21, -6}}) {
            grid(dialog, pt);
            ui.trace.insert(ui.trace.end(), {pt.x, pt.y});
        }
    };
    sample();
    Get<SetFlag>(dll, "?SetLoaded@Dialog@UI@Jet@@QAAX_N@Z")(dialog, true);
    Get<SetFlag>(dll, "?SetActive@Dialog@UI@Jet@@QAAX_N@Z")(dialog, true);
    sample();
    CHECK(Call<bool>(dialog, 24) && !active(dialog));
    const Rect viewport{11, 7, 641, 479};
    Call(dialog, 23, &viewport);
    Call(dialog, 35, 40, 50);
    Call(dialog, 37, 73, 91);
    ui.bounds(dialog);
    Get<SetFlag>(dll, "?SetEditMode@Dialog@UI@Jet@@QAAX_N@Z")(dialog, true);
    sample();
    mode(dialog, false);
    Get<SetInt>(dll, "?SetHorizontalSnap@Dialog@UI@Jet@@QAAXH@Z")(dialog, 36);
    Get<SetInt>(dll, "?SetHorizontalSnapDiv@Dialog@UI@Jet@@QAAXH@Z")(dialog, 3);
    Get<SetInt>(dll, "?SetVerticalSnap@Dialog@UI@Jet@@QAAXH@Z")(dialog, 25);
    Get<SetInt>(dll, "?SetVerticalSnapDiv@Dialog@UI@Jet@@QAAXH@Z")(dialog, 4);
    sample();
    mode(dialog, true);
    sample();
}

void WindowFlags(Fixture& ui, void* window)
{
    auto dll = ui.dll;
    CHECK(Call<void*>(window, 78) == window);
    struct FlagPair { SetFlag set; Flag read; };
#define WINDOW_FLAG(set, read, cc) {Get<SetFlag>(dll, "?Set" #set "@Window@UI@Jet@@QAAX_N@Z"), \
                                    Get<Flag>(dll, "?Is" #read "@Window@UI@Jet@@" cc "_NXZ")}
    const FlagPair flags[] = {
        WINDOW_FLAG(Caption, Caption, "QAA"), WINDOW_FLAG(Fixed, Fixed, "QAA"),
        WINDOW_FLAG(Framed, Framed, "QAA"), WINDOW_FLAG(Closeable, Closeable, "QAA"),
        WINDOW_FLAG(Moving, Moving, "QAA"), WINDOW_FLAG(Resizing, Resizing, "QAA"),
        WINDOW_FLAG(Resizable, Resizable, "QAA"), WINDOW_FLAG(SnapMode, SnapOn, "QAA"),
        WINDOW_FLAG(Center, Center, "QBA")};
#undef WINDOW_FLAG
    auto sample = [&] {
        int mask = 0;
        for (auto flag : flags) mask = 2 * mask + flag.read(window);
        ui.trace.push_back(mask);
    };
    sample();
    for (auto flag : flags) {
        const bool initial = flag.read(window);
        flag.set(window, !initial);
        sample();
        flag.set(window, initial);
        sample();
    }
    auto sticky = Get<Flag>(dll, "?IsSticky@Region@UI@Jet@@QBA_NXZ");
    void* end = nullptr;
    const Point point{12, 9};
    flags[1].set(window, true);
    flags[6].set(window, false);
    CHECK(Call<bool>(window, 4, &end, &point) && sticky(window));
    flags[5].set(window, true);
    sample();
    CHECK(!Call<bool>(window, 5, &end, &point, false) && !sticky(window));
    sample();
    flags[1].set(window, false);
    flags[6].set(window, true);
    Call(window, 35, 23, 19);
    Call(window, 37, 197, 113);
    Get<void(__cdecl*)(void*)>(dll, "?ResetAnchor@Region@UI@Jet@@QAAXXZ")(window);
    CHECK(Call<bool>(window, 9, &end, &point));
    ui.bounds(window);
}

void Frame(Fixture& ui, void* window, const PString& caption)
{
    auto dll = ui.dll;
    auto viewRect = Get<GetRect>(dll, "?GetViewRect@Window@UI@Jet@@QBA?AURect@3@XZ");
    auto drop = Get<int(__cdecl*)(void*, const Rect&)>(dll, "?CheckFrameDropForBound@Window@UI@Jet@@QAAHABURect@3@@Z");
    auto sample = [&] {
        Rect view{};
        viewRect(window, &view);
        ui.record(view);
        for (Rect r : {Rect{0, 0, 8, 8}, Rect{55, 42, 40, 17}, Rect{211, 37, 80, 8}})
            ui.trace.push_back(drop(window, r));
    };
    sample();
    auto resize = Get<SetFlag>(dll, "?SetResizable@Window@UI@Jet@@QAAX_N@Z");
    for (bool enabled : {false, true}) {
        resize(window, enabled);
        for (int handle : {1, 2, 4, 5, 6, 8, 9, 10}) {
            Rect r{-7, 14, 53, 26};
            Call(window, 61, &r, handle);
            ui.record(r);
        }
        Rect undersized{6, 8, -3, 0};
        Call(window, 61, &undersized, 10);
        ui.record(undersized);
    }

    // Window::Init expects a Scroller with a live ListView, and the Scroller binds
    // callbacks through both sliders to their Inc and Dec buttons.
    Widget<0x164> title(ui, "Static", window, "Title");
    Widget<0x18c> close(ui, "Button", window, "Close");
    Widget<0x104> view(ui, "Scroller", window, "View");
    Widget<0x158> list(ui, "ListView", view.p, "ListView");
    Widget<0x110> horizontal(ui, "Slider", view.p, "HSlider"), vertical(ui, "Slider", view.p, "VSlider");
    Widget<0x18c> left(ui, "Button", horizontal.p, "Dec"), right(ui, "Button", horizontal.p, "Inc");
    Widget<0x18c> up(ui, "Button", vertical.p, "Dec"), down(ui, "Button", vertical.p, "Inc");
    horizontal.init();
    vertical.init();
    list.init();
    Get<SetInt>(dll, "?SetVerSliderMode@Scroller@UI@Jet@@QAAXW4SliderMode@123@@Z")(view.p, 0);
    Get<SetInt>(dll, "?SetHozSliderMode@Scroller@UI@Jet@@QAAXW4SliderMode@123@@Z")(view.p, 0);
    view.init();
    title.init();
    close.init();
    Call(window, 68, false);
    CHECK(Call<bool>(window, 24));
    Get<SetText>(dll, "?SetCaption@Window@UI@Jet@@QAAXABVPString@3@@Z")(window, caption);
    PString text;
    Call<PString*>(title.p, 81, &text);
    CHECK(text == caption);
    Call(title.p, 37, 175, 21);
    sample();
    Call(title.p, 68, false);
    sample();
    Call(title.p, 68, true);
    const Size larger{241, 161};
    Call(window, 39, &larger);
    ui.bounds(title.p);
    ui.bounds(close.p);
    ui.bounds(view.p);
    sample();

    void* path[] = {nullptr, title.p};
    for (unsigned slot : {10, 10, 11, 11}) {
        bool handled = Call<bool>(window, slot, path + 1);
        ui.trace.insert(ui.trace.end(), {handled, ui.focus(window), ui.focus(title.p)});
    }
    Call(window, 49, title.p);
    sample();
}

void Menus(Fixture& ui, void* window)
{
    auto dll = ui.dll;
    Widget<0x16c> bar(ui, "Menu", window), submenu(ui, "Menu", window);
    auto root = Get<Flag>(dll, "?IsRoot@Menu@UI@Jet@@QBA_NXZ");
    auto docked = Get<Flag>(dll, "?IsDocked@Menu@UI@Jet@@QBA_NXZ");
    auto popup = Get<Flag>(dll, "?IsPopup@Menu@UI@Jet@@QBA_NXZ");
    auto setRoot = Get<SetFlag>(dll, "?SetRoot@Menu@UI@Jet@@QAAX_N@Z");
    auto dock = Get<SetFlag>(dll, "?SetDocked@Menu@UI@Jet@@QAAX_N@Z");
    auto owner = Get<void*(__cdecl*)(void*)>(dll, "?GetMenuItem@Menu@UI@Jet@@QBAPAVMenuItem@23@XZ");
    auto snapshot = [&](void* menu) {
        Point p{};
        Size s{};
        Rect r{};
        Call<Point*>(menu, 99, &p);
        Call<Size*>(menu, 98, &s);
        Call<Rect*>(menu, 100, &r);
        ui.trace.insert(ui.trace.end(), {root(menu), docked(menu), popup(menu), ui.visible(menu), p.x, p.y, s.w, s.h});
        ui.record(r);
        ui.bounds(menu);
    };
    snapshot(bar.p);
    // Dock before arranging: the layout limit is the parent, not the global desktop.
    for (auto menu : {bar.p, submenu.p}) {
        dock(menu, true);
        setRoot(menu, true);
        Call(menu, 68, false);
    }
    Widget<0x164> label(ui, "Static", bar.p, "Menu");
    label.init();
    bar.init();
    Get<SetText>(dll, "?SetCaption@Menu@UI@Jet@@QAAXABVPString@3@@Z")(bar.p, PString("Commands"));
    PString text;
    Get<GetText>(dll, "?GetCaption@Menu@UI@Jet@@QBA?AVPString@3@XZ")(bar.p, &text);
    CHECK(text == PString("Commands"));
    const Size view{137, 23};
    Call(bar.p, 96, &view);
    snapshot(bar.p);
    Call(bar.p, 68, true);
    Widget<0x200> first(ui, "MenuItem", bar.p), second(ui, "MenuItem", bar.p);
    Call(first.p, 83, true);
    first.init();
    second.init();
    CHECK(!Call<bool>(first.p, 93));
    Call(first.p, 84, -27);
    CHECK(Call<int>(first.p, 79) == -27);
    Call(first.p, 85, 3.25f);
    CHECK(Call<float>(first.p, 80) == 3.25f);
    const PString command("Dispatch");
    Call(first.p, 86, &command);
    for (unsigned slot : {81, 116, 117}) {
        PString value;
        Call<PString*>(first.p, slot, &value);
        CHECK(value == command);
    }
    auto detach = Get<void*(__cdecl*)(void*)>(dll, "?DetachMenu@MenuItem@UI@Jet@@QAAPAVMenu@23@XZ");
    Get<void(__cdecl*)(void*, void*)>(dll, "?AttachMenu@MenuItem@UI@Jet@@QAAXPAVMenu@23@@Z")(first.p, submenu.p);
    CHECK(owner(submenu.p) == first.p && !root(submenu.p));
    snapshot(submenu.p);
    CHECK(detach(first.p) == submenu.p && !owner(submenu.p) && root(submenu.p));
    CHECK(!detach(first.p));
    snapshot(submenu.p);

    auto pressed = Get<Flag>(dll, "?IsPressed@Button@UI@Jet@@QBA_NXZ");
    auto selection = [&] {
        auto selected = Call<void*>(bar.p, 95);
        CHECK(!selected || selected == first.p || selected == second.p);
        ui.trace.insert(ui.trace.end(), {selected == first.p, selected == second.p, pressed(first.p),
            Call<bool>(first.p, 93), Call<bool>(second.p, 93), ui.visible(bar.p)});
    };
    void* path[] = {nullptr, first.p, bar.p};
    const Point click{5, 3};
    Call(bar.p, 105, first.p);
    selection();
    CHECK(Call<bool>(window, 4, path + 2, &click));
    selection();
    CHECK(Call<bool>(window, 5, path + 2, &click, false));
    selection();
    Call(bar.p, 30);
    selection();
    setRoot(bar.p, false);
    Call(bar.p, 105, second.p);
    Call(second.p, 88);
    selection();
    Call(bar.p, 30);
    selection();
}

std::vector<int> Run(const char* file)
{
    scenario = file;
    auto dll = LoadLibraryA(file);
    CHECK(dll);
    Fixture ui{dll};
    const PString path("interface/yard.dialog"), caption("Yard control");
    const auto pathRefs = path.node->refs, captionRefs = caption.node->refs;
    {
        Widget<0xec> dialog(ui, "Dialog");
        ui.tree = {dialog.p, dialog.p, 1};
        Get<SetText>(dll, "?SetFile@Dialog@UI@Jet@@QAAXABVPString@3@@Z")(dialog.p, path);
        CHECK(Get<const PString&(__cdecl*)(void*)>(dll, "?GetFile@Dialog@UI@Jet@@QBAABVPString@3@XZ")(dialog.p) == path);
        DialogGrid(ui, dialog.p);
        Widget<0x11c> window(ui, "Window");
        WindowFlags(ui, window.p);
        ui.add(dialog.p, window.p, &ui.tree);
        Frame(ui, window.p, caption);
        Menus(ui, window.p);
        ui.del(dialog.p, window.p, &ui.tree);
    }
    CHECK(path.node->refs == pathRefs && caption.node->refs == captionRefs);
    FreeLibrary(dll);
    return std::move(ui.trace);
}
} // namespace

int main()
{
    const auto expected = Run(".\\InterfaceSystem_7c_orig.dll");
    const auto actual = Run(".\\InterfaceSystem_7c.dll");
    CHECK(expected.size() == actual.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        if (expected[i] != actual[i]) {
            std::fprintf(stderr, "Window trace[%zu]: retail %d, rebuilt %d\n", i, expected[i], actual[i]);
            return 1;
        }
    }
    std::printf("Window, Dialog, Menu and MenuItem: %zu values matched\n", actual.size());
}
