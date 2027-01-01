// Win32 61388: run in the isolated InterfaceSystem fixture with a null renderer.
#define NOMINMAX
#include <windows.h>
#include "LocalVtable.h"
#include "UiRenderFixture.h"
#include <jet/Bitmap.h>
#include <jet/InputSystem.h>
#include <jet/KernelStandard.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace Jet;
static_assert(sizeof(void*) == 4);
const char* scenario;
LONG WINAPI Crash(EXCEPTION_POINTERS* error)
{
    const auto pc = error->ContextRecord->Eip;
    HMODULE owner = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<const char*>(pc), &owner);
    char name[MAX_PATH]{};
    GetModuleFileNameA(owner, name, MAX_PATH);
    std::fprintf(stderr, "%s: %08lx at %s+%lx, address %08lx\n", scenario, error->ExceptionRecord->ExceptionCode,
                 name, pc - reinterpret_cast<DWORD>(owner), error->ExceptionRecord->ExceptionInformation[1]);
    return EXCEPTION_EXECUTE_HANDLER;
}
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", scenario, __LINE__, #x); std::exit(1); } } while (0)

template<class F> F Get(HMODULE dll, const char* name)
{
    auto proc = GetProcAddress(dll, name);
    if (!proc) {
        std::fprintf(stderr, "%s: missing %s\n", scenario, name);
        std::exit(2);
    }
    return reinterpret_cast<F>(proc);
}

template<class F> F Slot(void* object, unsigned index)
{
    return reinterpret_cast<F>((*static_cast<void***>(object))[index]);
}

template<class T> T& At(unsigned char* object, unsigned offset)
{
    return *reinterpret_cast<T*>(object + offset);
}

// Only the measurement fields are needed. Feed the plugin's decoded metrics to the
// retail OSDFont ABI without uploading a texture or giving the layer ownership.
struct Metrics {
    unsigned char prefix[0x20]{};
    float height{};
    std::array<char, 256> widths{};
};

struct Result {
    Metrics metrics;
    int width, height;
    std::vector<unsigned char> pixels;
    std::vector<float> measurements, colors;
    std::vector<std::string> lines;
    std::string console;
    std::vector<unsigned> graph;
    std::array<float, 64> periods;
    std::array<unsigned, 64> samples;
    std::string sampleName;
};

void Font(HMODULE dll, Result& result)
{
    alignas(8) unsigned char plugin[0x24]{};
    Get<void*(__thiscall*)(void*, int)>(dll, "??0OSDFont8a@Jet@@QAE@XZ")(plugin, 1);
    CHECK(VtableOwner(At<void*>(plugin, 0), dll) && VtableOwner(At<void*>(plugin, 0x1c), dll));
    auto bitmap = Slot<const Bitmap*(__cdecl*)(void*)>(plugin, 1);
    CHECK(!bitmap(plugin));
    CHECK(Slot<bool(__thiscall*)(void*)>(plugin, 0)(plugin));
    const Bitmap* image = bitmap(plugin);
    CHECK(image && image->GetFormat() == Bitmap::ARGB && image->GetPtr());
    result.width = image->width;
    result.height = image->height;
    CHECK(image->GetNumBytes() && image->GetNumBytes() == image->GetPitch() * image->height);
    result.pixels.assign(image->GetPtr(), image->GetPtr() + image->GetNumBytes());
    auto& font = result.metrics;
    Slot<void(__cdecl*)(void*, float&, char*)>(plugin, 2)(plugin, font.height, font.widths.data());
    CHECK(font.height > 0);
    Get<void(__thiscall*)(void*)>(dll, "??_DOSDFont8a@Jet@@QAEXXZ")(plugin);

    auto width = Get<float(__cdecl*)(void*, const char*, unsigned)>(dll, "?GetWidth@OSDFont@Jet@@QBAMPBDI@Z");
    for (auto text : {"", "Wi\tj", "wide line\nX", "a\nlonger", "abc\t\tZ", "a\0ignored"})
        for (unsigned count : {0u, 1u, 3u, 5u, ~0u})
            result.measurements.push_back(width(&font, text, count));
    result.measurements.push_back(width(&font, nullptr, 3));
    if (dll == GetModuleHandleA("InterfaceSystem_7c.dll")) {
        // Stock sign-extends the index and reads before the object for these bytes.
        auto copy = font;
        copy.widths[0x80] = 5;
        copy.widths[0xdb] = 9;
        CHECK(width(&copy, "\x80\xdb", 2) == 14);
    }
}

void RecordColor(Result& out, const Color& c)
{
    out.colors.insert(out.colors.end(), {c.r, c.g, c.b, c.a});
}

void Base(HMODULE dll, unsigned char* base, Result& out)
{
    auto color = Get<const Color&(__cdecl*)(void*)>(dll, "?GetColor@OSD@Jet@@QBAABVColor@2@XZ");
    auto width = Get<float(__cdecl*)(void*, const char*)>(dll, "?GetWidth@OSD@Jet@@IBAMPBD@Z");
    auto height = Get<float(__cdecl*)(void*)>(dll, "?GetHeight@OSD@Jet@@QBAMXZ");
    auto font = Get<void*(__thiscall*)(void*)>(dll, "?GetFont@OSD@Jet@@QAEPBVOSDFont@2@XZ");
    RecordColor(out, color(base));
    Get<void(__cdecl*)(void*, const Color&)>(dll, "?SetColor@OSD@Jet@@QAAXABVColor@2@@Z")(base, {.2f,.4f,.6f,.8f});
    RecordColor(out, color(base));
    Get<void(__cdecl*)(void*, float, float, float)>(dll, "?SetColor@OSD@Jet@@QAAXMMM@Z")(base, .9f,.3f,.7f);
    RecordColor(out, color(base));
    Get<void(__cdecl*)(void*, float)>(dll, "?SetOpacity@OSD@Jet@@QAAXM@Z")(base, 1.25f);
    out.colors.push_back(Get<float(__cdecl*)(void*)>(dll, "?GetOpacity@OSD@Jet@@QBAMXZ")(base));
    Get<void(__cdecl*)(void*, const Point&)>(dll, "?SetPos@OSD@Jet@@QAAXABUPoint@2@@Z")(base, {-13, 27});
    const auto& pos = Get<const Point&(__cdecl*)(void*)>(dll, "?GetPos@OSD@Jet@@QBAABUPoint@2@XZ")(base);
    CHECK(pos.x == -13 && pos.y == 27 && !font(base));
    using Render = Point*(__cdecl*)(void*, Point*, const char*, unsigned, void*);
    auto render = Get<Render>(dll, "?RenderString@OSD@Jet@@IAA?AUPoint@2@PBDIPAV?$FastDynamicArray@UFontColor@Jet@@$0N@U?$Less@UFontColor@Jet@@U12@@2@@2@@Z");
    Point end{};
    CHECK(render(base, &end, "text", 4, nullptr) == &end && end.x == pos.x && end.y == pos.y);
    for (Metrics* metrics : {static_cast<Metrics*>(nullptr), &out.metrics}) {
        At<Metrics*>(base, 0x54) = metrics;
        CHECK(font(base) == metrics);
        out.measurements.push_back(height(base));
        out.measurements.push_back(width(base, "i\tW\nhello"));
    }
    At<Metrics*>(base, 0x54) = nullptr;
}

void Lines(HMODULE dll, unsigned char* line, unsigned char* console, Result& out)
{
    auto print = Get<void(__cdecl*)(void*, const char*, ...)>(dll, "?Print@OSDLine@Jet@@QAAXPBDZZ");
    auto render = Slot<void(__cdecl*)(void*)>(line, 6);
    const auto& text = At<String>(line, 0x58);
    for (auto s : {"plain", "<color:ff0080cc>red</color>", "<other> x </color>", "<color:aa00ff>open", "tail<"}) {
        print(line, "%s %04d%%", s, 37);
        out.lines.emplace_back(static_cast<const char*>(text));
        render(line);
        out.lines.emplace_back(static_cast<const char*>(text));
    }
    Get<void(__cdecl*)(void*, const Size&)>(dll, "?Init@OSDConsole@Jet@@QAAXABUSize@2@@Z")(console, {11, 3});
    auto& ring = At<Console>(console, 0x58);
    CHECK(ring.width == 11 && ring.height == 3 && ring.buffer);
    ring.Print("first\nsecond\n<color:01ab23>third</color>\nfourth");
    auto& background = At<Color>(console, 0x74);
    Get<void(__cdecl*)(void*, const Color&)>(dll, "?SetBackgroundColor@OSDConsole@Jet@@QAAXABVColor@2@@Z")(console, {.4f,.1f,.3f,.2f});
    RecordColor(out, background);
    Get<void(__cdecl*)(void*, float, float, float)>(dll, "?SetBackgroundColor@OSDConsole@Jet@@QAAXMMM@Z")(console, .2f,.5f,.8f);
    Get<void(__cdecl*)(void*, float)>(dll, "?SetBackgroundOpacity@OSDConsole@Jet@@QAAXM@Z")(console, -.25f);
    Slot<void(__cdecl*)(void*)>(console, 6)(console);
    RecordColor(out, background);
    out.console.assign(reinterpret_cast<char*>(ring.buffer), ring.width * ring.height);
}

void Graph(HMODULE dll, unsigned char* profile, Profile::Info& info, Result& out)
{
    using Getter = unsigned(__cdecl*)(void*);
    using Setter = void(__cdecl*)(void*, unsigned);
    auto graph = Get<Getter>(dll, "?GetGraph@OSDProfile@Jet@@QBAIXZ");
    auto width = Get<Getter>(dll, "?GetTracePointGraphWidth@OSDProfile@Jet@@QBAIXZ");
    auto frames = Get<Getter>(dll, "?GetTracePointNumFrames@OSDProfile@Jet@@QBAIXZ");
    auto record = [&] {
        out.graph.insert(out.graph.end(), {graph(profile), width(profile), frames(profile),
            At<unsigned>(profile, 0x198), profile[0x1a4]});
    };
    record();
    Get<Setter>(dll, "?SetGraph@OSDProfile@Jet@@QAAXI@Z")(profile, 1);
    Get<Setter>(dll, "?SetTracePointGraphWidth@OSDProfile@Jet@@QAAXI@Z")(profile, 513);
    Get<Setter>(dll, "?SetTracePointNumFrames@OSDProfile@Jet@@QAAXI@Z")(profile, 11);
    Get<void(__cdecl*)(void*, const Point&)>(dll, "?SetPos@OSD@Jet@@QAAXABUPoint@2@@Z")(profile, {12, 9});
    auto update = Slot<void(__cdecl*)(void*, float)>(profile, 7);
    info.time = 123;
    update(profile, Profile::GetDisplayPeriod());
    record();
    update(profile, 0.125f);
    CHECK(info.unknown1c && info.time == 0);
    record();
    auto observer = profile + 0x58;
    auto mouse = Slot<InputEvent::Propagation(__cdecl*)(void*, const MouseEvent&)>(observer, 4);
    At<Metrics*>(profile, 0x54) = &out.metrics;
    auto click = [&](unsigned header, int x, int y) {
        CHECK(mouse(observer, {header, 0, x, y}) == InputEvent::PROPAGATE);
        record();
    };
    constexpr unsigned modified = (MouseEvent::MOUSE_CLICK << 16) | 3;
    click(modified - 1, 182, 9);
    click((MouseEvent::MOUSE_DOWN << 16) | 3, 182, 9);
    click(modified, 182, 8);
    click(modified, 310, 9);
    click(modified, 182, 9);
    click(modified, 309, 9);
    click(modified, 181, 9);
    update(profile, .125f);
    record();
    click(modified, 12, 9);
    At<Metrics*>(profile, 0x54) = nullptr;
    for (unsigned i = 0; i < 66; ++i) {
        info.time = 1000 + i;
        update(profile, i % 2 ? .125f : .25f);
    }
    record();
    auto extra = reinterpret_cast<unsigned char*>(info.unknown1c);
    out.sampleName = At<const char*>(extra, 0);
    std::memcpy(out.samples.data(), extra + 4, sizeof out.samples);
    std::memcpy(out.periods.data(), profile + 0x90, sizeof out.periods);
}

Result Run(const char* path, Profile::Info& info)
{
    scenario = path;
    HMODULE dll = LoadLibraryA(path);
    if (!dll) {
        std::fprintf(stderr, "Cannot load %s: %lu\n", path, GetLastError());
        std::exit(2);
    }
    Result out{};
    Font(dll, out);
    auto system = Get<ReferenceCount**>(dll, "?osdSys@OSD@Jet@@0PAVOSDSystem@2@A");
    CHECK(!*system);
    const PString name("OSD test layer");
    CHECK(name.node);
    int refs = name.node->refs;
    alignas(8) unsigned char base[0x58]{}, line[0x5c]{}, console[0x84]{}, profile[0x1a8]{};
    using Ctor = void*(__thiscall*)(void*, void*, const PString&, int);
    Get<Ctor>(dll, "??0OSD@Jet@@QAE@PAVLayerGroup@1@ABVPString@1@H@Z")(base, nullptr, name, 5);
    Get<Ctor>(dll, "??0OSDLine@Jet@@QAE@PAVLayerGroup@1@ABVPString@1@H@Z")(line, nullptr, name, 3);
    Get<Ctor>(dll, "??0OSDConsole@Jet@@QAE@PAVLayerGroup@1@ABVPString@1@H@Z")(console, nullptr, name, 7);
    Get<Ctor>(dll, "??0OSDProfile@Jet@@QAE@PAVLayerGroup@1@ABVPString@1@H@Z")(profile, nullptr, name, 0);
    CHECK(*system && (*system)->GetReferenceCount() == 4 && name.node->refs == refs + 4);
    Base(dll, base, out);
    Lines(dll, line, console, out);
    Graph(dll, profile, info, out);
    for (auto object : {profile, console, line, base}) {
        CHECK(VtableOwner(At<void*>(object, 0), dll));
        Slot<void*(__thiscall*)(void*, unsigned)>(object, 0)(object, 0);
    }
    CHECK(!info.unknown1c && !*system && name.node->refs == refs);
    FreeLibrary(dll);
    return out;
}
} // namespace

int main()
{
    SetUnhandledExceptionFilter(Crash);
    UiRenderFixture fixture;
    static Jet::Profile::Info info{"OSD deterministic profile sample", __FILE__, 0, 0, -1, 1};
    Jet::Profile::Enable(1);
    { Jet::Profile sample(&info); }
    Jet::Profile::Disable();
    Jet::Profile::Reset();
    const auto retail = Run(".\\InterfaceSystem_7c_orig.dll", info);
    const auto local = Run(".\\InterfaceSystem_7c.dll", info);
    CHECK(retail.width == local.width && retail.height == local.height && retail.pixels == local.pixels);
    CHECK(retail.metrics.height == local.metrics.height && retail.metrics.widths == local.metrics.widths);
    CHECK(retail.measurements == local.measurements);
    CHECK(retail.colors == local.colors && retail.console == local.console);
    CHECK(retail.lines == local.lines);
    CHECK(retail.graph == local.graph && retail.periods == local.periods);
    CHECK(retail.sampleName == local.sampleName && retail.samples == local.samples);
    std::printf("OSD: %dx%d bitmap, %zu measurements, lines, console and profile passed\n",
                local.width, local.height, local.measurements.size());
}
