// InterfaceSystem_7c, 0x10035010..0x1003776e.
#include "OSDProfile.h"

#include <cmath>
#include <cstring>
#include <malloc.h>

namespace Jet {

const Color OSDProfile::colors[20] = {
    {1, .3f, .3f, 1},   {1, .6f, .3f, 1},   {1, 1, .3f, 1},     {.6f, 1, .3f, 1},   {.3f, 1, .3f, 1},
    {.3f, 1, .6f, 1},   {.3f, 1, 1, 1},     {.3f, .6f, 1, 1},   {.3f, .3f, 1, 1},   {.6f, .6f, .6f, 1},
    {.6f, .3f, .3f, 1}, {.6f, .6f, .6f, 1}, {.6f, .6f, .6f, 1}, {.6f, .6f, .6f, 1}, {.6f, .6f, .6f, 1},
    {.6f, .6f, .6f, 1}, {.6f, .6f, .6f, 1}, {.6f, .6f, .6f, 1}, {.6f, .6f, .6f, 1}, {.6f, .6f, .6f, 1},
};
unsigned OSDProfile::numColors = 20;

namespace {
struct Vertex {
    float x, y, z;
    unsigned long color;
};
static_assert(sizeof(Vertex) == 16);

struct GraphState {
    Display* display;
    bool texture, lighting, blend;

    explicit GraphState(const RenderKernel* kernel) : display(kernel->GetDisplay()),
        texture(VCall<bool>(display, 0xa8)), lighting(display->GetLightingMode()), blend(display->GetAlphaBlendMode()) {}

    void Begin(bool textured = false) const
    {
        VCall<void>(display, 0xac, textured);
        display->SetLightingMode(false);
    }
    void Restore() const
    {
        VCall<void>(display, 0xac, texture);
        display->SetLightingMode(lighting);
    }
};

int PixelWidth(float width)
{
    const float biased = width - 0.5f;
#if defined(_M_IX86)
    int result;
    __asm {
        fld biased
        fistp result
    }
    return result;
#else
    return static_cast<int>(std::nearbyint(biased));
#endif
}

unsigned VisibleRows()
{
    const int n = Profile::GetFuncsCount();
    return n > 10 ? 10 : n;
}
}  // namespace

OSDProfile::OSDProfile() : OSDProfile(PString("Profiling Display"), 100000) {}
OSDProfile::OSDProfile(const PString& name, int priority) : OSD(name, priority) { Initialize(); }
OSDProfile::OSDProfile(LayerGroup* group, const PString& name, int priority) : OSD(group, name, priority) { Initialize(); }
// As in the original, copying the array copies the history pointers, not the histories themselves.
OSDProfile::OSDProfile(const OSDProfile&) = default;
OSDProfile& OSDProfile::operator=(const OSDProfile&) = default;

void __cdecl OSDProfile::Initialize()
{
    std::memset(frameTimes, 0, sizeof(frameTimes));
    if (LayerManager* manager = GetLayerManager()) {
        const auto* kernel = VCall<RenderKernel*>(manager, 4);
        traceWidth = PixelWidth(kernel->GetDisplay()->GetTargetSize().w * 0.8f);
    }
}

OSDProfile::~OSDProfile()
{
    count = VisibleRows();
    Profile::Info** funcs = Profile::GetFuncs();
    for (unsigned i = 0; i < histories.Count(); ++i) {
        for (unsigned j = 0; j < count; ++j) {
            if (reinterpret_cast<ExtraInfo*>(funcs[j]->unknown1c) == histories[i]) {
                funcs[j]->unknown1c = 0;
                break;
            }
        }
    }
    for (unsigned i = 0; i < histories.Count(); ++i) delete histories[i];
}

void __cdecl OSDProfile::SetGraph(unsigned value) { graph = value; }
unsigned __cdecl OSDProfile::GetGraph() const { return graph; }
void __cdecl OSDProfile::SetTracePointGraphWidth(unsigned value) { traceWidth = value; }
unsigned __cdecl OSDProfile::GetTracePointGraphWidth() const { return traceWidth; }
void __cdecl OSDProfile::SetTracePointNumFrames(unsigned value) { traceFrames = value; }
unsigned __cdecl OSDProfile::GetTracePointNumFrames() const { return traceFrames; }
float __cdecl OSDProfile::GetHeight() const { return OSD::GetHeight(); }

void __cdecl OSDProfile::Update(float elapsed)
{
    static float displayClock, sortClock;
    displayClock += elapsed;
    sortClock += elapsed;
    if (sortClock > Profile::GetSortFrequency()) {
        if (!paused) Profile::Sort();
        sortClock -= Profile::GetSortFrequency();
    }
    if (!(displayClock > Profile::GetDisplayPeriod())) return;
    if (!paused) {
        count = VisibleRows();
        Profile::Info** funcs = Profile::GetFuncs();
        frameTimes[cursor] += displayClock * 1.0e9f;
        for (unsigned i = 0; i < count; ++i) {
            Profile::Info& f = *funcs[i];
            // Profile::Info +0x1c is the Win32 history pointer and follows the function through sorts.
            auto* history = reinterpret_cast<ExtraInfo*>(f.unknown1c);
            if (!history) {
                const size_t length = std::strlen(f.name);
                history = new ExtraInfo{length > 25 ? f.name + (length - 25) : f.name, {}};
                f.unknown1c = reinterpret_cast<unsigned long>(history);
                histories.Add(history);
            }
            rows[i] = history;
            history->ticks[cursor] = f.time;
        }
        cursor = (cursor + 1) & 63;
        frameTimes[cursor] = 0;
    }
    displayClock = 0;
    Profile::Reset();
}

InputEvent::Propagation __cdecl OSDProfile::OnMouseEvent(const MouseEvent& event)
{
    if (((event.header >> 16) & 0xff) == MouseEvent::MOUSE_CLICK && (event.header & 3) == 3) {
        const int height = static_cast<int>(static_cast<double>(count) * GetHeight());
        if (event.y >= pos.y && event.y < pos.y + height) {
            if (event.x >= pos.x + 170 && event.x < pos.x + 298) {
                if (++graph > 2) graph = 0;
            } else if (event.x >= pos.x && event.x < pos.x + 170) {
                paused = !paused;
            }
        }
    }
    return InputEvent::PROPAGATE;
}

void __cdecl OSDProfile::Render()
{
    Point p = pos;
    const int line = static_cast<int>(GetHeight());
    // The legend and the graph have separate exception handlers in the retail overlay.
    try {
        const bool trace = graph == 4;
        const auto* names = trace ? Profile::GetTraceInfo() : nullptr;
        const unsigned n = trace ? Profile::GetNumTracePoints() : count;
        if (trace) p.y += line;
        for (unsigned i = 0; i < n; ++i) {
            color = colors[trace && i >= numColors ? numColors - 1 : i];
            char label[51];
            std::strncpy(label, trace ? names[i].name : rows[i]->name, 50);
            label[50] = 0;
            RenderString(p, label, 0x7fffffff);
            p.y += line;
        }
    } catch (...) {
        return;
    }
    p = {pos.x + 170, pos.y};
    try {
        switch (graph) {
        case 0: RenderBarGraph(p); break;
        case 1: RenderGraph(p); break;
        case 2: RenderMiniGraph(p); break;
        case 3: RenderFrameTimeGraph(p); break;
        case 4: RenderTracePointGraph(p); break;
        }
    } catch (...) {
        return;
    }
}

unsigned OSDProfile::ExtraInfo::Peak() const
{
    unsigned peak = 0;
    for (unsigned value : ticks) if (value > peak) peak = value;
    return peak;
}

unsigned OSDProfile::Peak() const
{
    unsigned peak = 0;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned local = rows[i]->Peak();
        if (local > peak) peak = local;
    }
    return peak;
}

void __cdecl OSDProfile::RenderGraph(const Point& start)
{
    const GraphState state(Kernel());
    const float height = GetHeight() * 10;
    state.Begin();
    const unsigned peak = Peak();
    for (unsigned i = count; i != 0; --i) RenderGraph(start, rows[i - 1], colors[i - 1], height, peak ? peak : 1);
    state.Restore();
}

void __cdecl OSDProfile::RenderMiniGraph(const Point& start)
{
    const GraphState state(Kernel());
    Point p = start;
    const float height = GetHeight();
    state.Begin();
    for (unsigned i = 0; i < count; ++i) {
        RenderGraph(p, rows[i], colors[i], height, rows[i]->Peak());
        p.y += static_cast<int>(height);
    }
    state.Restore();
}

// The x87 chains below run at the CRT's 53-bit precision. Keep their intermediates double until
// the original single-precision stores; the origin and baseline additions are SSE float operations.
void __cdecl OSDProfile::RenderGraph(const Point& start, const ExtraInfo* info, const Color& tint,
                                    float height, unsigned peak)
{
    if (!peak) return;
    const RenderKernel* kernel = Kernel();
    Display* display = kernel->GetDisplay();
    const float x = static_cast<float>(start.x), bottom = static_cast<float>(start.y) + height;
    const unsigned long packed = Display::ConvertColor(tint);
    Vertex vertices[65];
    for (unsigned i = 0; i < 64; ++i) {
        const double ratio = static_cast<double>(info->ticks[(cursor + i) & 63]) / peak;
        vertices[i + 1] = {x + i * 2.0f, static_cast<float>(bottom - ratio * height), 0, packed};
    }
    vertices[0] = vertices[1];  // the strip starts with a zero-length segment
    display->DrawUser(3, 2, 64, vertices, 65);
}

void __cdecl OSDProfile::RenderBarGraph(const Point& start)
{
    const GraphState state(Kernel());
    Point p = start;
    const float height = GetHeight();
    state.Begin();
    const unsigned peak = Peak();
    for (unsigned i = 0; i < count; ++i) {
        const ExtraInfo& info = *rows[i];
        RenderBar(p, colors[i], info.ticks[(cursor - 1) & 63], peak, info.Peak());
        p.y += static_cast<int>(height);
    }
    state.Restore();
}

void __cdecl OSDProfile::RenderBar(const Point& start, const Color& tint, unsigned ticks, unsigned peak,
                                  unsigned localPeak)
{
    const RenderKernel* kernel = Kernel();
    Display* display = kernel->GetDisplay();
    const unsigned long packed = Display::ConvertColor(tint);
    const float x = static_cast<float>(start.x), y = static_cast<float>(start.y);
    // Unlike the strip graph, a zero peak still submits both fans, including the 0/0 coordinates.
    const float right = x + static_cast<float>(ticks * 128.0 / peak);
    const float bottom = y + (GetHeight() - 2);
    const float mark = static_cast<float>(x + localPeak * 128.0 / peak);
    Vertex vertices[] = {
        {x, y, 0, packed}, {x, bottom, 0, packed}, {right, bottom, 0, packed}, {right, y, 0, packed},
        {mark, y, 0, packed}, {mark, bottom, 0, packed}, {mark + 2, bottom, 0, packed}, {mark + 2, y, 0, packed},
    };
    display->DrawUser(3, 5, 2, vertices, 4);
    display->DrawUser(3, 5, 2, vertices + 4, 4);
}

void __cdecl OSDProfile::RenderFrameTimeGraph(const Point& start)
{
    const GraphState state(Kernel());
    if (!Profile::GetChildTime()) {
        state.Begin(true);
        Point p = start;
        const int line = static_cast<int>(GetHeight());
        try {
            color = colors[0];
            RenderString(p, "Cannot display graph", 0x7fffffff);
            p.y += line;
            RenderString(p, "Must be in child time mode.", 0x7fffffff);
        } catch (...) {
            // Unlike a failed graph draw, an error printing this warning still restores display state.
        }
        state.Restore();
        return;
    }

    state.display->SetAlphaBlendMode(true);
    const float height = GetHeight() * 10;
    state.Begin();
    float peak = frameTimes[0];
    unsigned other[64];
    for (unsigned i = 0; i < 64; ++i) {
        peak = peak > frameTimes[i] ? peak : frameTimes[i];
        double remaining = frameTimes[i];
        for (unsigned j = 0; j < count; ++j) remaining -= rows[j]->ticks[i];
        const float rounded = static_cast<float>(remaining);
        other[i] = rounded < 0 ? 0 : static_cast<unsigned>(static_cast<__int64>(rounded));
    }
    if (peak <= 0) {
        state.Restore();  // the empty-history path leaves alpha blending on
        return;
    }
    const float scale = height / peak;
    unsigned totals[64]{};
    RenderObjectTime(start, colors[count], other, totals, height, scale);
    for (unsigned i = count; i != 0; --i)
        RenderObjectTime(start, colors[i - 1], rows[i - 1]->ticks, totals, height, scale);
    state.display->SetAlphaBlendMode(state.blend);
    state.Restore();
}

void __cdecl OSDProfile::RenderObjectTime(const Point& start, Color tint, const unsigned* ticks,
                                         unsigned* totals, float height, float scale)
{
    if (scale == 0) return;
    const RenderKernel* kernel = Kernel();
    Display* display = kernel->GetDisplay();
    const float x = static_cast<float>(start.x), bottom = static_cast<float>(start.y) + height;
    tint.a = 0.7f;
    const unsigned long packed = Display::ConvertColor(tint);
    Vertex vertices[256];
    for (unsigned i = 0; i < 64; ++i) {
        const unsigned index = (cursor + i) & 63;
        const unsigned base = totals[index];
        const unsigned top = base + ticks[index];
        const float y1 = static_cast<float>(bottom - static_cast<double>(base) * scale);
        const float y2 = static_cast<float>(bottom - static_cast<double>(top) * scale);
        totals[index] = top + 1;
        const float left = x + 2.0f * i;
        Vertex* v = vertices + i * 4;
        v[0] = {left, y1, 0, packed};
        v[1] = {left, y2, 0, packed};
        v[2] = {left + 1, y1, 0, packed};
        v[3] = {left + 1, y2, 0, packed};
    }
    display->DrawUser(3, 1, 128, vertices, 256);
}

void __cdecl OSDProfile::RenderTracePointGraph(const Point& start)
{
    static float window = 2.0e9f;
    const GraphState state(Kernel());
    const float x = static_cast<float>(start.x), y = static_cast<float>(start.y);
    const float scale = static_cast<float>(static_cast<double>(traceWidth) / window);
    const float height = GetHeight();
    const unsigned current = Profile::GetTraceFrame();
    const auto* traces = Profile::GetFrameTraceData();
    const unsigned end = traces[current].points[0].time;
    unsigned first = (current - 1) & 127;
    unsigned frames = 1, points = traces[first].count;
    float duration = static_cast<float>(end - traces[first].points[0].time);
    for (;;) {
        const unsigned previous = (first - 1) & 127;
        const float dt = static_cast<float>(traces[first].points[0].time - traces[previous].points[0].time);
        duration += dt;
        if (duration > window || previous == current || dt == 0) break;
        first = previous;
        ++frames;
        points += traces[first].count;
    }
    if (!points) return;

    // Each event owns the interval up to the next event, including across a frame boundary.
    auto* vertices = static_cast<Vertex*>(_alloca(points * 2 * sizeof(Vertex)));
    Vertex* v = vertices;
    unsigned origin = 0;
    for (unsigned i = 0; i < frames; ++i) {
        const auto& frame = traces[(first + i) & 127];
        for (unsigned j = 0; j < frame.count; ++j) {
            const auto& point = frame.points[j];
            if (v == vertices) origin = point.time;
            const float left = static_cast<float>(x + static_cast<double>(point.time - origin) * scale);
            if (v != vertices) v[-1].x = left;
            const unsigned id = point.id;
            const unsigned long packed = Display::ConvertColor(colors[id < numColors ? id : numColors - 1]);
            const float row = static_cast<float>(y + (id + 1.5) * height);
            v[0] = v[1] = {left, row, 0, packed};
            v += 2;
        }
    }
    v[-1].x = static_cast<float>(x + static_cast<double>(end - origin) * scale);
    state.display->SetAlphaBlendMode(true);
    state.Begin();
    state.display->DrawUser(3, 1, points, vertices, 2 * points);
    state.display->SetAlphaBlendMode(state.blend);
    state.Restore();

    color = colors[1];
    String label;
    label.Setf("%d frames, %4.3f seconds", frames, static_cast<double>(window) * 1.0e-9f);
    RenderString(label, 0x7fffffff);
    if (frames < traceFrames - 3) window *= 1.2f;
    else if (frames < traceFrames - 1) window *= 1.05f;
    else if (frames > traceFrames + 20) window *= 0.4f;
    else if (frames > traceFrames + 10) window *= 0.8f;
    else if (frames > traceFrames + 1) window *= 0.95f;
}

}  // namespace Jet
