// Run once per isolated plugins.ini fixture with InterfaceSystem_7c.dll under its normal name; compare stdout.
#define NOMINMAX
#include "UiRenderFixture.h"
#include "LocalVtable.h"
#include "../ui/InterfaceSystem_7c/Desktop.h"
#include "../ui/InterfaceSystem_7c/Region.h"

namespace {
using namespace Jet;
using namespace Jet::UI;
static_assert(sizeof(void*) == 4);

void Check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

template<class F> F Proc(HMODULE module, const char* name)
{
    auto proc = GetProcAddress(module, name);
    Check(proc != nullptr, name);
    return reinterpret_cast<F>(proc);
}

struct Registry : PluginBase { using PluginBase::LookupPluginType; };

// No headless keyboard/mouse plugin or public device registration exists. As in diff_is_uiext, seed only
// Input's device cache (+0x2c), here with real Jet devices. Events never leave the in-process observer list.
struct DeviceEvents : InputDevice {
    static void Attach(Input& input, InputDevice& device, const UId& id, InputDeviceType type)
    {
        device.*&DeviceEvents::instanceId = id;
        (device.*&DeviceEvents::state).type = type;
        AutoReference<InputDevice> ref;
        device.AddReference();
        ref = &device;
        auto* devices = reinterpret_cast<Input::DeviceList*>(reinterpret_cast<unsigned char*>(&input) + 0x2c);
        devices->Add(ref);
    }
    using InputDevice::InputGetEvent;
    using InputDevice::KeyEvent;
    using InputDevice::CharEvent;
    using InputDevice::AxisEvent;
    using InputDevice::ButtonEvent;
};

struct Receiver {
    int calls = 0;
    void __cdecl Invoke() { ++calls; }
};

// Exercise the real primary and secondary dispatch paths, including the four VC8-only tails.
void CheckFactories(HMODULE module)
{
    const UId regions("7653E000-BFD3-11d4-9AD7-0001025364B8");
    const UId controls("7653E001-BFD3-11d4-9AD7-0001025364B8");
    const char* names[] = {
        "ListView", "Auxiliary", "Dialog", "DialogFiles", "DialogMessage", "DialogOpenFile", "DialogPopup",
        "DialogQuery", "DialogToolTip", "DragnDrop", "Group", "Button", "Check", "Cluster", "Custom", "DropDown",
        "EditBox", "Menu", "MenuItem", "Radio", "Progress", "RollUp", "Row", "Scroller", "Sep", "Slider", "Switch",
        "Static", "Spin", "Tab", "Window", "SplitWin"
    };
    for (const char* name : names) {
        const PString key(name);
        PluginType* factory = nullptr;
        if (Registry::LookupPluginType(&factory, controls, key).code)
            Check(!Registry::LookupPluginType(&factory, regions, key).code, name);
        auto* root = static_cast<PluginFactoryBase<Region>*>(factory)->CreateInstance();
        factory->ReleaseReference();
        Check(root && root->PluginInstance::GetName() == key, name);
        ReferenceCount* counted = root;
        auto** primary = *reinterpret_cast<void***>(root);
        auto** secondary = *reinterpret_cast<void***>(counted);
        Check(VtableOwner(primary, module) && VtableOwner(secondary, module), name);
        Check(dynamic_cast<void*>(counted) == root, "secondary RTTI displacement");
        const auto displacement = reinterpret_cast<char*>(counted) - reinterpret_cast<char*>(root);
        std::printf("%s vb=%x slots=%d,%d opaque=%d\n", name, displacement, LocalVtableLength(module, primary),
                    LocalVtableLength(module, secondary), root->IsOpaque());
        counted->AddReference();
        Check(!counted->ReleaseReference() && counted->ReleaseReference(), name);
    }
}

void Exercise(HMODULE module, Desktop* desktop, OS& os, Input& input, KeyboardDevice& keyboard, MouseDevice& mouse)
{
    auto getState = Proc<State*(__cdecl*)(const Desktop*)>(module, "?GetState@Desktop@UI@Jet@@QBAPAVState@23@XZ");
    auto findState = Proc<State*(__cdecl*)(Desktop*, const PString&)>(module,
        "?FindState@Desktop@UI@Jet@@QAAPAVState@23@ABVPString@3@@Z");
    auto getName = Proc<const PString&(__cdecl*)(const State*)>(module, "?GetName@State@UI@Jet@@QBAABVPString@3@XZ");
    auto getFocus = Proc<Region*(__cdecl*)(State*)>(module, "?GetFocus@State@UI@Jet@@QAAPAVRegion@23@XZ");
    auto* state = getState(desktop);
    Check(state && !desktop->GetKeyFocus() && !desktop->HasPopups(), "initial desktop state");
    const auto& name = getName(state);
    Check(findState(desktop, name) == state && !findState(desktop, PString("no-such-state")), "state registry");
    auto* task = desktop->task;
    Check(task && Proc<Desktop*(__thiscall*)(InterfaceTask*)>(module,
        "?GetDesktop@InterfaceTask@UI@Jet@@QAEPAVDesktop@23@XZ")(task) == desktop, "interface task owner");
    const PString taskName = task->GetName();
    auto* manager = GetTaskManager();
    Check(manager->GetTask(taskName) == task, "task registered");
    auto* context = desktop->GetContext();
    std::printf("task=%s state=%s size=%dx%d roots=%u\n", taskName.Text(), name.Text(), context->width,
                context->height, context->regions.Count());

    auto* extension = desktop->GetInput().Get();
    Check(extension && extension->GetKeyboard() == &keyboard && extension->GetMouse() == &mouse &&
          extension->HasObserver(desktop), "input extension attached");
    // VC8 rewrites three vfptrs after calling the imported constructors (b56d, b573, b923).
    const auto base = reinterpret_cast<uintptr_t>(module);
    const bool retail = reinterpret_cast<uintptr_t>(GetProcAddress(module, "JetGetPluginsInterfaceSystem")) == base + 0x27040;
    auto checkTable = [&](void* object, unsigned rva, const char* owner, const char* symbol) {
        const auto expected = retail ? base + rva : reinterpret_cast<uintptr_t>(Proc<void*>(GetModuleHandleA(owner), symbol));
        Check(*static_cast<uintptr_t*>(object) == expected, symbol);
    };
    checkTable(extension, 0x5caf8, "InputSystem_7c.dll", "??_7InputUIExtension@Jet@@6B@");
    checkTable(static_cast<ReferenceCount*>(extension), 0x5cb0c, "InputSystem_7c.dll",
               "??_7InputUIExtension@Jet@@6BReferenceCount@1@@");
    checkTable(desktop->database, 0x5cb48, "KernelResource_7c.dll", "??_7ResourceNamelessDatabase@Jet@@6B@");
    (keyboard.*&DeviceEvents::InputGetEvent)(1001);
    (mouse.*&DeviceEvents::InputGetEvent)(1002);
    Receiver receiver;
    state->BindKey(0x1e, {0x80}, CallBack(&receiver, &Receiver::Invoke));
    const auto unbound = desktop->OnKeyboardEvent({0x001f0080});
    const auto bound = desktop->OnKeyboardEvent({0x001e0080});
    Check(unbound == InputEvent::PROPAGATE && bound == InputEvent::STOP && receiver.calls == 1, "hotkey propagation");
    (keyboard.*&DeviceEvents::KeyEvent)(0x1e, INPUT_DOWN, 1010);
    (keyboard.*&DeviceEvents::KeyEvent)(0x1e, INPUT_UP, 1020);
    std::printf("keys=%d,%d calls=%d\n", unbound, bound, receiver.calls);

    (mouse.*&DeviceEvents::AxisEvent)(0, 23, 23, 1030);
    (mouse.*&DeviceEvents::AxisEvent)(1, 17, 17, 1040);
    Check(input.Update(0.016f), "flush mouse movement");
    const auto frame = task->Update(0.016f);
    const auto& position = desktop->GetMouse();
    Check(position.pos.x == 23 && position.pos.y == 17, "mouse routed from Input through UI extension");
    (mouse.*&DeviceEvents::ButtonEvent)(0, INPUT_DOWN, 1050);
    const int held = position.buttons;
    (mouse.*&DeviceEvents::ButtonEvent)(0, INPUT_UP, 1060);
    Check(held == 1 && !position.buttons, "left button held and released");
    const auto move = desktop->OnMouseEvent({(MouseEvent::MOUSE_MOVE << 16) | 5, 0, 39, 28, 16, 11});
    int x, y;
    Proc<void(__cdecl*)(Desktop*, int&, int&)>(module, "?GetCursorPosition@Desktop@UI@Jet@@QAAXAAH0@Z")(desktop, x, y);
    std::printf("frame=%d mouse=%d,%d held=%d move=%d modifiers=%u focus=%d\n", frame, x, y, held, move,
                unsigned(position.modifiers), getFocus(state) != nullptr);

    Region* edit = desktop->CreateRegion(PString("EditBox"));
    Check(edit && edit->GetID() == UId("7653E00E-BFD3-11d4-9AD7-0001025364B8"), "registered edit control");
    edit->SetSize(120, 20);
    VCall<void, const PString&>(edit, 86 * 4, PString("jet")); // Value::SetValueString
    desktop->SetKeyFocus(edit);
    Check(desktop->GetKeyFocus() == edit, "focus entered edit control");
    const auto control = desktop->OnCharEvent({0, '\n'});
    (keyboard.*&DeviceEvents::CharEvent)('X', 0, 1070);
    const auto printable = desktop->OnCharEvent({0, '!'});
    PString text;
    VCall<PString*>(edit, 81 * 4, &text); // Value::GetValueString, Win32 hidden result follows this
    Check(control == InputEvent::PROPAGATE && printable == InputEvent::STOP && text == PString("jetX!"),
          "only printable characters reach the focused control");
    Proc<void(__cdecl*)(Desktop*, State*)>(module, "?SetState@Desktop@UI@Jet@@QAAXPAVState@23@@Z")(desktop, state);
    Check(!desktop->GetKeyFocus() && !getFocus(state), "reselecting the state clears both focus paths");
    std::printf("chars=%d,%d text=%s unfocused=%d\n", control, printable, text.Text(), desktop->OnCharEvent({0, '?'}));
    Check(edit->ReleaseReference(), "edit released after focus loss");

    // Hold the track for a fixed number of updates, independent of the frame rate.
    Region* slider = desktop->CreateRegion(PString("Slider"));
    Check(slider != nullptr, "registered slider");
    const auto item = Proc<int(__cdecl*)(const Region*)>(module, "?GetCurrentItem@Progress@UI@Jet@@QBAHXZ");
    Mouse press{{80, 6}, 0, 1};
    state->SetFocus(slider);
    state->LDown(press);
    state->UpdateAutomatic(press);
    Check(item(slider) == 3, "a normal track press pages once");
    Proc<void(__cdecl*)(Region*, bool)>(module, "?SetFastLeft@Region@UI@Jet@@QAAX_N@Z")(slider, true);
    for (int page = 2; page <= 4; ++page) {
        state->UpdateAutomatic(press);
        Check(item(slider) == 3 * page, "fast track press pages once per update");
    }
    press.buttons = 0;
    state->UpdateAutomatic(press);
    Check(item(slider) == 12, "release stops automatic paging");
    state->LUp(press);
    state->CheckFocus(slider);
    desktop->SetKeyFocus(nullptr);
    Check(slider->ReleaseReference(), "slider released after mouse up");

    auto* other = desktop->CreateContext(&os, {}, nullptr);
    Check(other && other != context && desktop->GetContext() == other && !desktop->GetInput().Get() &&
          !extension->HasObserver(desktop), "second context detaches the old input observer");
    (keyboard.*&DeviceEvents::KeyEvent)(0x1e, INPUT_DOWN, 1080);
    (keyboard.*&DeviceEvents::KeyEvent)(0x1e, INPUT_UP, 1090);
    const int detached = receiver.calls;
    desktop->DestroyContext(other);
    Check(desktop->GetContext() == context && getState(desktop) == state && desktop->GetInput().Get() == extension &&
          extension->HasObserver(desktop), "destroying active context restores the default input observer");
    (keyboard.*&DeviceEvents::KeyEvent)(0x1e, INPUT_DOWN, 1100);
    (keyboard.*&DeviceEvents::KeyEvent)(0x1e, INPUT_UP, 1110);
    std::printf("context calls=%d,%d observers=%lu\n", detached, receiver.calls, extension->Count());
    desktop->Done();
    Check(!manager->GetTask(taskName) && !extension->HasObserver(desktop), "task and observer removed");
}
} // namespace

int main()
{
    PluginCollection keep(UId(0));
    UiRenderFixture fixture;
    fixture.os.GetOptions()->ProcessRaw("-ResourceCaching- -InputKeyboard=None -InputMouse=None -InputJoystick=None");
    ResourceSystem resources;
    resources.Init(fixture.os.GetOptions());
    InputDriver driver;
    KeyboardDevice keyboard(&driver);
    MouseDevice mouse(&driver);
    Input input;
    Check(input.Init(&fixture.os), "headless input");
    DeviceEvents::Attach(input, keyboard, UIdKeyboard, DEVICE_KEYBOARD);
    DeviceEvents::Attach(input, mouse, UIdMouse, DEVICE_MOUSE);

    PluginType* factory = nullptr;
    const UId id("290B8A20-EAFB-11d4-9AD8-0001025364B8");
    Check(!Registry::LookupPluginType(&factory, id).code && factory, "InterfaceSystem plugin");
    auto module = GetModuleHandleA("InterfaceSystem_7c.dll");
    auto* ui = static_cast<PluginFactoryBase<InterfaceSystem>*>(factory)->CreateInstance();
    factory->ReleaseReference();
    Check(module && ui && ui->GetID() == id && VtableOwner(*reinterpret_cast<void**>(ui), module), "desktop factory");
    auto* render = static_cast<RenderKernel*>(fixture.kernel);
    Check(ui->Init(&fixture.os, render, input), "desktop initialization");
    Check(!ui->Init(&fixture.os, render, input), "duplicate initialization rejected");
    CheckFactories(module);
    Exercise(module, static_cast<Desktop*>(ui), fixture.os, input, keyboard, mouse);
    input.Done();
    Check(ui->ReleaseReference(), "desktop released");
    Check(!keyboard.Count() && !mouse.Count() && !input.IsInitialized(), "device observers removed");
    Check(!GetModuleHandleA("InterfaceSystem_7c_orig.dll"), "standalone desktop");
    std::puts("desktop shutdown complete");
}
