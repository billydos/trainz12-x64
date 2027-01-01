// Win32 61388: Input::Update -> in-process event source -> InputUIExtension. No OS or device init.
#include <jet/InputSystem.h>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace Jet;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "observe:%d: %s\n", __LINE__, #x); std::exit(2); } } while (0)

static std::string trace;
static unsigned frame;
static float step() { return frame * 0.125f; }
static constexpr int repeat = INPUT_DOWN | INPUT_REPEAT;

struct Source : InputDevice {
    explicit Source(InputDriver* d) : InputDevice(d)
    {
        instanceId = UIdNullDev;
        state.type = DEVICE_KEYBOARD;  // packet discriminator only
    }
    void __cdecl GetCaps(InputDeviceCaps& caps) const override
    {
        caps.id = instanceId;
        caps.type = state.type;
    }
    struct Packet { int type; unsigned long time, packed; } current{};
    void send(int flags, unsigned long time, unsigned long packed = 0)
    {
        const auto outer = current;
        current = {DEVICE_KEYBOARD | flags, time, packed};
        if (flags == InputEvent::EVENT_LOST) InputLostEvent(time);
        else if (flags == InputEvent::EVENT_GET) InputGetEvent(time);
        else {
            current.type |= InputEvent::EVENT_KEY;
            KeyEvent(0x25, flags, time);
        }
        current = outer;
    }
    void __cdecl Update(float dt) override
    {
        CHECK(dt == step());
        trace += 'V';
        switch (frame) {
        case 0: break; // GetDevice's initial update
        case 1:
            send(repeat, 10); // orphan
            send(INPUT_DOWN, 11, 0x250080); // an observer emits a nested repeat at 12
            send(INPUT_DOWN, 13); // duplicate
            break;
        case 2:
            send(repeat, 20, 0x2500c0);
            send(INPUT_UP, 21, 0x250000);
            send(INPUT_UP, 22);
            send(repeat, 23);
            break;
        case 3:
            send(INPUT_DOWN, 30, 0x250080);
            send(InputEvent::EVENT_LOST, 31);
            send(INPUT_DOWN, 32);
            send(InputEvent::EVENT_GET, 33);
            send(repeat, 34); // focus reset cleared the held bit
            break;
        case 4: send(INPUT_DOWN, 40, 0x250080); break;
        case 5: send(INPUT_UP, 50, 0x250000); break;
        default: CHECK(false);
        }
    }
};

struct Driver : InputDriver {
    bool __cdecl Init(OS*) override { std::exit(2); }
    void __cdecl Update(float dt) override { CHECK(dt == step()); trace += 'D'; }
    void __cdecl Enumerate(InputDeviceCapsList& list, int type) override
    {
        CHECK(type == DEVICE_KEYBOARD);
        InputDeviceCaps caps;
        caps.type = type;
        caps.id = UIdNullDev;
        caps.caps = caps.numButtons = caps.buttonMask = caps.numAxes = caps.axisMask = caps.numPovs = caps.unknown34 = 0;
        list.Add(caps);
    }
    AutoReference<InputDevice> __cdecl CreateDevice(const UId& id) override
    {
        CHECK(id == UIdNullDev);
        AutoReference<InputDevice> result;
        result = new Source(this);
        return result;
    }
};

struct Raw : InputExtension {
    Source& source;
    char tag;
    Raw(Source& s, char t) : source(s), tag(t) {}
    InputEvent::Propagation __cdecl OnInputEvent(const UId& id, const InputEvent& e) override
    {
        const auto& packet = source.current;
        CHECK(id == UIdNullDev && e.type == packet.type && e.time == packet.time);
        CHECK(source.GetNumObserverLocks() == (e.time == 12 ? 2 : 1));
        trace += tag;
        if ((e.type & 0xf0) != InputEvent::EVENT_KEY) return InputEvent::STOP; // broadcast ignores STOP
        CHECK(e.code == 0x25 && e.down == ((e.type & INPUT_DOWN) ? 0xff : 0));
        return InputEvent::PROPAGATE;
    }
    void __cdecl Update(float dt) override { CHECK(dt == step()); trace += (tag == 'h' ? 'H' : 'L'); }
    void __cdecl Done() override
    {
        CHECK(GetReferenceCount() == 1 && source.HasObserver(this));
        source.RemoveObserver(this);
        trace += (tag == 'h' ? "-H" : "-L");
    }
    ~Raw() override { CHECK(!source.HasObserver(this)); trace += '~'; }
};

struct Listener : InputUIExtensionObserver {
    Source& source;
    InputUIExtension& ui;
    char tag;
    Listener* remove;
    Listener(Source& s, InputUIExtension& u, char t, Listener* r = nullptr) : source(s), ui(u), tag(t), remove(r) {}
    void __cdecl OnInputLostEvent() override { CHECK(source.current.time == 31); trace += tag; trace += '-'; }
    void __cdecl OnInputGetEvent() override { CHECK(source.current.time == 33); trace += tag; trace += '+'; }
    InputEvent::Propagation __cdecl OnKeyboardEvent(const KeyboardEvent& e) override
    {
        CHECK(e.data && e.data == source.current.packed);
        CHECK(ui.GetNumObserverLocks() == source.GetNumObserverLocks());
        trace += tag;
        if (remove) {
            CHECK(source.current.time == 11 && ui.Count() == 5);
            ui.RemoveObserver(this);
            ui.RemoveObserver(remove);
            CHECK(!ui.HasObserver(this) && !ui.HasObserver(remove));
            source.send(repeat, 12, 0x2500c0);
            CHECK(ui.GetNumObserverLocks() == 1 && ui.Count() == 5); // compact only at outer unlock
        }
        return tag == 'C' && (e.data & 0x40) ? InputEvent::STOP : InputEvent::PROPAGATE;
    }
};

static void exercise()
{
    Driver driver;
    Input input;
    // Seed only the two owning driver slots, count and Done gate (61388 +0xc/+0x18/+0x24/+0x28).
    // Input::Init would instead consult OS options, register crash handlers and load plugins.
    static_assert(sizeof(Input) == 0x44 && sizeof(void*) == 4);
    auto* bytes = reinterpret_cast<unsigned char*>(&input);
    driver.AddReference();
    driver.AddReference();
    *reinterpret_cast<InputDriver**>(bytes + 0x0c) = &driver;
    *reinterpret_cast<InputDriver**>(bytes + 0x18) = &driver;
    *reinterpret_cast<int*>(bytes + 0x24) = 1;
    *reinterpret_cast<bool*>(bytes + 0x28) = true;
    auto ref = input.GetDevice(UIdNullDev);
    CHECK(ref.Get() && trace == "V" && driver.GetReferenceCount() == 4);
    auto& source = *static_cast<Source*>(ref.Get());
    CHECK(source.GetReferenceCount() == 2 && source.IsValid());
    InputUIExtension ui;
    Listener a(source, ui, 'A'), c(source, ui, 'C'), x(source, ui, 'X'), z(source, ui, 'Z'), b(source, ui, 'B', &x);
    ui.AddObserver(&z, -2);
    ui.AddObserver(&b, 2);
    ui.AddObserver(&c, 1);
    ui.AddObserver(&x, -1);
    ui.AddObserver(&a, 3);
    auto* low = new Raw(source, 'l');
    auto* high = new Raw(source, 'h');
    CHECK(low->Init(input) && high->Init(input));
    source.AddObserver(low, -1);
    source.AddObserver(&ui, 0);
    source.AddObserver(high, 1);
    auto update = [&](const char* expected) {
        trace.clear();
        ++frame;
        CHECK(input.Update(step()));
        std::printf("frame=%u order=%s ui=%lu raw=%lu\n", frame, trace.c_str(), ui.Count(), source.Count());
        CHECK(trace == expected && ui.Count() == 3);
        CHECK(!ui.GetNumObserverLocks() && !source.GetNumObserverLocks());
    };
    update("DVhlhABhAClCZlhlLH");
    update("DVhAClhACZlhlhlLH");
    update("DVhACZlhA-C-Z-lhlhA+C+Z+lhlLH");
    CHECK(!low->ReleaseReference());
    update("DVhACZl-L~H");
    CHECK(source.Count() == 2 && !high->ReleaseReference());
    update("DVhACZ-H~");
    CHECK(source.Count() == 1 && source.HasObserver(&ui));
    input.Done();
    CHECK(!input.IsInitialized() && !source.IsValid() && source.GetReferenceCount() == 1);
    trace.clear();
    source.send(INPUT_DOWN, 60, 0x250080);
    CHECK(trace.empty());
    source.RemoveObserver(&ui);
    ui.RemoveObserver(&a);
    ui.RemoveObserver(&c);
    ui.RemoveObserver(&z);
    CHECK(!source.Count() && !ui.Count() && driver.GetReferenceCount() == 2);
    ref = static_cast<InputDevice*>(nullptr);
    CHECK(driver.GetReferenceCount() == 1);
}

int main()
{
    exercise();
    std::puts("complete");
}
