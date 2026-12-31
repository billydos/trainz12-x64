#include <windows.h>
#include <jet/Config.h>
#include "../ui/InterfaceSystem_7c/Button.h"
#include "../ui/InterfaceSystem_7c/Dialog.h"
#include "../ui/InterfaceSystem_7c/State.h"
#include "../ui/InterfaceSystem_7c/ListView.h"
#include "../ui/InterfaceSystem_7c/Row.h"
#include "../ui/InterfaceSystem_7c/Scroller.h"
#include "../ui/InterfaceSystem_7c/Slider.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using namespace Jet;
using namespace Jet::UI;

const char* module;
LONG WINAPI Crash(EXCEPTION_POINTERS* error)
{
    const auto pc = error->ContextRecord->Eip;
    HMODULE owner = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<const char*>(pc), &owner);
    char name[MAX_PATH]{};
    GetModuleFileNameA(owner, name, MAX_PATH);
    std::fprintf(stderr, "%s: %08lx at %s+%lx, address %08lx\n", module, error->ExceptionRecord->ExceptionCode,
                 name, pc - reinterpret_cast<DWORD>(owner), error->ExceptionRecord->ExceptionInformation[1]);
    return EXCEPTION_EXECUTE_HANDLER;
}
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", module, __LINE__, #x); std::exit(1); } } while (0)

template<class F> F Get(HMODULE dll, const char* name)
{
    auto proc = GetProcAddress(dll, name);
    CHECK(proc);
    return reinterpret_cast<F>(proc);
}

// Pass the hidden most-derived flag and destroy through the virtual base without freeing stack storage.
template<class T, size_t extent = sizeof(T)> struct Control {
    static_assert(extent >= sizeof(T));
    alignas(T) unsigned char storage[extent]{};
    T* p;
    Control(HMODULE dll, const char* name) : p(Get<T*(__thiscall*)(void*, int)>(dll, name)(storage, 1)) {}
    ~Control()
    {
        ReferenceCount* base = p;
        using Destroy = void*(__thiscall*)(ReferenceCount*, unsigned);
        (*reinterpret_cast<Destroy**>(base))[1](base, 0);
    }
};

// ClampResize checks the desktop mouse modifiers before snapping to the root dialog's grid.
struct Context {
    void* reserved[10];
    Region *first, *last;
    unsigned count;
};
struct DesktopData {
    using GetMouse = const Mouse&(__cdecl*)(const DesktopData*);
    GetMouse* table;
    void* prefix[3];
    Context* context;
    unsigned char reserved[0x24 - 0x14];
    Mouse mouse;
    unsigned char rest[0xa0 - 0x24 - sizeof(Mouse)];
};
static_assert(sizeof(Context) == 0x34 && sizeof(DesktopData) == 0xa0);

struct Events {
    int selects = 0, doubles = 0;
    void __cdecl Select() { ++selects; }
    void __cdecl Double() { ++doubles; }
};

using Link = void(__cdecl*)(Region*, Region*);
using Change = void(__cdecl*)(Group*, GControl*);
using Query = int(__cdecl*)(const Group*);
using Coordinates = void(__cdecl*)(const Region*, int&, int&);

struct Probe {
    HMODULE dll;
    std::vector<int>& trace;
    Link add = Get<Link>(dll, "?Add@Region@UI@Jet@@QAAXPAV123@@Z");
    Link del = Get<Link>(dll, "?Del@Region@UI@Jet@@QAAXPAV123@@Z");
    Change remove = Get<Change>(dll, "?RemoveItem@Group@UI@Jet@@QAAXPAVGControl@23@@Z");
    Query count = Get<Query>(dll, "?GetCount@Group@UI@Jet@@QBAHXZ");
    Query selected = Get<Query>(dll, "?GetSelectedCount@Group@UI@Jet@@QBAHXZ");
    Coordinates pos = Get<Coordinates>(dll, "?GetPos@Region@UI@Jet@@QBAXAAH0@Z");
    Coordinates size = Get<Coordinates>(dll, "?GetSize@Region@UI@Jet@@QBAXAAH0@Z");
    auto static constexpr vertical = static_cast<Group::Arrange>(1);
    void(__cdecl* arrange)(Group*, Group::Arrange) = Get<decltype(arrange)>(dll, "?SetArrangement@Group@UI@Jet@@QAAXW4Arrange@123@@Z");
    void(__cdecl* name)(Region*, const PString&) = Get<decltype(name)>(dll, "?SetName@Region@UI@Jet@@QAAXABVPString@3@@Z");
    Region*(__cdecl* parent)(const Region*) = Get<decltype(parent)>(dll, "?Parent@Region@UI@Jet@@QBAPAV123@XZ");
    Region*(__cdecl* first)(const Region*) = Get<decltype(first)>(dll, "?FirstChild@Region@UI@Jet@@QBAPAV123@XZ");
    Region*(__cdecl* next)(const Region*) = Get<decltype(next)>(dll, "?Next@Region@UI@Jet@@QBAPAV123@XZ");
    unsigned long(__cdecl* id)(const Region*) = Get<decltype(id)>(dll, "?GetId@Region@UI@Jet@@QBAKXZ");
    bool(__cdecl* deleted)(const Region*) = Get<decltype(deleted)>(dll, "?IsDeleted@Region@UI@Jet@@QBA_NXZ");

    void record(Rect r) { trace.insert(trace.end(), {r.x, r.y, r.w, r.h}); }
    void record(Region* r)
    {
        Rect bounds;
        pos(r, bounds.x, bounds.y);
        size(r, bounds.w, bounds.h);
        record(bounds);
    }

    void rows(Group* group, ListView* list, const CallBack& onSelect, const CallBack& onDouble, Events& events)
    {
        ConfigData config;
        config(PString("SelectionMode")) << 1u;
        config(PString("Arrange")) << 1u;
        CHECK(group->SetProperties(config, nullptr));
        group->SetSize(58, 31);
        group->SetCallback(PString("OnSelect"), onSelect);
        group->SetCallback(PString("OnDoubleClickSelect"), onDouble);
        Control<Row> a(dll, "??0Row@UI@Jet@@QAE@XZ"), b(dll, "??0Row@UI@Jet@@QAE@XZ"), c(dll, "??0Row@UI@Jet@@QAE@XZ");
        Row* items[]{a.p, b.p, c.p};
        auto snapshot = [&] {
            auto current = group->GetSelected();
            trace.insert(trace.end(), {count(group), selected(group), events.selects, events.doubles});
            record(group->GetViewRect());
            auto offset = group->GetPosOffs();
            auto scroll = group->GetViewPos();
            trace.insert(trace.end(), {offset.x, offset.y, scroll.x, scroll.y});
            Region* node = first(group);
            for (int i = 0; i < 3; ++i) {
                Row* item = items[i];
                trace.insert(trace.end(), {node == a.p, node == b.p, node == c.p, current == item,
                    item->IsOn(), deleted(item), parent(item) == group, int(id(item))});
                record(item);
                if (node) node = next(node);
            }
            CHECK(!node);
        };
        int i = 0;
        for (auto item : items) {
            item->SetSize(22 + i * 7, 13 + i * 5);
            item->SetPos(11, 17);
            group->AddControl(item);
            CHECK(parent(item) == group && count(group) == ++i);
            record(item);
        }
        CHECK(group->InitAll());
        group->ArrangeAll(nullptr);
        snapshot();
        Region* end = nullptr;
        CHECK(b.p->LClick(&end, {1, 2}));
        CHECK(group->GetSelected() == b.p && b.p->IsOn() && selected(group) == 1);
        snapshot();
        CHECK(b.p->LClick(&end, {1, 2}) && b.p->DoubleLClick(&end, {1, 2}));
        snapshot();
        group->SetValueInt(2);
        CHECK(group->GetSelected() == c.p && !b.p->IsOn());
        group->SetValueInt(-1);
        snapshot();
        Get<void(__cdecl*)(Group*)>(dll, "?ClearSelection@Group@UI@Jet@@QAAXXZ")(group);
        CHECK(!group->GetSelected() && !selected(group));
        group->SetValueInt(1);
        for (auto move : {"?MoveUp@Group@UI@Jet@@QAAXPAVGControl@23@@Z", "?MoveDown@Group@UI@Jet@@QAAXPAVGControl@23@@Z",
                          "?MoveBottom@Group@UI@Jet@@QAAXPAVGControl@23@@Z", "?MoveTop@Group@UI@Jet@@QAAXPAVGControl@23@@Z"}) {
            Get<Change>(dll, move)(group, b.p);
            snapshot();
        }
        CHECK(first(group) == b.p && group->GetSelected() == b.p);
        if (list) {
            using Scroll = void(__cdecl*)(ListView*);
            auto lock = Get<void(__cdecl*)(ListView*, bool)>(dll, "?SetLockedView@ListView@UI@Jet@@QAAX_N@Z");
            auto down = Get<Scroll>(dll, "?PageDown@ListView@UI@Jet@@QAAXXZ");
            group->SetViewPos({-7, 0});
            Get<Scroll>(dll, "?LineDown@ListView@UI@Jet@@QAAXXZ")(list);
            snapshot();
            Get<Scroll>(dll, "?LineUp@ListView@UI@Jet@@QAAXXZ")(list);
            lock(list, true);
            down(list);
            snapshot();
            lock(list, false);
            down(list);
            snapshot();
            Get<Scroll>(dll, "?PageUp@ListView@UI@Jet@@QAAXXZ")(list);
            CHECK(list->Delta(&end, {8, 6}));
            snapshot();
        }
        a.p->SetVisible(false);
        group->ArrangeAll(nullptr);
        snapshot();
        a.p->SetVisible(true);
        Get<void(__cdecl*)(Group*, unsigned)>(dll, "?SetGutterWidth@Group@UI@Jet@@QAAXI@Z")(group, 5);
        Get<void(__cdecl*)(Group*, unsigned)>(dll, "?SetSpacingWidth@Group@UI@Jet@@QAAXI@Z")(group, 3);
        Get<void(__cdecl*)(Group*, const Size&)>(dll, "?SetMaxSize@Group@UI@Jet@@QAAXABUSize@3@@Z")(group, {56, 32});
        for (int mode : {2, 3, 4}) {
            arrange(group, static_cast<Group::Arrange>(mode));
            group->ArrangeAll(nullptr);
            snapshot();
            if (list && mode == 2) {
                Get<void(__cdecl*)(ListView*)>(dll, "?ColumnRight@ListView@UI@Jet@@QAAXXZ")(list);
                snapshot();
                Get<void(__cdecl*)(ListView*)>(dll, "?ColumnLeft@ListView@UI@Jet@@QAAXXZ")(list);
                snapshot();
            }
        }
        arrange(group, vertical);
        b.p->ResizeTo({47, 21});
        snapshot();
        remove(group, b.p);
        CHECK(!parent(b.p) && !deleted(b.p) && count(group) == 2 && group->GetSelected() == a.p);
        snapshot();
        group->AddControl(b.p);
        snapshot();
        group->DeleteAll();
        CHECK(!count(group) && !group->GetSelected());
        snapshot();
        for (auto item : items) {
            CHECK(deleted(item) && parent(item) == group);
            del(group, item);
        }
    }

    void run(Region* root)
    {
        Events events;
        CallBack select(&events, &Events::Select), twice(&events, &Events::Double);
        {
            Control<Group> group(dll, "??0Group@UI@Jet@@QAE@XZ");
            add(root, group.p);
            rows(group.p, nullptr, select, twice, events);
            CHECK(events.selects && events.doubles && select.Target()->refs == 2);
            del(root, group.p);
        }
        CHECK(select.Target()->refs == 1 && twice.Target()->refs == 1);
        {
            Control<Cluster> cluster(dll, "??0Cluster@UI@Jet@@QAE@XZ");
            Control<Row> title(dll, "??0Row@UI@Jet@@QAE@XZ");
            add(root, cluster.p);
            cluster.p->SetSize(112, 63);
            name(title.p, PString("Title"));
            title.p->SetSize(67, 15);
            cluster.p->AddControl(title.p);
            CHECK(cluster.p->InitAll());
            record(cluster.p->GetViewRect());
            Rect bounds{1, 3, 12, 9};
            cluster.p->ClampResize(bounds, Rect::BottomRight);
            record(bounds);
            CHECK(bounds.w >= 67 && bounds.h >= 23);
            remove(cluster.p, title.p);
            record(cluster.p->GetViewRect());
            CHECK(!parent(title.p) && !deleted(title.p));
            del(root, cluster.p);
        }
        {
            // ListView::SetViewPos refreshes the owning Scroller and its two live sliders.
            Control<Scroller> host(dll, "??0Scroller@UI@Jet@@QAE@XZ");
            Control<ListView> list(dll, "??0ListView@UI@Jet@@QAE@XZ");
            Control<Slider> h(dll, "??0Slider@UI@Jet@@QAE@XZ"), v(dll, "??0Slider@UI@Jet@@QAE@XZ");
            // Retail Button's virtual ReferenceCount occupies 0x184..0x18b.
            Control<Button, 0x18c> buttons[4]{{dll, "??0Button@UI@Jet@@QAE@XZ"}, {dll, "??0Button@UI@Jet@@QAE@XZ"},
                                              {dll, "??0Button@UI@Jet@@QAE@XZ"}, {dll, "??0Button@UI@Jet@@QAE@XZ"}};
            add(root, host.p);
            host.p->SetSize(70, 43);
            name(list.p, PString("ListView"));
            add(host.p, list.p);
            int n = 0;
            for (auto slider : {h.p, v.p}) {
                name(slider, PString(slider == h.p ? "HSlider" : "VSlider"));
                slider->SetSize(12, 12);
                add(host.p, slider);
                for (auto key : {"Dec", "Inc"}) {
                    auto button = buttons[n++].p;
                    name(button, PString(key));
                    add(slider, button);
                }
            }
            // Keep both bars visible so content changes do not resize the viewport.
            using Mode = void(__cdecl*)(Scroller*, int);
            Get<Mode>(dll, "?SetHozSliderMode@Scroller@UI@Jet@@QAAXW4SliderMode@123@@Z")(host.p, 1);
            Get<Mode>(dll, "?SetVerSliderMode@Scroller@UI@Jet@@QAAXW4SliderMode@123@@Z")(host.p, 1);
            CHECK(host.p->InitAll());
            rows(list.p, list.p, select, twice, events);
            Rect outside{-8, 6, 90, 50};
            list.p->ClampResize(outside, Rect::BottomRight);
            record(outside);
            for (auto& button : buttons) del(parent(button.p), button.p);
            del(host.p, h.p);
            del(host.p, v.p);
            del(host.p, list.p);
            del(root, host.p);
        }
        CHECK(select.Target()->refs == 1 && twice.Target()->refs == 1);
    }
};

std::vector<int> Run(const char* file)
{
    module = file;
    auto dll = LoadLibraryA(file);
    CHECK(dll);
    std::vector<int> trace;
    {
        Control<Dialog> root(dll, "??0Dialog@UI@Jet@@QAE@XZ");
        Context context{{}, root.p, root.p, 1};
        DesktopData::GetMouse table[24]{};
        table[23] = [](const DesktopData* desktop) -> const Mouse& { return desktop->mouse; };
        DesktopData desktop{table, {}, &context};
        auto set = Get<void(__cdecl*)(DesktopData*)>(dll, "?SetDesktop@Region@UI@Jet@@SAXPAVDesktop@23@@Z");
        set(&desktop);
        Probe{dll, trace}.run(root.p);
        CHECK(context.count == 1 && context.first == root.p && context.last == root.p);
        set(nullptr);
    }
    FreeLibrary(dll);
    return trace;
}
} // namespace

int main()
{
    SetUnhandledExceptionFilter(Crash);
    auto expected = Run("InterfaceSystem_7c_orig.dll");
    auto actual = Run("InterfaceSystem_7c.dll");
    CHECK(expected.size() == actual.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        if (expected[i] == actual[i]) continue;
        std::fprintf(stderr, "Group observation %zu: expected %d, got %d\n", i, expected[i], actual[i]);
        return 1;
    }
    std::puts("Group, Row, Cluster and ListView: layout, selection, scrolling and ownership passed");
}
