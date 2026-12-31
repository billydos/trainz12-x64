// Win32: exercise the real Progress family and the buttons Spin::Init binds by name.
#include <jet/KernelStandard.h>
#include <jet/Math.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
using Jet::Point;
using Jet::PString;
using Jet::Rect;

void Require(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "Progress family: %s\n", message);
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

// Largest complete object here is Button (virtual ReferenceCount at +0x184).
struct Object {
    void** table;
    unsigned char rest[0x18c - sizeof(void**)];

    template<class R = void, class... A>
    R Call(unsigned slot, A... args)
    {
        return reinterpret_cast<R(__cdecl*)(Object*, A...)>(table[slot])(this, args...);
    }
};
struct Tree { Object *first, *last; unsigned count; };
using Construct = Object*(__thiscall*)(Object*, int);
using Destroy = void(__thiscall*)(Object*);
using Link = void(__cdecl*)(Object*, Object*, Tree*);
using Read = int(__cdecl*)(Object*);
using Flag = bool(__cdecl*)(Object*);
using Action = void(__cdecl*)(Object*);
using GetPair = void(__cdecl*)(Object*, int&, int&);

std::vector<int> Exercise(HMODULE dll, const std::string& type)
{
    const auto total = Get<Read>(dll, "?GetTotalItems@Progress@UI@Jet@@QBAHXZ");
    const auto displayed = Get<Read>(dll, "?GetDisplayedItems@Progress@UI@Jet@@QAAHXZ");
    const auto current = Get<Read>(dll, "?GetCurrentItem@Progress@UI@Jet@@QBAHXZ");
    const auto orientation = Get<Read>(dll, "?GetOrientation@Progress@UI@Jet@@QAA?AW4Mode@123@XZ");
    const auto readOnly = Get<Flag>(dll, "?IsReadOnly@Progress@UI@Jet@@QBA_NXZ");
    const auto tracking = Get<Flag>(dll, "?IsDeltaEvents@Region@UI@Jet@@QBA_NXZ");
    const auto setReadOnly = Get<void(__cdecl*)(Object*, bool)>(dll, "?SetReadOnly@Progress@UI@Jet@@QAAX_N@Z");
    const auto setCurrent = Get<void(__cdecl*)(Object*, int)>(dll, "?SetCurrentItem@Progress@UI@Jet@@QAAXH@Z");
    const auto setInc = Get<void(__cdecl*)(Object*, unsigned long)>(dll, "?SetInc@Progress@UI@Jet@@QAAXK@Z");
    const auto inc = Get<Action>(dll, "?DoInc@Progress@UI@Jet@@QAAXXZ");
    const auto dec = Get<Action>(dll, "?DoDec@Progress@UI@Jet@@QAAXXZ");
    const auto pos = Get<GetPair>(dll, "?GetPos@Region@UI@Jet@@QBAXAAH0@Z");
    const auto size = Get<GetPair>(dll, "?GetSize@Region@UI@Jet@@QBAXAAH0@Z");
    const auto add = Get<Link>(dll, "?Add@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    const auto del = Get<Link>(dll, "?Del@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    const auto name = Get<void(__cdecl*)(Object*, const PString&)>(dll, "?SetName@Region@UI@Jet@@QAAXABVPString@3@@Z");
    const auto button = Get<Construct>(dll, "??0Button@UI@Jet@@QAE@XZ");
    const auto dropButton = Get<Destroy>(dll, "??_DButton@UI@Jet@@QAEXXZ");
    const bool spin = type != "Progress";
    const bool slider = type == "Slider";
    Object control{}, minus{}, plus{};
    Tree tree{&control, &control, 1};
    Get<Construct>(dll, ("??0" + type + "@UI@Jet@@QAE@XZ").c_str())(&control, 1);
    std::vector<int> trace;
    auto record = [&] {
        const int value = control.Call<int>(79);
        PString text;
        control.Call<PString*>(81, &text);
        Require(text == PString(std::to_string(value).c_str()), "integer and string values disagree");
        trace.insert(trace.end(), {total(&control), displayed(&control), current(&control), value,
                                  orientation(&control), readOnly(&control), tracking(&control)});
    };
    record();
    if (spin) {
        // Supply actual child controls instead of using the registry-backed SetDefaults factory.
        const auto sub = Get<void(__cdecl*)(Object*, bool)>(dll, "?SetSubControl@Region@UI@Jet@@QAAX_N@Z");
        for (auto child : {&minus, &plus}) {
            button(child, 1);
            name(child, PString(child == &minus ? "Dec" : "Inc"));
            sub(child, true); // Spin::SetDefaults keeps button layout local to the parent.
            add(&control, child, &tree);
            Require(child->Call<bool>(24), "Button::Init");
        }
    }
    Require(control.Call<bool>(24), "Init");
    record();
    inc(&control);
    record();
    dec(&control);
    record();
    for (int count : {-5, 0, 1, 17}) {
        control.Call(99, count);
        record();
        for (int amount : {-2, 0, 25, 4}) {
            control.Call(100, amount);
            record();
        }
        for (int value : {-1, 0, 7, 16, 17, 30}) {
            control.Call(84, value);
            record();
        }
    }
    for (unsigned step : {0u, 3u, 24u}) {
        control.Call(100, 4);
        setCurrent(&control, 7);
        setInc(&control, step);
        for (auto action : {inc, inc, inc, dec, dec, dec}) {
            action(&control);
            record();
        }
    }
    control.Call(100, 5);
    setCurrent(&control, 3);
    for (int slot : {101, 101, 101, 102, 102, 102}) {
        control.Call(slot);
        record();
    }

    setInc(&control, 2);
    control.Call(99, 20);
    control.Call(100, 4);
    setCurrent(&control, 8);
    Object* leaf = nullptr;
    if (spin) {
        const Point point{4, 4};
        for (auto child : {&plus, &minus}) {
            Object* path[] = {nullptr, child};
            trace.push_back(control.Call<bool, Object**, const Point&>(4, path + 1, point));
            record();
            trace.push_back(control.Call<bool, Object**, const Point&, bool>(5, path + 1, point, true));
            trace.push_back(child->Call<bool, Object**, const Point&>(0, &leaf, point));
            record();
        }
    }
    for (int mode : {0, 1, 2, 3}) {
        const bool vertical = mode >= 2;
        control.Call(95, mode);
        control.Call(37, vertical ? 15 : 131, vertical ? 131 : 15);
        control.Call(32); // Newsize lays out the two end buttons.
        Rect bounds{0, 0, 2, 3};
        control.Call<void, Rect&, Rect::Handle>(61, bounds, Rect::Left);
        trace.insert(trace.end(), {bounds.x, bounds.y, bounds.w, bounds.h});
        if (spin) {
            for (auto child : {&minus, &plus}) {
                pos(child, bounds.x, bounds.y);
                size(child, bounds.w, bounds.h);
                trace.insert(trace.end(), {bounds.x, bounds.y, bounds.w, bounds.h});
            }
        }
        auto point = [vertical](int n) { return vertical ? Point{7, n} : Point{n, 7}; };
        for (bool locked : {true, false}) {
            setReadOnly(&control, locked);
            control.Call(100, 4);
            setCurrent(&control, 8);
            auto down = [&](int n) {
                trace.push_back(control.Call<bool, Object**, const Point&>(4, &leaf, point(n)));
                record();
            };
            auto up = [&](int n) {
                trace.push_back(control.Call<bool, Object**, const Point&, bool>(5, &leaf, point(n), true));
                record();
            };
            if (slider) {
                for (int n : {23, 105}) {
                    down(n);
                    up(n);
                }
            }
            down(65);
            if (tracking(&control)) {
                for (int delta : {19, -11, 220, -220}) {
                    trace.push_back(control.Call<bool, Object**, const Point&>(9, &leaf, Point{delta, -delta}));
                    record();
                }
            }
            up(65);
        }
    }
    if (spin) {
        for (auto child : {&plus, &minus}) {
            del(&control, child, &tree);
            dropButton(child);
        }
    }
    Get<Destroy>(dll, ("??_D" + type + "@UI@Jet@@QAEXXZ").c_str())(&control);
    return trace;
}
} // namespace

int main()
{
    const auto orig = LoadLibraryA(".\\InterfaceSystem_7c_orig.dll");
    const auto local = LoadLibraryA(".\\InterfaceSystem_7c.dll");
    Require(orig && local, "loading DLL pair");
    for (const char* type : {"Progress", "Spin", "Slider"}) {
        const auto expected = Exercise(orig, type);
        const auto actual = Exercise(local, type);
        Require(actual.size() == expected.size(), "input trace length");
        for (size_t i = 0; i < expected.size(); ++i) {
            if (actual[i] != expected[i]) {
                std::fprintf(stderr, "%s [%zu]: expected %d, got %d\n", type, i, expected[i], actual[i]);
                return 1;
            }
        }
        std::printf("%s: %zu values matched\n", type, actual.size());
    }
    FreeLibrary(local);
    FreeLibrary(orig);
}
