// Win32: run in the isolated fixture. Both InterfaceSystem DLLs use the same resource providers.
#include <jet/KernelResources.h>
#include <windows.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace Jet;

void Require(bool ok, const char* what)
{
    if (!ok) {
        std::printf("UI handles: %s\n", what);
        std::exit(1);
    }
}

HMODULE Load(const char* name)
{
    HMODULE module = LoadLibraryA(name);
    if (!module) {
        std::printf("Cannot load %s: %lu\n", name, GetLastError());
        std::exit(2);
    }
    return module;
}

template <class F>
F Get(HMODULE module, const char* name)
{
    auto proc = GetProcAddress(module, name);
    if (!proc) {
        std::printf("Missing %s\n", name);
        std::exit(2);
    }
    return reinterpret_cast<F>(proc);
}

// The five handle types share the same exported operator signatures, not the same layout.
struct Api {
    HMODULE dll;
    std::string type;

    template <class F>
    F method(const char* prefix, const char* suffix) const
    {
        return Get<F>(dll, (prefix + type + "@UI@Jet@@" + suffix).c_str());
    }

    void(__thiscall* construct)(void*) = method<decltype(construct)>("??0", "QAE@XZ");
    void(__thiscall* copy)(void*, const void*) = method<decltype(copy)>("??0", "QAE@ABV012@@Z");
    void(__thiscall* destroy)(void*) = method<decltype(destroy)>("??1", "QAE@XZ");
    void*(__thiscall* assign)(void*, const void*) = method<decltype(assign)>("??4", "QAEAAV012@ABV012@@Z");
    void*(__cdecl* rename)(void*, const PString&) = method<decltype(rename)>("??4", "QAAAAV012@ABVPString@2@@Z");
    PString&(__cdecl* edit)(void*) = method<decltype(edit)>("??B", "QAAAAVPString@2@XZ");
    const PString&(__cdecl* name)(const void*) = method<decltype(name)>("??B", "QBAABVPString@2@XZ");
    bool(__cdecl* bound)(const void*) = method<decltype(bound)>("??B", "QBA_NXZ");
    int(__cdecl* equal)(const void*, const void*) = method<decltype(equal)>("??8", "QBAHABV012@@Z");
    int(__cdecl* different)(const void*, const void*) = method<decltype(different)>("??9", "QBAHABV012@@Z");
};

struct Handle { alignas(4) unsigned char storage[0x14]; };
static_assert(sizeof(void*) == 4);

struct ResultSet {
    std::vector<std::string> names;
    std::vector<int> values;
    std::vector<std::array<unsigned long, 72 * 32>> frames;

    void name(const PString& text) { names.emplace_back(text.Text() ? text.Text() : "<null>"); }
    void add(int v) { values.push_back(v); }
    void add(Size s) { add(s.w); add(s.h); }
    void add(Rect r) { add(r.x); add(r.y); add(r.w); add(r.h); }
    Bitmap frame()
    {
        auto& pixels = frames.emplace_back();
        pixels.fill(0xff182433);
        return Bitmap({72, 32}, Bitmap::ARGB, reinterpret_cast<unsigned char*>(pixels.data()));
    }
};

// One in-memory entry. Record requests as well as results to catch reloading an unchanged name
// or inverting the cache flag. No directory, loader thread or mounted game database is needed.
struct Database : ResourceDatabase {
    explicit Database(ResultSet& out) : ResourceDatabase(PString("ui-handle-test")), out(out) {}
    const Resource* __cdecl Get(const PString& name, int flags) const override
    {
        out.name(name);
        out.add(flags);
        if (!entry || entry->GetName() != name) return nullptr;
        entry->AddReference();
        return entry;
    }
    ResultSet& out;
    const Resource* entry = nullptr;
};

struct ImageResource : BitmapResource {
    using BitmapResource::BitmapResource;
    Result __cdecl Load(const char*) override
    {
        unsigned long pixels[] = {0xff010203, 0xff115533, 0xff334455, 0xff556677, 0xffaa8844, 0xff991100};
        Bitmap source({3, 2}, Bitmap::ARGB, reinterpret_cast<unsigned char*>(pixels));
        SetBitmap(&source);
        return 0;
    }
};

constexpr Rect area{2, 1, 60, 28}, clip{3, 2, 59, 27};

void ImageCases(const Api& api, Handle& h, ResultSet& out)
{
    Rect r;
    Size size;
    api.method<Rect*(__cdecl*)(const void*, Rect*)>("?GetRect@", "QBA?BURect@3@XZ")(&h, &r);
    out.add(r);
    api.method<Size*(__cdecl*)(const void*, Size*)>("?GetSize@", "QBA?BUSize@3@XZ")(&h, &size);
    out.add(size);
    api.method<Size*(__thiscall*)(const void*, Size*)>("??B", "QBE?BUSize@2@XZ")(&h, &size);
    out.add(size);
    if (api.bound(&h)) {
        const Point pt{1, 0};
        out.add(api.method<int(__cdecl*)(void*, const Point&)>("?GetPixel@", "QAAHABUPoint@3@@Z")(&h, pt));
        out.add(api.method<int(__cdecl*)(void*, int, int)>("?GetPixel@", "QAAHHH@Z")(&h, 2, 1));
    }
    using Tile = void(__cdecl*)(const void*, Bitmap&, const Rect&, const Rect&);
    using Draw = void(__cdecl*)(const void*, Bitmap&, const Rect&, int, int, const Rect&);
    auto tiled = out.frame();
    api.method<Tile>("?Draw@", "QBAXAAVBitmap@3@ABURect@3@1@Z")(&h, tiled, area, clip);
    auto placed = out.frame();
    api.method<Draw>("?Draw@", "QBAXAAVBitmap@3@ABURect@3@W4Just@3@21@Z")(&h, placed, area, 2, 8, clip);
}

void IconCases(const Api& api, Handle& h, ResultSet& out)
{
    using AutoSize = Size*(__cdecl*)(const void*, Size*, const char*, bool);
    using AutoHeight = int(__cdecl*)(const void*, int, const char*, int);
    using Width = int(__cdecl*)(const void*, const char*, const Rect*);
    using WidthN = int(__cdecl*)(const void*, const char*, int, const Rect*);
    const char* text = "icon label";
    Size size;
    for (bool flags : {false, true}) {
        api.method<AutoSize>("?GetAutoSize@", "QBA?AUSize@3@PBD_N@Z")(&h, &size, text, flags);
        out.add(size);
    }
    out.add(api.method<AutoHeight>("?GetAutoHeight@", "QBAHHPBDH@Z")(&h, 1, text, 12));
    out.add(api.method<int(__cdecl*)(const void*, const char*)>("?GetW@", "QBAHPBD@Z")(&h, text));
    out.add(api.method<int(__cdecl*)(const void*, const char*, int)>("?GetW@", "QBAHPBDH@Z")(&h, text, 3));
    const Rect* bounds[] = {nullptr, &area};
    for (const Rect* rect : bounds) {
        out.add(api.method<Width>("?GetW@", "QBAHPBDPBURect@3@@Z")(&h, text, rect));
        out.add(api.method<WidthN>("?GetW@", "QBAHPBDHPBURect@3@@Z")(&h, text, 4, rect));
    }
}

void FontCases(const Api& api, Handle& h, ResultSet& out)
{
    out.add(api.method<bool(__cdecl*)(const void*)>("??7", "QBA_NXZ")(&h));
    out.add(api.method<bool(__cdecl*)(const void*)>("?IsAvailable@", "QBA_NXZ")(&h));
    out.add(api.method<unsigned long(__cdecl*)(const void*)>("?GetPoints@", "QBAKXZ")(&h));
    out.add(api.method<int(__cdecl*)(const void*)>("?GetFlags@", "QBA?AW4Flags@Font@3@XZ")(&h));
    unsigned long color;
    api.method<unsigned long*(__cdecl*)(const void*, unsigned long*)>("?GetColor@", "QBA?AUPackedColor@3@XZ")(&h, &color);
    out.add(color);
    out.add(api.method<int(__cdecl*)(const void*)>("?GetH@", "QBAHXZ")(&h));
    out.add(api.method<int(__cdecl*)(const void*, unsigned)>("?GetW@", "QBAHI@Z")(&h, 'W'));
    const auto width = api.method<int(__cdecl*)(const void*, const char*)>("?GetW@", "QBAHPBD@Z");
    const auto widthN = api.method<int(__cdecl*)(const void*, const char*, int)>("?GetW@", "QBAHPBDH@Z");
    const auto line = api.method<int(__cdecl*)(const void*, const char*, int)>("?GetLine@", "QBAHPBDH@Z");
    const auto lineN = api.method<int(__cdecl*)(const void*, const char*, int, int)>("?GetLine@", "QBAHPBDHH@Z");
    for (const char* text : {"", "Wi de rail", "ab cd\nef", "  x y", "WWW"}) {
        const int n = static_cast<int>(std::strlen(text));
        out.add(width(&h, text));
        out.add(widthN(&h, text, n / 2));
        for (int w : {-1, 0, 2, 6, 12, 24, 50, 200}) {
            out.add(line(&h, text, w));
            out.add(lineN(&h, text, n, w));
            out.add(lineN(&h, text, n / 2, w));
        }
    }
    using Print = void(__cdecl*)(const void*, Bitmap&, const Rect&, const Rect&, int, const char*, int);
    using Printf = void(__cdecl*)(const void*, Bitmap&, const Rect&, const Rect&, int, const char*, ...);
    auto plain = out.frame();
    api.method<Print>("?Print@", "QBAXAAVBitmap@3@ABURect@3@1W4Just@3@PBDH@Z")(&h, plain, area, clip, 5, "Wide", 2);
    auto formatted = out.frame();
    api.method<Printf>("?Printf@", "QBAXAAVBitmap@3@ABURect@3@1W4Just@3@PBDZZ")(
        &h, formatted, area, clip, 15, "%s:%d", "id", 27);
}

void Run(const Api& api, Database& db, const PString& key)
{
    ResultSet& out = db.out;
    const bool cursor = api.type == "Cursor";
    const PString other("other.name"), empty;
    const int baseRefs = key.node->refs;
    auto snapshot = [&](Handle& h) {
        const PString& name = api.name(&h);
        Require(&api.edit(&h) == &name, "mutable and const name conversions disagree");
        if (api.type != "Border" && api.type != "Icon") {
            auto getName = api.method<const PString&(__cdecl*)(const void*)>("?GetName@", "QBAABVPString@3@XZ");
            Require(&getName(&h) == &name, "GetName is not the converted name");
        }
        out.name(name);
        out.add(api.bound(&h));
        out.add(key.node->refs - baseRefs);
        out.add(other.node->refs);
        if (db.entry) out.add(db.entry->GetReferenceCount());
        if (api.type == "IFont") {
            PString face;
            api.method<PString*(__cdecl*)(const void*, PString*)>("?GetFaceName@", "QBA?AVPString@3@XZ")(&h, &face);
            out.name(face);
        }
        if (cursor) {
            Point pos;
            std::memcpy(&pos, &h, sizeof(pos));
            out.add(pos.x);
            out.add(pos.y);
            out.add(api.method<bool(__cdecl*)(const void*)>("?IsVisible@", "QBA_NXZ")(&h));
        }
    };
    auto compare = [&](Handle& a, Handle& b) {
        out.add(api.equal(&a, &b));
        out.add(api.different(&a, &b));
    };
    Handle source{}, copy{}, assigned{};
    api.construct(&assigned);
    snapshot(assigned);
    if (api.type == "Image") {
        ImageCases(api, assigned, out);
        using SubImage = void(__thiscall*)(void*, const PString&, const Rect&);
        api.method<SubImage>("??0", "QAE@ABVPString@2@ABURect@2@@Z")(&source, key, area);
        api.method<void(__thiscall*)(void*)>("?Init@", "QAEXXZ")(&source);
        snapshot(source);
        api.destroy(&source);
    } else if (api.type == "IFont") {
        FontCases(api, assigned, out);
        using Style = void(__thiscall*)(void*, const PString&, unsigned long, unsigned long, int);
        const auto style = api.method<Style>("??0", "QAE@ABVPString@2@KKW4Flags@Font@2@@Z");
        for (int flags : {0, 1, 2, 4, 32, 39}) {
            style(&source, PString("Rail.Face"), 17, 0x80abc012, flags);
            snapshot(source);
            api.destroy(&source);
        }
        for (const char* name : {"plain", "Rail.Face", "A.B,C", ",leading", "end."}) {
            api.rename(&assigned, PString(name));
            snapshot(assigned);
        }
    }
    if (cursor) {
        api.construct(&source);
        api.rename(&source, key);
        const Point point{-7, 42};
        api.method<void(__cdecl*)(void*, const Point&)>("??4", "QAAXABUPoint@2@@Z")(&source, point);
        api.method<void(__cdecl*)(void*, bool)>("?SetVisible@", "QAAX_N@Z")(&source, true);
        api.method<void(__cdecl*)(void*, float)>("?SetScale@", "QAAXM@Z")(&source, 1.5f);
        api.method<void(__cdecl*)(void*, int)>("?SetPriority@", "QAAXH@Z")(&source, -2);
    } else if (api.type == "Border" || api.type == "Icon") {
        api.method<void(__thiscall*)(void*, const char*)>("??0", "QAE@PBD@Z")(&source, key.Text());
    } else {
        api.method<void(__thiscall*)(void*, const PString&)>("??0", "QAE@ABVPString@2@@Z")(&source, key);
    }
    snapshot(source);
    Require(api.rename(&assigned, other) == &assigned, "name assignment return");
    compare(source, assigned);
    if (cursor) {
        // A non-text CursorResource cannot load: exercise reference ownership without creating a canvas.
        using Init = void(__cdecl*)(void*, const ResourceDatabase*, const PString&, void*);
        api.method<Init>("?Init@", "QAAXPBVResourceDatabase@3@ABVPString@3@PAVLayerGroup@3@@Z")(&source, &db, key, nullptr);
        using Instance = const Resource* const*(__cdecl*)(const void*);
        const auto instance = api.method<Instance>("?GetInstance@", "QBAABV?$ResourceReference@$$CBVCursorResource@Jet@@@3@XZ");
        Require(*instance(&source) == db.entry, "cursor instance");
        Rect r;
        api.method<Rect*(__thiscall*)(const void*, Rect*)>("??B", "QBE?BURect@2@XZ")(&source, &r);
        out.add(r);
        compare(source, assigned);
        using Bind = void(__cdecl*)(void*, const Resource* const*, void*);
        api.method<Bind>("?Init@", "QAAXABV?$ResourceReference@$$CBVCursorResource@Jet@@@3@PAVLayerGroup@3@@Z")(
            &assigned, instance(&source), nullptr);
    } else {
        using Init = void(__cdecl*)(void*, const ResourceDatabase*, const PString&);
        const auto init = api.method<Init>("?Init@", "QAAXPBVResourceDatabase@3@ABVPString@3@@Z");
        api.method<void(__cdecl*)(void*, const ResourceDatabase*)>("?Init@", "QAAXPBVResourceDatabase@3@@Z")(&source, &db);
        init(&source, &db, key);
        compare(source, assigned);
        api.method<Init>("?InitDefault@", "QAAXPBVResourceDatabase@3@ABVPString@3@@Z")(&assigned, &db, key);
        snapshot(assigned);
        init(&assigned, &db, empty);
        snapshot(assigned);
        if (api.type != "IFont") {
            using Cached = void(__cdecl*)(void*, const ResourceDatabase*, const PString&, bool);
            const auto cached = api.method<Cached>("?Init@", "QAAXPBVResourceDatabase@3@ABVPString@3@_N@Z");
            cached(&assigned, &db, key, false);
            snapshot(assigned);
            cached(&assigned, &db, other, true);
            snapshot(assigned);
        }
        api.edit(&assigned) = other;
        api.method<void(__cdecl*)(void*, const void*)>("?InitDefault@", "QAAXABV123@@Z")(&assigned, &source);
    }
    snapshot(assigned);
    compare(source, assigned);
    api.copy(&copy, &source);
    snapshot(copy);
    api.edit(&source) = other;
    snapshot(source);
    api.destroy(&source);
    snapshot(copy);
    Require(api.assign(&assigned, &copy) == &assigned, "copy assignment return");
    api.assign(&assigned, &assigned);
    api.destroy(&copy);
    snapshot(assigned);
    if (api.type == "Image") ImageCases(api, assigned, out);
    if (api.type == "IFont") FontCases(api, assigned, out);
    if (api.type == "Icon") {
        IconCases(api, assigned, out);
        api.method<void(__cdecl*)(void*)>("?Reset@", "QAAXXZ")(&assigned);
        snapshot(assigned);
    }
    if (api.type == "Border") {
        auto frame = out.frame();
        using Render = void(__cdecl*)(const void*, Bitmap&, const Rect&, const Rect&);
        api.method<Render>("?Render@", "QBAXAAVBitmap@3@ABURect@3@1@Z")(&assigned, frame, area, clip);
    }
    api.rename(&assigned, empty);
    snapshot(assigned);
    api.destroy(&assigned);
    Require(key.node->refs == baseRefs && other.node->refs == 1, "unbalanced handle names");
    if (db.entry) Require(!db.entry->GetReferenceCount() && !db.entry->IsLocked(), "unbalanced resource");
}

ResultSet Exercise(const Api& api, HMODULE resources)
{
    ResultSet out;
    Database db(out);
    const PString key(api.type == "IFont" ? "Arial,13,ff80a020,5.tga.font" : "handle-test");
    if (api.type == "Image") {
        ImageResource image(key, &db);
        db.entry = &image;
        Run(api, db, key);
        Require(image.IsAvailable(), "in-memory bitmap not loaded");
    } else if (api.type == "Icon") {
        Run(api, db, key);  // IconResource has no public constructor; lookups deliberately miss.
    } else {
        const std::string type = (api.type == "IFont" ? "Font" : api.type) + "Resource@Jet@@";
        using Construct = Resource*(__thiscall*)(void*, const PString&, const ResourceDatabase*);
        alignas(8) unsigned char storage[0x70]{}; // FontResource, CursorResource (0x70) or BorderResource (0x5c)
        Resource* resource = Get<Construct>(resources, ("??0" + type + "QAE@ABVPString@1@PBVResourceDatabase@1@@Z").c_str())(
            storage, key, &db);
        db.entry = resource;
        if (api.type == "IFont")
            Get<void(__cdecl*)(Resource*, bool)>(resources, "?SetOnTheFly@FontBaseResource@Jet@@QAAX_N@Z")(resource, true);
        Run(api, db, key);
        if (api.type == "IFont") Require(resource->IsAvailable(), "on-the-fly font not loaded");
        Get<void(__thiscall*)(Resource*)>(resources, ("??1" + type + "UAE@XZ").c_str())(resource);
    }
    return out;
}
} // namespace

int main()
{
    const auto kernel = Load("KernelResource_7c.dll");
    const auto resources = Load(".\\InterfaceResources_7c.dll");
    const auto original = Load(".\\InterfaceSystem_7c_orig.dll");
    const auto rebuilt = Load(".\\InterfaceSystem_7c.dll");
    {
        Jet::ResourceSystem system;
        using Init = void(__cdecl*)(Jet::ResourceSystem*);
        Get<Init>(kernel, "?InitRS@Resource@Jet@@CAXPAVResourceSystem@2@@Z")(&system);
        Get<Init>(kernel, "?InitRS@ResourceDatabase@Jet@@CAXPAVResourceSystem@2@@Z")(&system);
        for (const char* type : {"Image", "IFont", "Icon", "Border", "Cursor"}) {
            const auto expected = Exercise({original, type}, resources);
            const auto actual = Exercise({rebuilt, type}, resources);
            std::printf("%s: %zu values, %zu names, %zu frames\n", type, expected.values.size(), expected.names.size(), expected.frames.size());
            Require(expected.names == actual.names, "name / lookup mismatch");
            Require(expected.values == actual.values, "state / measurement mismatch");
            Require(expected.frames == actual.frames, "pixel mismatch");
        }
    }
    FreeLibrary(rebuilt);
    FreeLibrary(original);
    FreeLibrary(resources);
    FreeLibrary(kernel);
}
