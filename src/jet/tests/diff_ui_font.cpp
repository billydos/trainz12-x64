// Win32 61388: diff_ui_font [--standalone | --orig-prefix], run from the isolated DLL directory.
// --orig-prefix is a separate, timeout-only retail probe: a short count can stall the retail wrapper.
#define NOMINMAX
#include <windows.h>
#include "LocalVtable.h"
#include <jet/Bitmap.h>
#include <jet/KernelStandard.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
using Jet::Bitmap;
using Jet::Point;
using Jet::Rect;
using Jet::ReferenceCount;
static_assert(sizeof(void*) == 4);
constexpr char originalName[] = "InterfaceResources_7c_orig.dll";
constexpr char rebuiltName[] = "InterfaceResources_7c.dll";
constexpr char cyrillic[] = "\xcf\xf0\xe8\xe2\xe5\xf2";  // CP1251, not UTF-8
const char* scenario;

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "%s:%d: %s\n", scenario, __LINE__, #expr); std::exit(1); } } while (0)

HMODULE Load(const char* name)
{
    char path[MAX_PATH];
    const DWORD n = GetFullPathNameA(name, MAX_PATH, path, nullptr);
    CHECK(n && n < MAX_PATH);
    HMODULE dll = LoadLibraryA(path);
    if (!dll) {
        std::fprintf(stderr, "LoadLibrary %s: %lu\n", path, GetLastError());
        std::exit(2);
    }
    return dll;
}

template<class F> F Get(HMODULE dll, const char* name)
{
    auto address = GetProcAddress(dll, name);
    if (!address) {
        std::fprintf(stderr, "missing export: %s\n", name);
        std::exit(2);
    }
    return reinterpret_cast<F>(address);
}

template<class T> struct Guarded {
    unsigned before[4];
    T value{};
    unsigned after[4];
    Guarded() { std::memset(before, 0xa5, sizeof before); std::memset(after, 0x5a, sizeof after); }
    ~Guarded() {
        for (auto v : before) CHECK(v == 0xa5a5a5a5);
        for (auto v : after) CHECK(v == 0x5a5a5a5a);
    }
};

// Keep only the retail bytes, never addresses, handles or uninitialized padding.
struct Trace {
    HMODULE original, dll;
    std::vector<unsigned char> bytes;
    size_t cursor = 0;

    void record(const char* label, const void* p, size_t count) {
        if (!original) return;
        auto data = static_cast<const unsigned char*>(p);
        if (dll == original) {
            bytes.insert(bytes.end(), data, data + count);
            return;
        }
        CHECK(cursor + count <= bytes.size());
        if (std::memcmp(bytes.data() + cursor, data, count)) {
            size_t i = 0;
            while (data[i] == bytes[cursor + i]) ++i;
            std::fprintf(stderr, "%s: %s byte %zu: retail %02x, rebuilt %02x\n",
                         scenario, label, i, bytes[cursor + i], data[i]);
            std::exit(1);
        }
        cursor += count;
    }
    void metric(const char* label, int value) { record(label, &value, sizeof value); }
    void image(const char* label, const Bitmap& bitmap) {
        CHECK(bitmap.width > 0 && bitmap.height > 0 && bitmap.GetFormat() == Bitmap::ARGB);
        CHECK(bitmap.GetPitch() == bitmap.width * 4u && bitmap.GetPtr());
        metric(label, bitmap.width);
        metric(label, bitmap.height);
        record(label, bitmap.GetPtr(), bitmap.GetPitch() * bitmap.height);
    }
};

struct Font {
    void** table;
    void* fx;
    unsigned flags;
    int x, y;
    Bitmap* cache;
    void* pages[129];
    int height;
};
static_assert(sizeof(Font) == 0x220);

template<class R, class... A> using Method = R(__thiscall*)(void*, A...);
template<class R, class... A> using Cdecl = R(__cdecl*)(void*, A...);

template<class F> F Slot(void* object, unsigned slot)
{
    return reinterpret_cast<F>((*static_cast<void***>(object))[slot]);
}

void CheckTable(Trace& t, void* object, const char* name, unsigned count)
{
    auto table = *static_cast<void***>(object);
    CHECK(table == Get<void**>(t.dll, name) && VtableOwner(table, t.dll));
    auto retail = t.original ? Get<void**>(t.original, name) : nullptr;
    for (unsigned i = 0; i < count; ++i) {
        CHECK(VtableOwner(table[i], t.dll));
        if (retail && t.dll != t.original && MatchSlotExport(t.dll, table[i], t.original, retail[i]) == SlotExport::Different) {
            std::fprintf(stderr, "%s: %s slot %u differs\n", scenario, name, i);
            std::exit(1);
        }
    }
}

// The grid uses RGB marker runs on each cell's top edge; DR uses separators on a single strip.
int GlyphWidth(int ch) { return 3 + ch % 4; }
template<bool strip> void LoadBitmap(HMODULE dll, void* fx)
{
    constexpr int gridW = 16 * 8, gridH = 16 * 10;
    constexpr int stripW = 1 + 64 * (4 + 5 + 6 + 7);
    constexpr int w = strip ? stripW : gridW, h = strip ? 9 : gridH;
    Guarded<unsigned[w * h]> pixels;
    constexpr unsigned marker = 0xffff00ff;
    int start = 0;
    for (int ch = 0; ch < 256; ++ch) {
        const int x = strip ? start : (ch % 16) * 8;
        const int y = strip ? 0 : (ch / 16) * 10;
        auto cell = pixels.value + y * w + x;
        const int width = GlyphWidth(ch);
        std::fill_n(cell, strip ? 1 : width, marker);
        if (ch != ' ') {
            for (int row = 2; row < 8; ++row)
                for (int col = 1; col <= width; ++col)
                    if ((row + col + ch) % 3) cell[row * w + col] = 0xff70b000u + ch;
        }
        start += width + 1;
    }
    if (strip) pixels.value[start] = marker;
    else pixels.value[w + 8] = marker;  // right edge of first cell at y = 1
    Bitmap sheet({w, h}, Bitmap::ARGB, reinterpret_cast<unsigned char*>(pixels.value));
    auto load = Get<Method<bool, Bitmap*>>(dll, strip ? "?LoadDR@FontFxBitmap@Jet@@QAE_NAAVBitmap@2@@Z"
                                                     : "?Load@FontFxBitmap@Jet@@QAE_NAAVBitmap@2@@Z");
    CHECK(load(fx, &sheet));
}

void Glyphs(Trace& t, void* fx, bool tt)
{
    auto abc = Slot<Method<bool, ABC*, unsigned>>(fx, 7);
    auto position = Slot<Method<bool, Point*, unsigned>>(fx, 5);
    auto cache = Slot<Method<Bitmap*>>(fx, 4)(fx);
    CHECK((cache == nullptr) == tt);
    const int height = Slot<Method<int>>(fx, 3)(fx);
    CHECK(height > 0);
    t.metric("height", height);
    if (!tt) {
        CHECK(height == 9 && cache->height == 256 * height);
        for (unsigned ch = 0; ch < 256; ++ch) {
            ABC a{-1, 0, -1};
            Point p{-1, -1};
            CHECK(abc(fx, &a, ch) && a.abcA == 0 && a.abcB == GlyphWidth(ch) && a.abcC == 0);
            CHECK(position(fx, &p, ch) && p.x == 0 && p.y == ch * height);
        }
        ABC a{1, 2, 3};
        Point p{4, 5};
        CHECK(!abc(fx, &a, 256) && a.abcA == 1 && a.abcB == 2 && a.abcC == 3);
        CHECK(!position(fx, &p, 256) && p.x == 4 && p.y == 5);
        t.image("bitmap atlas", *cache);
        return;
    }

    const int maxWidth = Slot<Method<int>>(fx, 6)(fx);
    CHECK(maxWidth > 0);
    t.metric("maximum glyph width", maxWidth);
    Bitmap scratch({maxWidth + 4, height + 4}, Bitmap::ARGB, nullptr);
    scratch.Clear(0);
    auto begin = Slot<Method<bool>>(fx, 10);
    auto end = Slot<Method<void>>(fx, 11);
    auto render = Slot<Method<bool, ABC*, Bitmap*, Point, unsigned>>(fx, 8);
    auto raw = Slot<Method<bool, ABC*, const Bitmap**, Point*, unsigned>>(fx, 9);
    CHECK(begin(fx) && begin(fx));
    for (unsigned ch : {65u, 106u, 0xcfu, 0xffu}) {
        ABC a{};
        const bool ok = abc(fx, &a, ch);
        t.metric("GetABC", ok);
        CHECK(ok || ch >= 128);
        if (!ok) continue;
        t.record("TT ABC", &a, sizeof a);
        Point p{-1, -1};
        const Bitmap* bitmap = nullptr;
        CHECK(raw(fx, &a, &bitmap, &p, ch) && bitmap && !p.x && !p.y);
        CHECK(bitmap->height == height && bitmap->width == maxWidth);
        t.image("raw TT glyph", *bitmap);
        CHECK(render(fx, &a, &scratch, {2, 1}, ch));
        t.image("TT CacheChar", scratch);
    }
    end(fx);
    end(fx);
}

using Height = Method<int, int, const char*, int, int>;
void Measure(Trace& t, Font* f)
{
    auto width = Slot<Cdecl<int, const char*>>(f, 20);
    auto widthN = Slot<Cdecl<int, const char*, int>>(f, 19);
    auto advance = Slot<Cdecl<int, unsigned>>(f, 21);
    auto height = Get<Cdecl<int, const char*>>(t.dll, "?GetH@Font@Jet@@QBAHPBD@Z");
    auto heightN = Get<Cdecl<int, const char*, int>>(t.dll, "?GetH@Font@Jet@@QBAHPBDH@Z");
    auto wh = Slot<Cdecl<void, int, const char*, int, int*, int*>>(f, 13);
    auto plainWH = Slot<Cdecl<void, const char*, int, int*, int*>>(f, 14);
    CHECK(width(f, nullptr) == 0 && height(f, nullptr) == 0);
    CHECK(widthN(f, "AB", 1) == advance(f, 'A') && advance(f, 'A') > 0);
    CHECK(heightN(f, "A\nB", 2) == f->height && height(f, "A\nB") == 2 * f->height);
    for (const char* text : {"", "A", "AB", "A\nBC\n", "A\\nBC", " x x  ", cyrillic}) {
        int n = static_cast<int>(std::strlen(text));
        int w = -1, h = -1, pw = -1, ph = -1;
        plainWH(f, text, n, &pw, &ph);
        wh(f, 0, text, n, &w, &h);
        CHECK(w == pw && h == ph && w == width(f, text) && w == widthN(f, text, n));
        CHECK(height(f, text) == heightN(f, text, n));
        t.metric("GetW", w);
        t.metric("GetH", height(f, text));
        t.metric("GetWH height", h);
        wh(f, 1, text, n, &w, &h);
        t.metric("GetWH escaped width", w);
        t.metric("GetWH escaped height", h);
    }
    int w = -1, h = -1;
    wh(f, 1, "A\\nBC", 4, &w, &h);
    CHECK(h == 2 * f->height && w == (std::max)(width(f, "A"), width(f, "BC")));
    const Rect box{7, 9, 97, 52};
    for (int just : {1, 2, 3}) {
        t.metric("GetW justified", Slot<Cdecl<int, const Rect*, int, const char*>>(f, 18)(f, &box, just, "ABC"));
        t.metric("GetW justified prefix", Slot<Cdecl<int, const Rect*, int, const char*, int>>(f, 17)(f, &box, just, "ABC", 2));
    }

    struct Line { int advance, visible; };
    auto calc = Get<Method<int, int, int, const char*, int, Line**, int*>>(t.dll,
        "?CalcWidths@Font@Jet@@IBEHHHPBDHPAPAULineWidth@12@PAH@Z");
    auto wrapped = Slot<Height>(f, 16);
    auto fit = Slot<Method<int, int, const char*, int, int*>>(f, 15);
    constexpr char words[] = "AA BB  CC DD EE\nFF GG HHHHHHHH";
    constexpr int n = sizeof words - 1;
    for (int limit : {24, 53, 200}) {
        Guarded<Line[2]> initial;
        Line* lines = initial.value;
        int count = 2;
        int maxWidth = calc(f, limit, 2, words, n, &lines, &count);
        CHECK(count >= 2 && count <= n && maxWidth > 0);
        CHECK((count <= 2) == (lines == initial.value));
        int actual = limit;
        CHECK(fit(f, 2, words, n, &actual) == count * f->height && actual == maxWidth);
        CHECK(wrapped(f, 2, words, n, limit) == count * f->height);
        t.metric("wrapped lines", count);
        t.record("line widths", lines, sizeof(Line) * count);
        if (lines != initial.value) Jet::Alloc::Delete(lines);
    }
}

void Print(Trace& t, Font* f)
{
    constexpr int width = 160, height = 96;
    constexpr unsigned background = 0xff112233;
    Guarded<unsigned[width * height]> pixels;
    Bitmap dest({width, height}, Bitmap::ARGB, reinterpret_cast<unsigned char*>(pixels.value));
    const Rect clip{7, 5, 144, 84}, box{3, 3, 100, 79};
    auto print = Slot<Cdecl<void, Bitmap*, const Rect*, const Rect*, const void*, int, int, const char*, int>>(f, 4);
    auto repeat = Slot<Cdecl<void, Bitmap*, const Rect*, const Rect*, const void*, int, unsigned, int>>(f, 10);
    auto verify = [&](const char* label) {
        unsigned changed = 0;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                if (pixels.value[y * width + x] == background) continue;
                CHECK(x >= clip.x && x < clip.x + clip.w && y >= clip.y && y < clip.y + clip.h);
                ++changed;
            }
        }
        CHECK(changed != 0);
        t.image(label, dest);
    };
    dest.Clear(background);
    repeat(f, &dest, &box, &clip, nullptr, 15, 'A', 5);
    verify("repeated glyph");
    dest.Clear(background);
    print(f, &dest, &box, &clip, nullptr, 3, 0, cyrillic, sizeof cyrillic - 1);
    verify("CP1251 Print");
    dest.Clear(background);
    constexpr char text[] = "AB CDE FG HIJKL\\nMW XY Z";
    print(f, &dest, &box, &clip, nullptr, 1, 3, text, sizeof text - 2);
    verify("wrapped escaped Print");

    // Feed the real extracted list to both glyph paths, including a clipped prefix.
    unsigned info = 0;
    Get<Method<void*>>(t.dll, "??0FontInformation@Jet@@QAE@XZ")(&info);
    auto extract = Get<Cdecl<void, Jet::String*>>(t.dll, "?ExtractTags@FontInformation@Jet@@QAAXAAVString@2@@Z");
    Jet::String tagged("<color:00ff0000>AA<color:8000ff00>BB</color>CC</color>DD");
    extract(&info, &tagged);
    CHECK(info && !std::strcmp(tagged, "AABBCCDD"));
    for (bool same : {false, true}) {
        auto draw = [&](const void* colors) {
            dest.Clear(background);
            if (same) repeat(f, &dest, &box, &clip, colors, 5, 'A', 8);
            else print(f, &dest, &box, &clip, colors, 5, 0, tagged, 8);
        };
        draw(nullptr);
        std::vector<unsigned> plain(pixels.value, pixels.value + width * height);
        draw(&info);
        CHECK(!std::equal(plain.begin(), plain.end(), pixels.value));
        verify(same ? "colored repeats" : "nested glyph colors");
    }
    Get<Method<void>>(t.dll, "??1FontInformation@Jet@@QAE@XZ")(&info);
}

enum Source { Arial, Mono, Grid, Strip };
void Run(Trace& t, Source source, bool prefixOnly)
{
    const bool tt = source == Arial || source == Mono;
    const bool heap = source == Mono || source == Strip;
    const unsigned size = tt ? 0x40 : 0x2c;
    Guarded<unsigned[0x40 / 4]> ttStorage;
    Guarded<unsigned[0x2c / 4]> bitmapStorage;
    auto fx = tt ? ttStorage.value : bitmapStorage.value;
    if (heap) {
        fx = static_cast<unsigned*>(Jet::Alloc::New(size));
        std::memset(fx, 0, size);
    }
    // The Fx constructors pop a hidden most-derived flag. ReferenceCount is a virtual base.
    auto ctor = Get<Method<void*, int>>(t.dll, tt ? "??0FontFxTT@Jet@@QAE@XZ" : "??0FontFxBitmap@Jet@@QAE@XZ");
    CHECK(ctor(fx, 1) == fx);
    CheckTable(t, fx, tt ? "??_7FontFxTT@Jet@@6BFontFx@1@@" : "??_7FontFxBitmap@Jet@@6BFontFx@1@@", 14);
    auto vb = reinterpret_cast<const int*>(fx[1]);
    CHECK(vb == Get<const int*>(t.dll, tt ? "??_8FontFxTT@Jet@@7B@" : "??_8FontFxBitmap@Jet@@7B@"));
    CHECK(vb[1] == (tt ? 0x34 : 0x20));
    auto ref = reinterpret_cast<ReferenceCount*>(reinterpret_cast<unsigned char*>(fx) + 4 + vb[1]);
    CheckTable(t, ref, tt ? "??_7FontFxTT@Jet@@6BPluginInstance@1@@" : "??_7FontFxBitmap@Jet@@6BPluginInstance@1@@", 2);
    CHECK(ref->GetReferenceCount() == 1 && !fx[2] && !fx[3]);
    auto initFx = Slot<Method<bool, const char*>>(fx, 0);
    if (tt) {
        CHECK(!initFx(fx, nullptr) && !initFx(fx, "Arial,0"));
        if (source == Arial) CHECK(initFx(fx, "  Arial, 13, e060d0a0, 1"));
        else {
            auto load = Get<Method<bool, const char*, int, unsigned long, int>>(t.dll,
                "?Load@FontFxTT@Jet@@QAE_NPBDHKW4Flags@Font@2@@Z");
            CHECK(load(fx, "Courier New", 11, 0x00d09040, 0));
        }
    } else {
        CHECK(initFx(fx, nullptr));
        if (source == Strip) LoadBitmap<true>(t.dll, fx);
        else LoadBitmap<false>(t.dll, fx);
    }
    if (!prefixOnly) Glyphs(t, fx, tt);

    Guarded<Font> object;
    Font* f = &object.value;
    std::memset(f, 0xa5, sizeof *f);
    CHECK(Get<Method<void*>>(t.dll, "??0Font@Jet@@QAE@XZ")(f) == f);
    CheckTable(t, f, "??_7Font@Jet@@6B@", 22);
    CHECK(!f->fx && !(f->flags & 1) && !f->height && !f->cache && !f->x && !f->y);
    for (auto p : f->pages) CHECK(!p);
    auto init = Slot<Method<bool>>(f, 1);
    auto add = Get<Method<void, void*>>(t.dll, "?AddFx@Font@Jet@@QAEXPAVFontFx@2@@Z");
    auto remove = Get<Method<void, void*>>(t.dll, "?RemoveFx@Font@Jet@@QAEXPAVFontFx@2@@Z");
    auto memory = Get<Method<unsigned>>(t.dll, "?GetMemorySize@Font@Jet@@QBEIXZ");
    CHECK(!init(f) && memory(f) == sizeof *f);
    add(f, fx);
    CHECK(f->fx == fx && ref->GetReferenceCount() == 2);
    remove(f, fx);
    CHECK(!f->fx && ref->GetReferenceCount() == 1);
    add(f, fx);
    CHECK(init(f) && ref->GetReferenceCount() == 2 && f->cache);
    CHECK((f->flags & 1) == !tt && f->height == Slot<Method<int>>(fx, 3)(fx));
    CHECK(Get<Cdecl<int>>(t.dll, "?GetH@Font@Jet@@QBAHXZ")(f) == f->height);
    CHECK(memory(f) == sizeof *f + f->cache->dataSize);
    auto chars = Get<Method<bool, const char*>>(t.dll, "?InitialCharset@Font@Jet@@UAE_NPBD@Z");
    CHECK(chars(f, "AB"));
    if (!t.original) {
        auto wrapped = Slot<Height>(f, 16);
        const int prefix = wrapped(f, 2, "A", 1, 1000);
        CHECK(prefix == f->height);
        if (prefixOnly) std::fprintf(stderr, "retail: calling Font::GetH(2, \"AB\", 1, 1000)\n");
        CHECK(wrapped(f, 2, "AB", 1, 1000) == prefix);
    }
    if (!prefixOnly) {
        auto range = Get<Method<bool, unsigned, unsigned>>(t.dll, "?InitialCharset@Font@Jet@@UAE_NII@Z");
        CHECK(range(f, 32, 126) && chars(f, cyrillic));
        struct Glyph { ABC abc; Point position; };
        auto cached = Get<Method<bool, unsigned, Glyph**>>(t.dll, "?GetParam@Font@Jet@@IBE_NIPAPAUCharPar@12@@Z");
        for (unsigned ch : {'A', 'B', 'j'}) {
            Glyph* glyph = nullptr;
            CHECK(cached(f, ch, &glyph) && glyph);
            const auto& a = glyph->abc;
            const int advance = a.abcA + static_cast<int>(a.abcB) + a.abcC;
            CHECK((Slot<Cdecl<int, unsigned>>(f, 21)(f, ch) == advance));
            CHECK(glyph->position.x >= 0 && glyph->position.x + a.abcB <= f->cache->width);
            CHECK(glyph->position.y >= 0 && glyph->position.y + f->height <= f->cache->height);
            t.record("cached glyph", glyph, sizeof *glyph);
        }
        t.metric("cache memory", memory(f));
        t.image("populated font cache", *f->cache);
        Measure(t, f);
        Print(t, f);
        CHECK(init(f) && !f->pages[0] && !f->x && !f->y && ref->GetReferenceCount() == 2);
        CHECK(chars(f, "AB") && f->pages[0]);
    }
    if (heap) {
        CHECK(!ref->ReleaseReference() && ref->GetReferenceCount() == 1);
        Get<Method<void>>(t.dll, "??1Font@Jet@@UAE@XZ")(f);  // releases the last Fx reference
    } else {
        Slot<Method<void*, unsigned>>(f, 0)(f, 0);
        CHECK(ref->GetReferenceCount() == 1);
        Slot<Method<void*, unsigned>>(ref, 1)(ref, 0);
        CHECK(!fx[4] && !fx[5] && !fx[6] && !fx[7]);
    }
    CHECK(!f->fx);
    for (auto p : f->pages) CHECK(!p);
}
}  // namespace

int main(int argc, char** argv)
{
    const bool standalone = argc == 2 && !std::strcmp(argv[1], "--standalone");
    const bool prefixOnly = argc == 2 && !std::strcmp(argv[1], "--orig-prefix");
    if (argc != 1 && !standalone && !prefixOnly) {
        std::fprintf(stderr, "usage: diff_ui_font [--standalone | --orig-prefix]\n");
        return 2;
    }
    scenario = "DLL load";
    HMODULE retail = argc == 1 ? Load(originalName) : nullptr;
    HMODULE dll = Load(prefixOnly ? originalName : rebuiltName);
    CHECK(dll != retail);
    if (standalone) CHECK(!GetModuleHandleA(originalName));
    constexpr const char* names[] = {"TT Arial", "TT Courier New", "bitmap grid", "bitmap strip"};
    for (Source source : {Grid, Strip, Arial, Mono}) {
        scenario = names[source];
        Trace trace{retail, retail};
        if (retail) Run(trace, source, false);
        trace.dll = dll;
        Run(trace, source, prefixOnly);
        CHECK(trace.cursor == trace.bytes.size());
        if (prefixOnly) break;
    }
    if (standalone) CHECK(!GetModuleHandleA(originalName));
    FreeLibrary(dll);
    if (retail) FreeLibrary(retail);
    std::printf("diff_ui_font: %s passed\n", prefixOnly ? "retail prefix" : standalone ? "standalone" : "differential");
    return 0;
}
