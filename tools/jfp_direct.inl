// Real slot 14, recorded DirectInput 8 responses. No physical device or window.
struct InputPackets {
    void** table;
    HRESULT acquired = S_FALSE, state = S_OK, data = S_OK;
    unsigned acquisitions = 0, polls = 0, reads = 0;
    DWORD count = 0;
    struct Record { DWORD offset, value, time, sequence, app; } records[512]{};

    static HRESULT __stdcall property(InputPackets*, const GUID*, const DWORD* p)
    {
        require(p[0] == 20 && p[1] == 16, "axis property");
        return S_OK;
    }
    static HRESULT __stdcall acquire(InputPackets* d) { ++d->acquisitions; return d->acquired; }
    static HRESULT __stdcall poll(InputPackets* d) { return ++d->polls == 1 ? E_FAIL : S_OK; }
    static HRESULT __stdcall snapshot(InputPackets* d, DWORD size, DWORD* out)
    {
        if (FAILED(d->state)) return d->state;
        std::memset(out, 0, size);
        if (size == 80) {
            out[0] = 50;
            out[8] = 0xfffe;
            out[9] = 0xffff;
            out[12] = 0x80;
        } else if (size == 20) out[1] = 6;
        else require(size == 256, "keyboard snapshot");
        return S_OK;
    }
    static HRESULT __stdcall buffered(InputPackets* d, DWORD size, Record* out, DWORD* count, DWORD flags)
    {
        require(size == sizeof(Record) && *count >= d->count && !flags, "record layout");
        ++d->reads;
        *count = d->count;
        std::memcpy(out, d->records, size * *count);
        return d->data;
    }
};

struct InputTrace : InputObserver {
    std::string events;
    InputEvent::Propagation __cdecl OnInputEvent(const UId&, const InputEvent& e) override
    {
        char text[96];
        switch (e.type & 0xf0) {
        case InputEvent::EVENT_LOST: events += 'L'; break;
        case InputEvent::EVENT_GET: events += 'G'; break;
        case InputEvent::EVENT_AXIS:
            std::snprintf(text, sizeof text, " A%u:%d/%d@%lu", e.code, e.value, e.delta, e.time);
            events += text;
            break;
        case InputEvent::EVENT_POV:
            std::snprintf(text, sizeof text, " P%u:%d@%lu", e.code, e.value, e.time);
            events += text;
            break;
        case InputEvent::EVENT_KEY:
            if ((e.type & 15) != DEVICE_KEYBOARD) {
                std::snprintf(text, sizeof text, " B%u:%u@%lu", e.code, e.down, e.time);
                events += text;
            }
        }
        return InputEvent::PROPAGATE;
    }
};

static void packets(void* table, int type, bool local)
{
    void* slots[26]{};
    slots[6] = reinterpret_cast<void*>(&InputPackets::property);
    slots[7] = reinterpret_cast<void*>(&InputPackets::acquire);
    slots[9] = reinterpret_cast<void*>(&InputPackets::snapshot);
    slots[10] = reinterpret_cast<void*>(&InputPackets::buffered);
    slots[25] = reinterpret_cast<void*>(&InputPackets::poll);
    InputPackets d{slots};
    unsigned words[0xa40 / 4]{};
    auto* dev = ::new (static_cast<void*>(words)) InputDevice(nullptr);
    const auto saved = words[0];
    words[0] = reinterpret_cast<unsigned>(table);
    words[0x24 / 4] = type;
    words[0x234 / 4] = 1;
    words[0x238 / 4] = reinterpret_cast<unsigned>(&d);
    InputTrace trace;
    dev->AddObserver(&trace, 1);
    auto tick = [&] { VCall<void>(dev, 56, 0.125f); };
    const char* expected;
    if (type == DEVICE_JOYSTICK) {
        words[0x2c8 / 4] = 2;
        words[0x2ac / 4] = 1;
        words[0x240 / 4] = 3;
        words[0x244 / 4] = 50;
        d.data = E_FAIL;
        tick();
        tick();
        require(d.acquisitions == 2 && d.polls == 3 && d.reads == 2, "joystick poll retry");
        d.data = S_OK;
        d.records[0] = {0, 3, 10};       // exactly at threshold
        d.records[1] = {0, 40, 11};      // threshold follows packet ordinal, not axis
        d.records[2] = {0, 12, 12};
        d.records[3] = {0, 0, 13};
        d.records[4] = {0x28, 35999, 14};
        d.records[5] = {0x2c, 65535, 15};
        d.records[6] = {0x4f, 128, 16};
        d.records[7] = {1, 21, 17};      // not an axis offset
        d.count = 8;
        tick();
        const auto& js = dev->GetState().joystick;
        std::fprintf(stderr, "joy snapshot=%d delta=%d pov=%d/%d history=%u\n",
                     js.position[0], js.delta[0], js.pov[0], js.pov[1], words[0x260 / 4]);
        expected = "LLG A0:12/12@12 A0:0/-12@13 P2:35999@14 P3:-1@15 B31:255@16";
        require(js.buttons[0] == 128 && js.pressure[0] == 255 && js.pov[0] == 65534 && js.pov[1] == -1,
                "joystick snapshot");
    } else {
        d.acquired = E_FAIL;
        tick();
        tick();
        d.acquired = S_FALSE;
        d.state = E_FAIL;
        tick();
        d.state = S_OK;
        d.data = E_FAIL;
        tick();
        d.data = S_OK;
        if (type == DEVICE_MOUSE) {
            words[0x250 / 4] = 9;
            words[0x25c / 4] = 20;
            d.records[0] = {4, 12, 71};
            d.records[1] = {12, 128, 72};
            d.count = 2;
            expected = "LG A1:9/12@71 B0:255@72";
        } else expected = "LGLG";
        tick();
        d.state = E_FAIL;
        tick();
        require(d.reads == 2, "failed state skips buffered data");
        if (type == DEVICE_KEYBOARD) {
            d.acquired = S_OK;
            d.state = S_OK;
            d.data = E_FAIL;
            tick();
            d.data = S_OK;
            tick();
        }
    }
    std::fprintf(stderr, "input %d: %s\n", type, trace.events.c_str());
    require(trace.events == expected, "buffered event order, values and timestamps");
    if (type == DEVICE_JOYSTICK)
        require(dev->GetState().joystick.position[0] == 50 && !words[0x260 / 4] &&
                !dev->GetState().joystick.pov[2] && !dev->GetState().joystick.pov[3], "independent joystick state");
    if (type == DEVICE_MOUSE)
        require(dev->GetState().mouse.position[1] == 6 && words[0x240 / 4] == 9, "independent mouse state");
    if (local && type != DEVICE_KEYBOARD) {
        // Stock walks the threshold/range pointer outside the object on long batches.
        trace.events.clear();
        d.state = S_OK;
        d.count = 512;
        for (auto& r : d.records) r = {0xffffffffu};
        d.records[511] = {4, 60, 99};
        tick();
        require(trace.events == (type == DEVICE_MOUSE ? " A1:20/60@99" : " A1:60/60@99"),
                "last buffered record uses its axis bounds");
    }
    dev->RemoveObserver(&trace);
    words[0] = saved;
    dev->InputDevice::~InputDevice();
}
