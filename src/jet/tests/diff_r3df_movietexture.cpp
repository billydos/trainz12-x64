#include "../graphics/Render3DFoundation_7c/MoviePlayback.h"
#include "../graphics/Render3DFoundation_7c/MovieTexture.h"
#include "../graphics/Render3DFoundation_7c/RenderTexture.h"

#include <jet/Config.h>
#include <windows.h>

#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace Jet;
using Source = MovieTextureResource;
using Movie = MovieTexture;
using Target = RenderTexture;
using Destructor = void(__thiscall*)(void*);
static_assert(sizeof(void*) == 4);

unsigned checks;
void Check(bool ok, const char* label)
{
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s (%u)\n", label, checks);
        std::exit(1);
    }
}

template <class T>
T Proc(HMODULE module, const char* name)
{
    const auto address = GetProcAddress(module, name);
    Check(address != nullptr, name);
    return reinterpret_cast<T>(address);
}

template <class T>
struct Storage {
    alignas(T) unsigned char data[sizeof(T)];
    unsigned guard = 0xffaa1166;
    Storage() { std::memset(data, 0xa5, sizeof data); }
    ~Storage() { Check(guard == 0xffaa1166, "object boundary"); }
};

struct Api {
    HMODULE module;
    HMODULE original;
    template <class T> T Get(const char* name) const
    {
        T address = Proc<T>(module, name);
        if (original) Check(address != Proc<T>(original, name), name);
        return address;
    }

    Source*(__thiscall* make)(void*, const PString&, const ResourceDatabase*) =
        Get<decltype(make)>("??0MovieTextureResource@Jet@@QAE@ABVPString@1@PBVResourceDatabase@1@@Z");
    Source*(__thiscall* copy)(void*, const Source*) = Get<decltype(copy)>("??0MovieTextureResource@Jet@@QAE@ABV01@@Z");
    Source*(__thiscall* assign)(Source*, const Source*) = Get<decltype(assign)>("??4MovieTextureResource@Jet@@QAEAAV01@ABV01@@Z");
    Destructor destroy = Get<Destructor>("??1MovieTextureResource@Jet@@UAE@XZ");
    bool(__cdecl* configure)(Source*, const ConfigData&) =
        Get<decltype(configure)>("?LoadConfigData@MovieTextureResource@Jet@@IAA_NABVConfigData@2@@Z");
    void(__cdecl* updateAlpha)(Source*) = Get<decltype(updateAlpha)>("?UpdateAlphaHint@MovieTextureResource@Jet@@IBAXXZ");
    void(__cdecl* setAlpha)(Source*, int) = Get<decltype(setAlpha)>("?SetAlphaHint@MovieTextureResource@Jet@@QBAXW4TextureAlpha@2@@Z");
    // AutoReference is passed as one owned pointer. Its destructor runs in the constructor being tested.
    Movie*(__thiscall* movie)(void*, const PString&, TextureManager*, const Source*, MoviePlayer*, const Rect&) =
        Get<decltype(movie)>("??0MovieTexture@Jet@@QAE@ABVPString@1@PAVTextureManager@1@V?$AutoReference@$$CBVMovieTextureResource@Jet@@@1@PAVMoviePlayer@1@ABURect@1@@Z");
    Destructor endMovie = Get<Destructor>("??1MovieTexture@Jet@@MAE@XZ");
    int(__cdecl* dimension)(Movie*, int) = Get<decltype(dimension)>("?FindDim@MovieTexture@Jet@@IAAHH@Z");
    bool(__cdecl* play)(Movie*, float) = Get<decltype(play)>("?Play@MovieTexture@Jet@@QAA_NM@Z");
    bool(__cdecl* pause)(Movie*) = Get<decltype(pause)>("?Pause@MovieTexture@Jet@@QAA_NXZ");
    bool(__cdecl* stop)(Movie*) = Get<decltype(stop)>("?Stop@MovieTexture@Jet@@QAA_NXZ");
    bool(__cdecl* rate)(Movie*, float) = Get<decltype(rate)>("?SetRate@MovieTexture@Jet@@QAA_NM@Z");
    void(__cdecl* loop)(Movie*, bool) = Get<decltype(loop)>("?SetLooping@MovieTexture@Jet@@QAAX_N@Z");
    bool(__cdecl* key)(Movie*, unsigned long, unsigned long) = Get<decltype(key)>("?SetTransparentColor@MovieTexture@Jet@@QAA_NKK@Z");
    bool(__cdecl* bitmap)(Movie*, const Bitmap*) = Get<decltype(bitmap)>("?SetAlphaImage@MovieTexture@Jet@@QAA_NPBVBitmap@2@@Z");
    bool(__cdecl* image)(Movie*, const BitmapBaseResource*) = Get<decltype(image)>("?SetAlphaImage@MovieTexture@Jet@@QAA_NPBVBitmapBaseResource@2@@Z");
};

std::vector<unsigned> trace;
template <class... T> void Record(T... values) { (trace.push_back(static_cast<unsigned>(values)), ...); }
unsigned Bits(float value) { return std::bit_cast<unsigned>(value); }

struct Database : ResourceDatabase {
    Database() : ResourceDatabase(PString("movie-test")) {}
    const Resource* image = nullptr;
    const Resource* __cdecl Get(const PString& name, int flags) const override
    {
        Check(name == PString("mask.bmp") && flags == 2, "normalized alpha lookup");
        if (image) image->InlineAddReference();
        return image;
    }
    PString __cdecl GetFileName(const PString& name) const override { return name; }
};

struct ResourceProbe {
    const Api& api;
    Storage<Source> storage;
    Source* source;
    ResourceProbe(const Api& api, Database& database) : api(api), source(api.make(storage.data, PString("demo.movie"), &database))
    {
        Check(*reinterpret_cast<void**>(source) == api.Get<void*>("??_7MovieTextureResource@Jet@@6BTextureResource@1@@"), "source vptr");
        Check(*reinterpret_cast<void**>(static_cast<ResourceObserver*>(source)) ==
              api.Get<void*>("??_7MovieTextureResource@Jet@@6BResourceObserver@1@@"), "observer vptr");
    }
    ~ResourceProbe() { api.destroy(source); }
};

void OptionsSnapshot(Source* s)
{
    for (unsigned i = 0x6c; i < 0x90; ++i) Record(reinterpret_cast<const unsigned char*>(s)[i]);
    Record(s->GetAlphaHint(), s->GetImageFormatId(), s->GetDisplayFormatId(), s->GetWrapS(), s->GetWrapT(),
           s->GetMinFilter(), s->GetMagFilter(), s->GetMipFilter(), s->GetAutoMipHint(), s->GetHint(),
           s->GetDimension(), s->GetDepth(), s->GetNumMipLevels(), Bits(s->GetAnisotropyFilterLevel()));
}

void TestConfig(const Api& api, Database& database, const char* path)
{
    ResourceProbe probe(api, database);
    Source* s = probe.source;
    OptionsSnapshot(s);
    char compression[10];
    std::memset(compression, 0x55, sizeof compression);
    s->GetFileCompression(compression + 1);
    Check(compression[0] == 0x55 && compression[9] == 0x55 && !std::memcmp(compression + 1, "\0\0\0\0\0\0\0", 8), "compression boundary");
    Check(!s->GetSize().w && !s->GetSize().h && !s->GetMustResetWhenFinished() &&
          !s->Load(static_cast<DisplayTexture*>(nullptr)).code,
          "resource without a static image");
    Check(s->Resource::GetSize() == sizeof(Source) && !s->GetDataSize(), "resource sizes");
    ConfigParser writer(new ConfigData);
    auto& config = *writer.GetConfig();
    Check(!api.configure(s, config), "missing MovieTexture");
    auto& block = config(PString("MovieTexture"));
    Check(!api.configure(s, config), "missing Movie");
    block(PString("Movie")) << PString("path/intro.avi");
    auto& hint = block(PString("AlphaHint"));
    hint << PString("default");
    Check(!api.configure(s, config) && s->movieName == PString("path/intro.avi"), "bad alpha leaves movie name");
    hint << PString("SeMiTransparent");
    block(PString("Anisotropy")) << 0.125f;
    auto& mip = block(PString("AutoMip"));
    mip << PString("fast");
    Check(!api.configure(s, config) && s->alphaHint == 1 && s->anisotropy == 1, "bad mip preserves earlier options");
    mip << PString("Nicest");
    block(PString("MinFilter")) << PString("nearest");
    block(PString("MagFilter")) << PString("LINEAR");
    block(PString("Tile")) << PString("T");
    block(PString("Rate")) << -3.25f;
    block(PString("TransColor")) << 0xfe123456ul;
    block(PString("TransMask")) << 0x80112233ul;
    Check(api.configure(s, config) && s->transparentColor == 0x123456 && s->transparentMask == 0x112233,
          "RGB key and mask");
    OptionsSnapshot(s);
    Check(writer.Save(path, false, 0), "write versioned movie config");
    ResourceProbe parsed(api, database);
    auto* out = parsed.source;
    int result = -1;
    VCall<void>(out, 11 * 4, &result, path);
    Check(!result && out->movieName == s->movieName && out->videoAlphaValid, "load text with explicit video alpha");
    OptionsSnapshot(out);
    api.setAlpha(s, -1);
    api.updateAlpha(s);
    Check(static_cast<int>(s->GetAlphaHint()) == 2 && !s->videoAlphaValid, "infer masked transparency from color");
    api.updateAlpha(s);
    Check(s->videoAlphaValid, "known hint validates video alpha");
    s->rate = std::bit_cast<float>(0xff801234u);
    s->anisotropy = std::bit_cast<float>(0x7f801234u);
    Storage<Source> copied;
    auto* copy = api.copy(copied.data, s);
    Check(copy->movieName == s->movieName && api.assign(out, s) == out && out->movieName == s->movieName, "copy names");
    OptionsSnapshot(copy);
    OptionsSnapshot(out);
    api.destroy(copy);
}

void TestImages(const Api& api, Database& database, HMODULE bitmaps, HMODULE resources)
{
    using Make = BitmapResource*(__thiscall*)(void*, const PString&, const ResourceDatabase*);
    using SetStatus = void(__thiscall*)(Resource*, Resource::ResStatus);
    using SetImage = void(__cdecl*)(BitmapResource*, const Bitmap*);
    Storage<BitmapResource> storage;
    auto* image = Proc<Make>(bitmaps, "??0BitmapResource@Jet@@QAE@ABVPString@1@PBVResourceDatabase@1@@Z")(
        storage.data, PString("mask.bmp"), &database);
    auto status = Proc<SetStatus>(resources, "?SetStatus@Resource@Jet@@ABEXW4ResStatus@12@@Z");
    auto set = Proc<SetImage>(bitmaps, "?SetBitmap@BitmapResource@Jet@@MAAXPBVBitmap@2@@Z");
    ConfigData config;
    auto& block = config(PString("MovieTexture"));
    block(PString("Movie")) << PString("intro.avi");
    block(PString("Alpha")) << PString("MASK.BMP");
    {
        ResourceProbe probe(api, database);
        Check(!api.configure(probe.source, config), "missing alpha image");
        database.image = probe.source;
        Check(!api.configure(probe.source, config) && !probe.source->GetReferenceCount(), "wrong resource type released");
    }
    database.image = image;
    for (auto format : {Bitmap::ARGB, Bitmap::XRGB, Bitmap::INDEX, Bitmap::RGB}) {
        Bitmap mask({3, 2}, format, nullptr);
        mask.Clear();
        auto* pixel = mask.GetPtr({2, 1});
        for (int sample : {255, 17, -1}) {
            ResourceProbe probe(api, database);
            auto* s = probe.source;
            s->SetPriority(3.5f);
            Check(api.configure(s, config) && s->alphaImage == image && image->GetPriority() == 3.5f, "alpha acquisition");
            pixel[format == Bitmap::ARGB ? 3 : 0] = static_cast<unsigned char>(sample);
            set(image, &mask);
            status(image, sample < 0 ? Resource::STATUS_INVALID : Resource::STATUS_AVAILABLE);
            status(s, Resource::STATUS_AVAILABLE);
            int result = -1;
            VCall<void>(s, 12 * 4, &result);
            Check(!result, "load complete");
            const auto lock = s->Lock();
            if (!lock.code) s->Unlock();
            Record(lock.code, s->IsAllLoaded().code, s->IsAvailable(), s->GetImageFormatId(), s->LoadAll());
            Check(!s->IsLocked() && !image->IsLocked(), "balanced alpha locks");
            static_cast<ResourceObserver*>(s)->OnLoad(image);
            Record(s->GetAlphaHint(), s->GetImageFormatId(), s->alphaImage == image, image->GetReferenceCount(),
                   s->DebugGetObserversNotified());
            Check(!image->IsLocked(), "alpha scan unlock");
        }
        Check(!image->GetReferenceCount(), "release image");
    }
    database.image = nullptr;
    Proc<Destructor>(bitmaps, "??1BitmapResource@Jet@@UAE@XZ")(image);
}

struct Device {
    FARPROC* vptr;
    FARPROC table[41]{};
    int mode = 1;
    Device();
    Display* display() { return reinterpret_cast<Display*>(this); }
};

struct Surface : DisplayTextureNull {
    explicit Surface(Device* device) : DisplayTextureNull(device->display()) {}
    ~Surface() override { Record(100); }
    bool __cdecl Create(const Size& s, const DisplayFormat& f, TextureDimension dim, unsigned levels,
                        TextureAutoMip mip, unsigned depth, float aniso, TextureHint hint, TextureFilter min,
                        TextureFilter mag, TextureFilter filter, TextureWrap u, TextureWrap v,
                        const RenderTextureConstruct& target) override
    {
        Record(101, s.w, s.h, f.id, dim, levels, mip, depth, Bits(aniso), hint, min, mag, filter, u, v,
               target.GetRenderType(), target.GetActiveDepthLevel());
        return reinterpret_cast<Device*>(display)->mode == 1;
    }
    bool __cdecl Load(unsigned level, DisplayFormat& f, const Bitmap& bitmap, unsigned face) override
    {
        Record(102, level, face, f.id, bitmap.width, bitmap.height, bitmap.GetFormat());
        for (unsigned i = 0; i < bitmap.GetNumBytes(); ++i) Check(!bitmap.GetPtr()[i], "initial black frame");
        return false;
    }
    bool __cdecl SubLoad(unsigned level, const Rect& area, DisplayFormat& f, const Bitmap& bitmap, unsigned face) override
    {
        Record(103, level, face, f.id, area.x, area.y, area.w, area.h, bitmap.GetPtr()[0]);
        return false;
    }
    bool __cdecl Bind(unsigned unit) const override { Record(104, unit); return true; }
};

Device::Device() : vptr(table)
{
    table[7] = reinterpret_cast<FARPROC>(+[](Device*, int query) { Record(105, query); return false; });
    table[38] = reinterpret_cast<FARPROC>(+[](Device* d) -> DisplayTexture* { return d->mode ? new Surface(d) : nullptr; });
    table[40] = reinterpret_cast<FARPROC>(+[](Device*, unsigned unit) { Record(106, unit); });
}

void TestTarget(const Api& api, Device& device)
{
    const auto render = GetModuleHandleA("RenderSystem_7c.dll");
    alignas(void*) unsigned char manager[0x44]{};
    Proc<void*(__thiscall*)(void*)>(render, "??0LayerManager@Jet@@QAE@XZ")(manager);
    FARPROC layerSlots[] = {nullptr, reinterpret_cast<FARPROC>(+[](void*) -> RenderKernel* { return nullptr; })};
    *reinterpret_cast<FARPROC**>(manager) = layerSlots;
    const auto make = api.Get<Target*(__thiscall*)(void*, int)>("??0RenderTexture@Jet@@QAE@H@Z");
    const auto destroy = api.Get<Destructor>("??1RenderTexture@Jet@@UAE@XZ");
    for (int mode : {1, 2}) {
        device.mode = mode;
        Storage<Target> first, second, third;
        Target* target = make(first.data, -37);
        Check(*reinterpret_cast<void**>(target) == api.Get<void*>("??_7RenderTexture@Jet@@6B@"), "render texture vptr");
        Check(target->GetName() == PString("RenderTexture") && target->GetPriority() == -37, "layer identity");
        Record(target->IsVisible(), target->CanMip(), reinterpret_cast<unsigned>(target->texture));
        DisplayFormat format(DFORMAT_DEFAULT);
        RenderTextureConstruct construct;
        construct.SetActiveDepthLevel(4);
        target->Create(device.display(), {48, 65}, format, 5, static_cast<TextureAutoMip>(3), 9, 2.25f,
                       static_cast<TextureFilter>(1), static_cast<TextureFilter>(2), {}, static_cast<TextureWrap>(2),
                       static_cast<TextureWrap>(1), construct);
        Check(target->texture && format.id == DFORMAT_DEFAULT, "layer retains texture and caller format");
        target->Bind(7);
        target->Render();
        target->Update(0.25f);
        using Copy = Target*(__thiscall*)(void*, const Target*);
        auto* copy = api.Get<Copy>("??0RenderTexture@Jet@@QAE@ABV01@@Z")(second.data, target);
        auto* assigned = make(third.data, 15);
        // Layer assignment copies the intrusive links verbatim; detach the destination first.
        assigned->GetParent()->Remove(assigned);
        Check(api.Get<Copy>("??4RenderTexture@Jet@@QAEAAV01@ABV01@@Z")(assigned, target) == assigned, "target assignment");
        for (auto* alias : {copy, assigned}) {
            Check(alias->texture == target->texture && alias->GetPriority() == target->GetPriority(), "shared target");
            alias->texture = nullptr;
            destroy(alias);
        }
        destroy(target);
    }
    Proc<Destructor>(render, "??1LayerManager@Jet@@UAE@XZ")(manager);
}

// Exercise the real plugin base and virtual-base reference count, supplying deterministic decoded frames.
struct Player {
    alignas(MoviePlayer) unsigned char storage[sizeof(MoviePlayer)];
    FARPROC slots[22];
    MoviePlayer* object;
    const Bitmap* frame;
    int number = 4;
    bool haveFrame = true;
    Destructor destroy;
    Player(HMODULE module, const Bitmap* bitmap) : frame(bitmap)
    {
        object = Proc<MoviePlayer*(__thiscall*)(void*, int)>(module, "??0MoviePlayer@Jet@@IAE@XZ")(storage, 1);
        destroy = Proc<Destructor>(module, "??_DMoviePlayer@Jet@@IAEXXZ");
        auto& table = *reinterpret_cast<FARPROC**>(object);
        std::memcpy(slots, table, sizeof slots);
        slots[3] = reinterpret_cast<FARPROC>(+[](Player*, float dt) { Record(203, Bits(dt)); });
        slots[5] = reinterpret_cast<FARPROC>(+[](Player* p) { return p->frame->GetFormat(); });
        slots[6] = reinterpret_cast<FARPROC>(+[](Player* p, const Rect& area) {
            Record(206, area.x, area.y, area.w, area.h);
            return p->haveFrame ? p->frame : nullptr;
        });
        slots[7] = reinterpret_cast<FARPROC>(+[](Player*) { Record(207); });
        slots[8] = reinterpret_cast<FARPROC>(+[](Player*) { Record(208); });
        slots[9] = reinterpret_cast<FARPROC>(+[](Player*, unsigned c, unsigned m) { Record(209, c, m); return true; });
        slots[10] = reinterpret_cast<FARPROC>(+[](Player*, const BitmapBaseResource* p) { Record(210, !p); return true; });
        slots[11] = reinterpret_cast<FARPROC>(+[](Player* p, const Bitmap* b) { Record(211, b == p->frame); return false; });
        slots[12] = reinterpret_cast<FARPROC>(+[](Player*, float rate) { Record(212, Bits(rate)); return rate > 0; });
        slots[15] = reinterpret_cast<FARPROC>(+[](Player*, float time) { Record(215, Bits(time)); return time < 5; });
        slots[16] = reinterpret_cast<FARPROC>(+[](Player*) { return 7.5f; });
        slots[17] = reinterpret_cast<FARPROC>(+[](Player*) { return 21.125f; });
        slots[21] = reinterpret_cast<FARPROC>(+[](Player* p) { Record(221); return p->number; });
        table = slots;
    }
    ~Player()
    {
        Check(object->GetReferenceCount() == 1, "player released");
        destroy(object);
    }
};

struct Manager : TextureManager {
    void Connect(void* renderKernel) { kernel = static_cast<RenderKernel*>(renderKernel); frame = 1; }
};

void TestMovies(const Api& api, Database& database, Device& device)
{
    OS os("movie-test", "", nullptr, nullptr);
    void* kernel[36]{};
    kernel[0x7c / 4] = device.display();
    kernel[0x8c / 4] = &os;
    Manager manager;
    manager.Connect(kernel);
    ResourceProbe probe(api, database);
    Source* s = probe.source;
    s->InlineAddReference();
    Check(!s->Lock().code && s->IsAvailable() && s->GetAlphaHint() == 0, "direct movie load");
    s->Unlock();
    Check(!s->CreateInstance(PString("no-plugin"), &manager), "missing player rejects resource instance");
    for (int mode : {0, 2, 1}) for (auto format : {Bitmap::INDEX, Bitmap::ARGB, Bitmap::RGB, Bitmap::XRGB}) {
        device.mode = mode;
        Bitmap frame({5, 3}, format, nullptr);
        frame.Clear();
        frame.GetPtr()[0] = 0xad;
        Player player(api.module, &frame);
        Storage<Movie> storage;
        s->InlineAddReference();
        auto* movie = api.movie(storage.data, PString("panel-tex03"), &manager, s, player.object, {9, 2, 5, 3});
        Check(*reinterpret_cast<void**>(movie) == api.Get<void*>("??_7MovieTexture@Jet@@6B@"), "movie vptr");
        Check(s->GetReferenceCount() == 2 && player.object->GetReferenceCount() == 2 && !s->IsLocked(), "shared references");
        Check(movie->GetResourceName() == s->GetName() && !movie->CanMip(), "movie identity");
        Record(movie->state, movie->IsLoadFailure(), movie->GetDisplayTexture() != nullptr);
        movie->Bind(6);
        if (!movie->IsLoadFailure()) {
            Check(movie->dimensions.w == 8 && movie->dimensions.h == 4 && movie->uploadedFrame == -1, "rounded dimensions");
            for (int n : {0, 1, 2, 3, 2047, 2048, 65537, 0x7fffffff, -1, -2147483647 - 1}) Record(api.dimension(movie, n));
            for (auto name : {"?GetStartU@MovieTexture@Jet@@QBAMXZ", "?GetStartV@MovieTexture@Jet@@QBAMXZ",
                              "?GetEndU@MovieTexture@Jet@@QBAMXZ", "?GetEndV@MovieTexture@Jet@@QBAMXZ",
                              "?GetTime@MovieTexture@Jet@@QBAMXZ", "?GetLength@MovieTexture@Jet@@QBAMXZ"})
                Record(Bits(api.Get<float(__cdecl*)(Movie*)>(name)(movie)));
            Record(api.Get<int(__cdecl*)(Movie*)>("?GetLastFrame@MovieTexture@Jet@@QBAHXZ")(movie));
            auto* clone = movie->CreateInstance();
            Check(clone && clone->IsLoadFailure() && clone->GetResourceName() == s->GetName(), "clone opens separate player");
            clone->ReleaseReference();
            Check(!api.play(movie, 0) && !api.pause(movie) && !api.stop(movie) && !api.rate(movie, 2), "shared player controls");
            api.loop(movie, false);
            movie->Update(1);
            movie->Activate(3);
            movie->Activate(4);
            Check(movie->uploadedFrame == 4, "subload remembers frame even on device failure");
            // Supply an already initialized player to isolate the owned-player transitions from codec installation.
            movie->state |= 1;
            player.number = 5;
            player.haveFrame = false;
            movie->Activate(1);
            Check(movie->uploadedFrame == 4, "missing frame can be retried");
            player.haveFrame = true;
            movie->Activate(1);
            Check(movie->uploadedFrame == 5, "retried frame");
            movie->Update(0.25f);
            Record(movie->state, movie->uploadedFrame);
            Check(!api.play(movie, 2) && api.pause(movie) && api.pause(movie), "pause twice");
            movie->Update(1);
            Check(api.play(movie, 9) && api.stop(movie) && api.stop(movie), "failed seek and repeated stop");
            api.loop(movie, true);
            Check(api.play(movie, 3) && api.rate(movie, 1.5f) && !api.rate(movie, -2), "owned player controls");
            api.setAlpha(s, 0);
            Check(!api.key(movie, 1, 2), "opaque image rejects key");
            api.setAlpha(s, 1);
            Check(api.key(movie, 0xaabbcc, 0xff00ff) && !api.bitmap(movie, &frame) && api.image(movie, nullptr), "alpha dispatch");
            Record(movie->state, movie->uploadedFrame);
        }
        api.endMovie(movie);
        Check(s->GetReferenceCount() == 1 && !s->IsLocked() && manager.GetReferenceCount() == 1, "movie release");
    }
    s->ReleaseReference();
}

void Run(const Api& api, const char* path, HMODULE bitmaps, HMODULE resources)
{
    Database database;
    TestConfig(api, database, path);
    TestImages(api, database, bitmaps, resources);
    Device device;
    TestTarget(api, device);
    TestMovies(api, database, device);
}
}

int main(int argc, char** argv)
{
    if (argc != 2 || !SetDllDirectoryA(argv[1])) return 2;
    const std::string dir = std::string(argv[1]) + "\\";
    HMODULE original = LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str());
    HMODULE local = LoadLibraryA((dir + "Render3DFoundation_7c.dll").c_str());
    HMODULE bitmaps = LoadLibraryA((dir + "KernelResources_7c.dll").c_str());
    HMODULE resources = GetModuleHandleA("KernelResource_7c.dll");
    Check(local && original && local != original && resources && bitmaps, "fixture modules");
    ResourceSystem system;
    using Init = void(__cdecl*)(ResourceSystem*);
    Proc<Init>(resources, "?InitRS@Resource@Jet@@CAXPAVResourceSystem@2@@Z")(&system);
    Proc<Init>(resources, "?InitRS@ResourceDatabase@Jet@@CAXPAVResourceSystem@2@@Z")(&system);
    char path[MAX_PATH];
    Check(GetTempFileNameA(argv[1], "mov", 0, path) != 0, "private config file");
    Run({original, nullptr}, path, bitmaps, resources);
    std::vector<unsigned> baseline;
    baseline.swap(trace);
    Run({local, original}, path, bitmaps, resources);
    DeleteFileA(path);
    Check(trace.size() == baseline.size(), "event count");
    for (size_t i = 0; i < trace.size(); ++i) {
        if (trace[i] != baseline[i])
            std::fprintf(stderr, "trace[%zu]: original %08x local %08x\n", i, baseline[i], trace[i]);
        Check(trace[i] == baseline[i], "behavior trace");
    }
    std::printf("MovieTexture/RenderTexture: %u checks, %zu trace values\n", checks, trace.size());
}
