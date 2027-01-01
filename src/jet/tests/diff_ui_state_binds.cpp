// Standalone Win32 states. The named actions normally come from the client of the UI DLL.
#include "../ui/InterfaceSystem_7c/State.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace Jet;
using namespace Jet::UI;

void Require(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "State bindings: %s\n", message);
        std::exit(1);
    }
}

template<class F> F Proc(HMODULE module, const char* name)
{
    auto proc = GetProcAddress(module, name);
    Require(proc != nullptr, name);
    return reinterpret_cast<F>(proc);
}

struct StateStorage {
    alignas(8) unsigned char bytes[0x2d8]{};
    HotKeyList& Keys() { return *reinterpret_cast<HotKeyList*>(bytes + 0x290); }
    CallBackSystem* Bindings() { return *reinterpret_cast<CallBackSystem**>(bytes + 0x29c); }
};
static_assert(sizeof(void*) == 4);

using Bind = void(__cdecl*)(void*, int, unsigned, const CallBack&);
using KeyOp = void(__cdecl*)(void*, int, unsigned);
using EventOp = void(__cdecl*)(void*, const PString&, unsigned);
constexpr unsigned modifiers = 0x36fe9b89;
constexpr unsigned key = 0x1e;

struct Action : CallBackBase {
    Action(int& destroyed) : destroyed(destroyed) {}
    ~Action() override { ++destroyed; }
    void __cdecl Call() override
    {
        ++calls;
        if (replace) replace(state, key, modifiers, *next);
    }
    void __cdecl Call(const PString&, void*, void*) override { Require(false, "unexpected typed dispatch"); }

    PString name{"Draw"};
    int& destroyed;
    int calls = 0;
    Bind replace = nullptr;
    StateStorage* state = nullptr;
    const CallBack* next = nullptr;
};

Action* Register(StateStorage& state, int& destroyed)
{
    auto* action = new Action(destroyed);
    auto* entry = new CallbackEntry{nullptr, nullptr, CallBack(action), {}};
    auto* system = state.Bindings();
    system->callbacks = system->callbacksTail = entry;
    system->callbackCount = 1;
    return action;
}

void Exercise(HMODULE module, bool localOnly = false)
{
    auto construct = Proc<void(__thiscall*)(void*, const PString&)>(module, "??0State@UI@Jet@@QAE@ABVPString@2@@Z");
    auto destroy = Proc<void(__thiscall*)(void*)>(module, "??1State@UI@Jet@@MAE@XZ");
    auto use = Proc<void(__cdecl*)(void*, CallBackSystem*)>(module, "?RegisterCallbackSystem@State@UI@Jet@@QAAXPAVCallBackSystem@23@@Z");
    auto get = Proc<void(__cdecl*)(void*, CallBack*, const PString&)>(module, "?GetCallback@State@UI@Jet@@UAA?AVCallBack@3@ABVPString@3@@Z");
    auto set = Proc<void(__cdecl*)(void*, const PString&, const CallBack&)>(module, "?SetCallback@State@UI@Jet@@UAAXABVPString@3@ABVCallBack@3@@Z");
    auto setDesktop = Proc<void(__cdecl*)(void*)>(module, "?SetDesktop@State@UI@Jet@@SAXPAVDesktop@23@@Z");
    auto bind = Proc<Bind>(module, "?BindKey@State@UI@Jet@@UAAXHVInputUIExtensionState@3@ABVCallBack@3@@Z");
    auto bindName = Proc<void(__cdecl*)(void*, int, unsigned, const PString&)>(module, "?BindKey@State@UI@Jet@@QAAXHVInputUIExtensionState@3@ABVPString@3@@Z");
    auto save = Proc<KeyOp>(module, "?SaveKey@State@UI@Jet@@QAAXHVInputUIExtensionState@3@@Z");
    auto restore = Proc<KeyOp>(module, "?RestoreKey@State@UI@Jet@@QAAXHVInputUIExtensionState@3@@Z");
    auto unbind = Proc<KeyOp>(module, "?UnbindKey@State@UI@Jet@@QAAXHVInputUIExtensionState@3@@Z");
    auto check = Proc<bool(__cdecl*)(void*, const HotKeyList&, unsigned)>(module, "?CheckHotKeys@State@UI@Jet@@IAA_NABVHotKeyList@23@VKeyboardEvent@3@@Z");
    auto bindEvent = Proc<void(__cdecl*)(void*, const PString&, unsigned, const PString&)>(module, "?BindEvent@State@UI@Jet@@QAAXABVPString@3@VInputUIExtensionState@3@0@Z");
    auto saveEvent = Proc<EventOp>(module, "?SaveEvent@State@UI@Jet@@QAAXABVPString@3@VInputUIExtensionState@3@@Z");
    auto unbindEvent = Proc<EventOp>(module, "?UnbindEvent@State@UI@Jet@@QAAXABVPString@3@VInputUIExtensionState@3@@Z");
    auto restoreEvent = Proc<EventOp>(module, "?RestoreEvent@State@UI@Jet@@QAAXABVPString@3@VInputUIExtensionState@3@@Z");

    StateStorage state, overlay;
    construct(&state, PString("Main"));
    construct(&overlay, PString("Overlay"));
    int destroyed = 0;
    auto* draw = Register(state, destroyed);
    auto* overrideDraw = Register(overlay, destroyed);
    auto& local = state.Bindings()->callbacks->callback;
    auto& other = overlay.Bindings()->callbacks->callback;
    use(&state, overlay.Bindings());
    CallBack retained;
    get(&state, &retained, draw->name);
    Require(retained.Target() == overrideDraw && overrideDraw->refs == 2, "external system takes precedence");

    // CallCpp<Desktop> adjusts this through the vbptr at +4, even for Exit.
    static const int vbtable[] = {0, 0x94};
    alignas(8) unsigned char desktop[0xa0]{};
    *reinterpret_cast<const int**>(desktop + 4) = vbtable;
    setDesktop(desktop);
    {
        CallBack exit, unknown;
        get(&state, &exit, PString("Exit"));
        get(&state, &unknown, PString("exit"));
        Require(exit && !unknown, "case-sensitive desktop fallback");
        exit();
        Require(desktop[0x90] == 4, "Exit sets desktop flag");
        set(&state, PString("OnSelection"), other);
        set(&state, PString("ignored"), local);
        Require(overrideDraw->refs == 3 && draw->refs == 1, "selection callback retains its target");
        set(&state, PString("OnSelection"), {});
        Require(overrideDraw->refs == 2, "clearing selection callback");
    }
    setDesktop(nullptr);

    auto& keys = state.Keys();
    auto press = [&] { return check(&state, keys, 0x001e0081); };
    bindName(&state, key + 256, modifiers, draw->name);
    Require(press() && draw->calls == 1 && !check(&state, keys, 0x001e0083), "local named key and modifier mask");
    save(&state, key, modifiers);
    Require(press() && draw->calls == 1, "save marker consumes key");
    bind(&state, key, modifiers, other);
    overrideDraw->replace = bind;
    overrideDraw->state = &state;
    overrideDraw->next = &local;
    Require(press() && overrideDraw->calls == 1 && keys.count == 4, "handler can rebind during dispatch");
    Require(press() && draw->calls == 2, "new binding takes precedence on next press");
    save(&state, key, modifiers);
    bind(&state, key + 1, modifiers, local);
    bind(&state, key, modifiers, other);
    unbind(&state, key, modifiers);
    Require(keys.count == 6 && press() && draw->calls == 2, "unbind stops before nested marker");
    restore(&state, key, modifiers);
    restore(&state, key, modifiers);
    Require(keys.count == 2 && press() && draw->calls == 3 && overrideDraw->refs == 2, "restore preserves unrelated key");

    EventList events{};
    events.root.next = events.root.prev = &events.root;
    const PString event("paint");
    auto* map = state.Bindings();
    map->events = map->eventsTail = new EventEntry{nullptr, nullptr, event, &events};
    map->eventCount = 1;
    bindEvent(&state, event, modifiers, draw->name);
    auto* base = static_cast<EventBind*>(events.root.next);
    Require(events.count == 1 && base->state == 0x36fee989 && base->callback.Target() == draw, "packed local event binding");
    saveEvent(&state, event, modifiers);
    bindEvent(&state, event, modifiers + 1, draw->name);
    bindEvent(&state, event, modifiers, draw->name);
    bindEvent(&state, event, modifiers, PString("missing"));
    unbindEvent(&state, event, modifiers);
    Require(events.count == 3 && draw->refs == 5, "event marker and different state survive unbind");
    restoreEvent(&state, event, modifiers);
    unbindEvent(&state, event, modifiers + 1);
    Require(events.count == 1 && events.root.next == base && events.root.prev == base, "restored event list");
    unbindEvent(&state, event, modifiers);
    Require(!events.count && draw->refs == 3, "event releases ownership");
    if (localOnly) {
        // Retail follows a null link without a save marker.
        restore(&state, key, modifiers);
        Require(keys.count == 1 && !press(), "missing marker removes only matching key");
        restore(&state, key, modifiers);
        Require(keys.count == 1, "exhausted restore leaves unrelated key");
    }

    use(&state, nullptr);
    destroy(&overlay);
    Require(!destroyed && overrideDraw->refs == 1, "returned callback survives registry destruction");
    retained = {};
    Require(destroyed == 1, "last handle deletes callback");
    destroy(&state);
    Require(destroyed == 2, "state releases local registry and keys");
}
} // namespace

int main()
{
    auto retail = LoadLibraryA("InterfaceSystem_7c_orig.dll");
    auto local = LoadLibraryA("InterfaceSystem_7c.dll");
    Require(retail && local && retail != local, "load both UI modules");
    Exercise(retail);
    Exercise(local, true);
    FreeLibrary(local);
    FreeLibrary(retail);
    std::puts("UI State bindings passed");
}
