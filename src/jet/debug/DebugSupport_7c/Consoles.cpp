#include "Consoles.h"
#include "../../ui/InterfaceSystem_7c/OSDLines.h"
#include <jet/Geometry.h>
#include <jet/Render3DCoreScene.h>
#include <jet/Texture.h>

#include "../../core/KernelStandard_7c/Crt80.h"
#include "../../core/KernelStandard_7c/X87.h"

namespace Jet {
namespace {

// The completed frame at Display +0x298, not the frame being built at +0x2c4.
struct FrameStats {
    unsigned staticPolys, dynamicPolys, mixedPolys;
    unsigned maxPolys, minPolys, under100, under500;
    unsigned staticDraws, dynamicDraws, mixedDraws;
    float time;
};
static_assert(sizeof(FrameStats) == 0x2c);

struct TextureLoads {
    unsigned loads, subloads, frameSubloads;
    unsigned loadBytes, subloadBytes, frameSubloadSize;
};
static_assert(sizeof(TextureLoads) == 0x18);

void Format(char* buffer, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    Crt80::vsprintf(buffer, format, args);
    va_end(args);
}

// Portal constructors pass opacity through an x87 load/store before entering the base.
float PortalOpacity(float value)
{
    float result;
    X87Copy(result, value);
    return result;
}

// Retail divides even for empty counters. Preserve the x87 result for the VC80 formatter.
double Percent(unsigned count, unsigned total)
{
#if defined(_M_IX86)
    const __int64 part = count, whole = total;
    const float hundred = 100.0f;
    double result;
    __asm {
        fild part
        fmul hundred
        fild whole
        fdivp st(1), st
        fstp result
    }
    return result;
#else
    return count * 100.0 / total;
#endif
}

struct RenderRates {
    float seconds, fps;
    unsigned polysPerSecond, polys, frames;

    void Advance(float dt)
    {
        seconds += dt;
        ++frames;
        if (!(seconds >= 1.0f)) return;

        // The two products share an unrounded reciprocal. Only the integer conversion truncates.
#if defined(_M_IX86)
        const float elapsed = seconds;
        const __int64 triangles = polys, count = frames;
        unsigned short saved, truncate;
        __int64 rate;
        float frequency;
        __asm {
            fld1
            fdiv elapsed
            fild triangles
            fmul st, st(1)
            fnstcw saved
            mov ax, saved
            or ax, 0c00h
            mov truncate, ax
            fldcw truncate
            fistp rate
            fldcw saved
            fild count
            fmulp st(1), st
            fstp frequency
        }
        polysPerSecond = static_cast<unsigned>(rate);
        fps = frequency;
#else
        const double inverse = 1.0 / seconds;
        polysPerSecond = static_cast<unsigned>(polys * inverse);
        fps = static_cast<float>(frames * inverse);
#endif
        seconds = 0;
        frames = polys = 0;
    }
};

} // namespace

RenderStatsConsole::RenderStatsConsole(RenderKernel* kernel, const Point& pos, const Size& size,
                                       bool detailed, float opacity)
    : kernel(kernel), console(new OSDConsole(PString("RenderConsole"), 100000)), detailed(detailed)
{
    InitOverlay(pos, size, opacity);
}

RenderStatsConsole::RenderStatsConsole(LayerGroup* group, RenderKernel* kernel, const Point& pos,
                                       const Size& size, bool detailed, float opacity)
    : kernel(kernel), console(new OSDConsole(group, PString("RenderConsole"), 100000)), detailed(detailed)
{
    InitOverlay(pos, size, opacity);
}

void RenderStatsConsole::InitOverlay(const Point& pos, const Size& size, float opacity)
{
    console->OSD::Init(PString("font8a.font"));
    console->Init(size);
    console->SetPos(pos);
    console->SetOpacity(opacity);
    console->SetVisible(visible);
    buffer = static_cast<char*>(Alloc::New(0x800));
}

// The exported copies are shallow, including the two owning pointers (0x1230, 0x1260).
RenderStatsConsole::RenderStatsConsole(const RenderStatsConsole&) = default;
RenderStatsConsole& RenderStatsConsole::operator=(const RenderStatsConsole&) = default;

RenderStatsConsole::~RenderStatsConsole()
{
    delete console;
    console = nullptr;
    if (buffer) Alloc::Delete(buffer);
    buffer = nullptr;
}

void __cdecl RenderStatsConsole::Init(const FontInstance& font) { console->Init(font); }
bool __cdecl RenderStatsConsole::IsVisible() const { return visible; }

void __cdecl RenderStatsConsole::SetVisible(bool value)
{
    visible = value;
    console->SetVisible(value);
}

String RenderStatsConsole::FormatNumber(unsigned value)
{
    String result, group;
    do {
        group.Setf(value < 1000 ? "%d" : ",%03d", value % 1000);
        result.Ins(group, 0);
        value /= 1000;
    } while (value);
    return result;
}

void __cdecl RenderStatsConsole::DisplayStats(float dt)
{
    if (!console || !visible) return;
    console->Clear();
    static RenderRates rates{};
    rates.Advance(dt);

    const Display* display = kernel->GetDisplay();
    const auto& frame = *reinterpret_cast<const FrameStats*>(reinterpret_cast<const char*>(display) + 0x298);
    const auto* loads = reinterpret_cast<const TextureLoads*>(&DisplayTexture::GetTextureStats());
    const auto& total = loads[0];
    const auto& last = loads[1];
    const unsigned draws = frame.staticDraws + frame.dynamicDraws + frame.mixedDraws;
    const unsigned over500 = draws - frame.under500 - frame.under100;
    const TextureManager* textures = kernel->GetTextureManager();
    const unsigned activeKB = textures->GetActiveTextureMemory() >> 10;
    const unsigned totalKB = textures->GetTotalTextureMemory();
    const unsigned loadKB = last.loadBytes >> 10, subloadKB = last.subloadBytes >> 10;
    const unsigned polys = frame.staticPolys + frame.dynamicPolys;
    using Text = const char*;
    if (detailed) {
        const unsigned allLoadKB = total.loadBytes >> 10, allSubloadKB = total.subloadBytes >> 10;
        Format(buffer,
               "Frame time %7.3f frames %u  fps %7.1f)\n"
               "polys per second %7.3f Million\n"
               "num polys  %8u (static)   %8u (dynamic)   %8u (mixed) => %9u\n"
               "num Draws  %8u (static)   %8u (dynamic)   %8u (mixed) => %9u\n"
               "polys/draw  min: %6u    max: %6u\n"
               "polys/draw <100: %6u   <500: %6u   >500: %6u\n"
               "Textures: %s KB (active) .. %s KB (total)\n"
               "TexLoads last:  Load: %d %s KB .. Subload: %d %s KB .. Total %d %s KB\n"
               "TexLoads total: Load: %d %s KB .. Subload: %d %s KB .. Total %d %s KB\n"
               "FrameSubload:   %d %s KB .. total %d %s KB\n",
               frame.time, display->GetCurrentFrame(), rates.fps, static_cast<double>(rates.polysPerSecond) * 1.0e-6f,
               frame.staticPolys, frame.dynamicPolys, frame.mixedPolys, polys + frame.mixedPolys,
               frame.staticDraws, frame.dynamicDraws, frame.mixedDraws, draws, frame.minPolys, frame.maxPolys,
               frame.under100, frame.under500, over500, Text(FormatNumber(activeKB)), Text(FormatNumber(totalKB)),
               last.loads, Text(FormatNumber(loadKB)), last.subloads, Text(FormatNumber(subloadKB)),
               last.loads + last.subloads, Text(FormatNumber(loadKB + subloadKB)),
               total.loads, Text(FormatNumber(allLoadKB)), total.subloads, Text(FormatNumber(allSubloadKB)),
               total.loads + total.subloads, Text(FormatNumber(allLoadKB + allSubloadKB)),
               last.frameSubloads, Text(FormatNumber(last.frameSubloadSize)),
               total.frameSubloads, Text(FormatNumber(total.frameSubloadSize)));
    } else {
        Format(buffer,
               "Frames per second: %7.1f\n"
               "Polygons per second: %s \n"
               "Polygons: %s (static) + %s (dynamic) = %s\n"
               "Draws: %s (static) + %s (dynamic) = %s\n"
               "  <100: %s  <500: %s  >500: %s\n"
               "Textures: %s kbytes (active) .. %s kbytes (total)\n"
               "TexLoads: %s kbytes (Load) .. %s kbytes (SubLoad) .. %s kbytes (total)\n",
               rates.fps, Text(FormatNumber(rates.polysPerSecond)), Text(FormatNumber(frame.staticPolys)),
               Text(FormatNumber(frame.dynamicPolys)), Text(FormatNumber(polys)), Text(FormatNumber(frame.staticDraws)),
               Text(FormatNumber(frame.dynamicDraws)), Text(FormatNumber(draws)), Text(FormatNumber(frame.under100)),
               Text(FormatNumber(frame.under500)), Text(FormatNumber(over500)), Text(FormatNumber(activeKB)),
               Text(FormatNumber(totalKB)), Text(FormatNumber(loadKB)), Text(FormatNumber(subloadKB)),
               Text(FormatNumber(loadKB + subloadKB)));
    }
    rates.polys += polys;
    console->Print(buffer);

    const auto stats = display->GetVertexBufferManager()->GetBufferStats();
    const auto& v = stats.v;
    if (detailed) {
        constexpr double mb = 1.0 / (1 << 20);
        Format(buffer,
               "BufferStats:\n"
               "d/l lastFrame  static: %6u (%7.3f MB)   dynamic: %6u (%7.3f MB)\n"
               "d/l total           static: %6u (%7.3f MB)   dynamic: %6u (%7.3f MB)\n"
               "bytes  min: %5u    max: %8u\n"
               "dynSwaps  last %3u  total %5u\n"
               "waits     static: %5u     dynamic: %5u\n"
               "bufferMoves %u\n"
               "Static memory used %8u bytes (%uMB)",
               v[14], v[16] * mb, v[13], v[15] * mb, v[1], v[3] * mb, v[0], v[2] * mb,
               v[4], v[5], v[17], v[11], v[9], v[10], v[8], v[12], v[12] >> 20);
    } else {
        Format(buffer, "Static memory used %s bytes (%uMB)", Text(FormatNumber(v[12])), v[12] >> 20);
    }
    console->Print(buffer);
}

PortalListConsole::PortalListConsole(RenderKernel* kernel, const Point& pos, const Size& size, float opacity)
    : RenderStatsConsole(kernel, pos, size, true, PortalOpacity(opacity))
{
    console->SetName(PString("PortalListConsole"));
}

PortalListConsole::PortalListConsole(LayerGroup* group, RenderKernel* kernel, const Point& pos,
                                     const Size& size, float opacity)
    : RenderStatsConsole(group, kernel, pos, size, true, PortalOpacity(opacity))
{
    console->SetName(PString("PortalListConsole"));
}

PortalListConsole::PortalListConsole(const PortalListConsole&) = default;
PortalListConsole& PortalListConsole::operator=(const PortalListConsole&) = default;
PortalListConsole::~PortalListConsole() = default;

void __cdecl PortalListConsole::DisplayStats(float)
{
    if (!console || !visible) return;
    console->Clear();
    console->Printf("PortalListConsole was compiled\nwith JET_DEBUG_PORTALS disabled\n");
}

PortalStatsConsole::PortalStatsConsole(RenderKernel* kernel, const Point& pos, const Size& size,
                                       bool detailed, float opacity)
    : RenderStatsConsole(kernel, pos, size, detailed, PortalOpacity(opacity))
{
    console->SetName(PString("PortalStatsConsole"));
}

PortalStatsConsole::PortalStatsConsole(LayerGroup* group, RenderKernel* kernel, const Point& pos,
                                       const Size& size, bool detailed, float opacity)
    : RenderStatsConsole(group, kernel, pos, size, detailed, PortalOpacity(opacity))
{
    console->SetName(PString("PortalStatsConsole"));
}

PortalStatsConsole::PortalStatsConsole(const PortalStatsConsole&) = default;
PortalStatsConsole& PortalStatsConsole::operator=(const PortalStatsConsole&) = default;
PortalStatsConsole::~PortalStatsConsole() = default;

void __cdecl PortalStatsConsole::DisplayStats(float)
{
    if (!console || !visible) return;
    console->Clear();
    const unsigned* s = Cell::GetStats();
    const unsigned tested = s[13] - s[15], culled = tested - s[14];
    const unsigned passed = s[16] - s[17];
    Format(buffer,
           "Objects:             %u\n"
           "   Tested:           %u (%.1f%%) (%u dups)\n"
           "   Occluded:         %u (%.1f%%)\n"
           "   Culled:           %u (%.1f%%)\n"
           "   Rendered:         %u (%.1f%%)\n"
           "   Frustum Tested:   %u\n"
           "   Frustum Passed:   %u (%.1f%%)\n"
           "   Frustum Failed:   %u (%.1f%%)\n"
           "Portals:             %u\n"
           "   Traversed:        %u\n"
           "Cells:               %u\n"
           "   Voxels:           %u\n"
           "      Traversed:     %u (%.1f%%)\n"
           "      Skipped:       %u\n"
           "      Visible:       %u\n"
           "      Visible(P):    %u\n"
           "      Hidden:        %u\n"
           "      Split:         %u\n"
           "      Updated State: %u\n"
           "Frustum Tests:       %u\n"
           "   Skipped:          %u\n",
           s[0], tested, Percent(tested, s[0]), s[15], s[18], Percent(s[18], tested),
           culled, Percent(culled, tested), s[14], Percent(s[14], tested), s[16],
           passed, Percent(passed, s[16]), s[17], Percent(s[17], s[16]),
           Portal::GetTotal(), Portal::GetTraversed(), s[1], s[2], s[4], Percent(s[4], s[2]),
           s[8], s[6], s[7], s[4] - s[6] - s[7], s[9], s[10], s[11], s[12]);
    console->Print(buffer);
    Cell::Reset();
    Portal::Reset();
}

} // namespace Jet
