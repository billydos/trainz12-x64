#include <windows.h>
#include <jet/InputSystem.h>
#include "../ui/InterfaceSystem_7c/Switch.h"
#include <type_traits>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
using namespace Jet;
using namespace Jet::UI;

const char* module;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", module, __LINE__, #x); std::exit(1); } } while (0)

template<class F> F Get(HMODULE dll, const char* name)
{
    auto proc = GetProcAddress(dll, name);
    CHECK(proc);
    return reinterpret_cast<F>(proc);
}

// Win32 constructors take a hidden most-derived flag; use the complete vbase destructor.
template<class T> struct Control {
    static constexpr bool extraTail = std::is_same_v<T, Static> || std::is_same_v<T, Button> || std::is_same_v<T, Switch>;
    alignas(T) unsigned char storage[sizeof(T) + (extraTail ? 8 : 0)]{};
    T* p;
    void (__thiscall* destroy)(T*);
    Control(HMODULE dll, const char* ctor, const char* dtor)
        : p(Get<T*(__thiscall*)(void*, int)>(dll, ctor)(storage, 1)), destroy(Get<decltype(destroy)>(dll, dtor))
    {
        CHECK(p->Init());
    }
    ~Control() { destroy(p); }
};

using Query = bool(__cdecl*)(const Region*);
using Toggle = void(__cdecl*)(Region*, bool);

struct Events {
    std::string log;
    Button* button;
    Query pressed;
    void __cdecl Down() { log += pressed(button) ? 'D' : 'd'; }
    void __cdecl Up() { log += pressed(button) ? 'U' : 'u'; }
    void __cdecl Click() { log += 'c'; }
    void __cdecl On() { log += '+'; }
    void __cdecl Off() { log += '-'; }
    void __cdecl Update() { log += button->IsOn() ? '1' : '0'; }
};

void Caption(HMODULE dll, Static* label)
{
    auto disabled = Get<Query>(dll, "?IsDisabled@Region@UI@Jet@@QBA_NXZ");
    auto automatic = Get<Query>(dll, "?GetIsAutoHeight@Static@UI@Jet@@QBA_NXZ");
    auto setAuto = Get<Toggle>(dll, "?SetIsAutoHeight@Static@UI@Jet@@QAAX_N@Z");
    CHECK(!automatic(label) && !disabled(label));
    setAuto(label, true);
    label->SetDisabled(true);
    CHECK(automatic(label) && disabled(label));
    setAuto(label, false);
    const PString title("Platform 12");
    label->SetValueString(title);
    label->SetDisabled(false);
    CHECK(!disabled(label) && !automatic(label));
    CHECK(label->GetValueString() == title && label->GetDisplayValue() == title);
}

void Mouse(Button* button, Events& events, const CallBack& click)
{
    events.button = button;
    button->SetCallback(PString("OnDown"), CallBack(&events, &Events::Down));
    button->SetCallback(PString("OnUp"), CallBack(&events, &Events::Up));
    button->SetCallback(PString("OnClick"), click);
    CHECK(click.Target()->refs == 2 && !events.pressed(button));
    Region* path = nullptr;
    const Point point{8, 3};
    CHECK(button->LDown(&path, point) && events.pressed(button));
    CHECK(button->LostFocus(&path) && !events.pressed(button));
    CHECK(events.log == "d");
    CHECK(button->LClick(&path, point) && button->DoubleLClick(&path, point));
    CHECK(!button->KeyPress({0x1d0000}) && !button->KeyPress({0x1e0080}));
    CHECK(button->KeyPress({0x1d0080}) && events.log == "dccc");
    events.log.clear();
}

template<class T> std::string SwitchActions(HMODULE dll, const char* ctor, const char* dtor, bool check, bool radio)
{
    Events events{{}, nullptr, Get<Query>(dll, "?IsPressed@Button@UI@Jet@@QBA_NXZ")};
    CallBack click(&events, &Events::Click), update(&events, &Events::Update);
    const PString on("Running"), off("Stopped");
    const int refs = off.node->refs;
    {
        Control<T> control(dll, ctor, dtor);
        Switch* sw = control.p;
        auto isOff = Get<Query>(dll, "?IsOff@Switch@UI@Jet@@QBA_NXZ");
        CHECK(isOff(sw) && !sw->IsGrey() && !sw->GetValueBool());
        Caption(dll, sw);
        CHECK(sw->GetOnText() == sw->GetOffText());
        Mouse(sw, events, click);
        sw->SetCallback(PString("OnUpdate"), update);
        sw->SetCallback(PString("OnSwOn"), CallBack(&events, &Events::On));
        sw->SetCallback(PString("OnSwOff"), CallBack(&events, &Events::Off));
        sw->SetOnText(on);
        sw->SetOffText(off);
        sw->SetGrey(true);
        sw->SetValueBool(true);
        CHECK(sw->IsGrey() && sw->IsOn() && !isOff(sw) && sw->GetValueBool());
        CHECK(sw->GetOnText() == on && sw->GetOffText() == off && sw->GetDisplayValue() == on);
        sw->SetDisabled(true);
        sw->SetValueBool(false);
        sw->SetGrey(false);
        CHECK(!sw->IsGrey() && isOff(sw) && sw->GetValueString() == on && sw->GetDisplayValue() == off);
        sw->SetDisabled(false);
        CHECK(events.log.empty());

        Region* path = nullptr;
        const Point point{2, 4};
        auto release = [&](bool clickRelease) {
            CHECK(sw->LDown(&path, point) && events.pressed(sw));
            CHECK(sw->LUp(&path, point, clickRelease) && !events.pressed(sw));
            CHECK(sw->GetValueBool() == sw->IsOn());
            CHECK(sw->GetDisplayValue() == (sw->IsOn() ? on : off));
        };
        release(true);
        CHECK(sw->IsOn() && events.log == "d+1");
        release(true);
        CHECK(sw->IsOn() == radio);
        CHECK(events.log == (radio ? "d+1d1" : "d+1d-0"));
        sw->SetValueBool(false);
        release(false);
        CHECK(sw->IsOn() && events.log.substr(events.log.size() - 2) == "d1");
        sw->Unselect();
        CHECK(sw->IsOn() == check);
        sw->SetValueBool(false);
        sw->SelectSame();
        CHECK(sw->IsOn() != check);
        sw->SetValueBool(false);
        sw->Select();
        CHECK(sw->IsOn() == radio);
    }
    CHECK(click.Target()->refs == 1 && update.Target()->refs == 1 && off.node->refs == refs);
    return events.log;
}

std::string Run(HMODULE dll, const char* name)
{
    module = name;
    CHECK(dll);
    {
        Control<Static> label(dll, "??0Static@UI@Jet@@QAE@XZ", "??_DStatic@UI@Jet@@QAEXXZ");
        Caption(dll, label.p);
        CHECK(!label.p->KeyPress({0x1d0080}));
    }
    Events events{{}, nullptr, Get<Query>(dll, "?IsPressed@Button@UI@Jet@@QBA_NXZ")};
    CallBack click(&events, &Events::Click);
    {
        Control<Button> button(dll, "??0Button@UI@Jet@@QAE@XZ", "??_DButton@UI@Jet@@QAEXXZ");
        Caption(dll, button.p);
        Mouse(button.p, events, click);
        Region* path = nullptr;
        const Point point{1, 2};
        CHECK(button.p->LDown(&path, point) && button.p->LUp(&path, point, true));
        CHECK(!events.pressed(button.p) && events.log == "dU");
        button.p->SetCallback(PString("OnClick"), {});
        CHECK(click.Target()->refs == 1 && button.p->LClick(&path, point) && events.log == "dU");
    }
    events.log += SwitchActions<Switch>(dll, "??0Switch@UI@Jet@@QAE@XZ", "??_DSwitch@UI@Jet@@QAEXXZ", false, false);
    events.log += SwitchActions<Check>(dll, "??0Check@UI@Jet@@QAE@XZ", "??_DCheck@UI@Jet@@QAEXXZ", true, false);
    events.log += SwitchActions<Radio>(dll, "??0Radio@UI@Jet@@QAE@XZ", "??_DRadio@UI@Jet@@QAEXXZ", false, true);
    return events.log;
}
} // namespace

int main()
{
    auto retail = Run(LoadLibraryA("InterfaceSystem_7c_orig.dll"), "retail");
    auto local = Run(LoadLibraryA("InterfaceSystem_7c.dll"), "local");
    CHECK(retail == local);
    std::puts("Static, Button, Switch, Check and Radio: captions, input, selection and callback order passed");
}
