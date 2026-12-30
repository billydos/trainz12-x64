#include "../graphics/Render3DFoundation_7c/MoviePlayback.h"
#include "../graphics/Render3DFoundation_7c/MovieTexture.h"

#include <windows.h>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace Jet;
using Destroy = void(__thiscall*)(void*);
using Predicate = bool(__cdecl*)(void*);
using Setter = bool(__cdecl*)(void*, float);
using Getter = float(__cdecl*)(void*);
using SetVector = void(__cdecl*)(void*, const Vector2&);

static_assert(sizeof(void*) == 4);
unsigned checks;
std::vector<unsigned> trace;

void Check(bool ok, const char* message)
{
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s (%u)\n", message, checks);
        std::exit(1);
    }
}

template <class T>
T Proc(HMODULE module, const char* name)
{
    const auto p = GetProcAddress(module, name);
    Check(p != nullptr, name);
    return reinterpret_cast<T>(p);
}

template <class T>
T& At(void* object, unsigned offset)
{
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(object) + offset);
}

void Record(unsigned value) { trace.push_back(value); }
void Float(float value) { Record(std::bit_cast<unsigned>(value)); }
void Bytes(const void* data, unsigned count)
{
    const auto* p = static_cast<const unsigned char*>(data);
    trace.insert(trace.end(), p, p + count);
}

void TestReader(HMODULE module, const std::string& path)
{
    alignas(void*) unsigned char storage[sizeof(MovieJetFileReader)];
    std::memset(storage, 0xb5, sizeof(storage));
    using Make = void*(__thiscall*)(void*);
    auto* stream = Proc<Make>(module, "??0MovieStream@Jet@@QAE@XZ")(storage);
    Check(At<FARPROC*>(stream, 0) == Proc<FARPROC*>(module, "??_7MovieStream@Jet@@6B@"), "stream table");
    Record(At<unsigned>(stream, 4));
    Proc<Destroy>(module, "??1MovieStream@Jet@@UAE@XZ")(stream);

    auto* reader = static_cast<MovieStream*>(Proc<Make>(module, "??0MovieJetFileReader@Jet@@QAE@XZ")(storage));
    Check(At<FARPROC*>(reader, 0) == Proc<FARPROC*>(module, "??_7MovieJetFileReader@Jet@@6B@"), "reader table");
    Check(&reader->GetMediaSubtype() == reinterpret_cast<UId*>(storage + 0x150), "embedded subtype");
    Record(reader->Alignment());
    Bytes(&reader->GetMediaSubtype(), sizeof(UId));
    using Set = void(__cdecl*)(MovieStream*, const UId&);
    Proc<Set>(module, "?SetMediaSubtype@MovieJetFileReader@Jet@@QAAXABVUId@2@@Z")(reader, UId(23, 41, 79));
    for (const char* name : {"noext", "f.AVI", "f.aVi/clip", "clip.MOV", "a.mpg\\clip", "f.mpG", "f.MPv", "s.DAT", "q.mp4", ""}) {
        Proc<void(__cdecl*)(MovieStream*, const char*)>(module, "?SetSubtype@MovieJetFileReader@Jet@@IAAXPBD@Z")(reader, name);
        Bytes(&reader->GetMediaSubtype(), sizeof(UId));
    }
    using Open = File::Result*(__cdecl*)(MovieStream*, File::Result*, const char*);
    using OpenBase = File::Result*(__cdecl*)(MovieStream*, File::Result*, const PString&, const char*);
    auto open = Proc<Open>(module, "?Open@MovieJetFileReader@Jet@@QAA?AV?$ResultClass@$1?results@File@Jet@@2QBUResultTable@2@BW4Results@File@Jet@@@2@PBD@Z");
    auto openBase = Proc<OpenBase>(module, "?Open@MovieJetFileReader@Jet@@QAA?AV?$ResultClass@$1?results@File@Jet@@2QBUResultTable@2@BW4Results@File@Jet@@@2@ABVPString@2@PBD@Z");
    File::Result result;
    Record(open(reader, &result, "missing-movie-fixture.avi")->code);
    Bytes(&reader->GetMediaSubtype(), sizeof(UId));
    Check(openBase(reader, &result, PString(), path.c_str()) == &result && result.code == 0, "open fixture input");
    Record(open(reader, &result, "already-open.mov")->code);
    Bytes(&reader->GetMediaSubtype(), sizeof(UId));
    reader->Lock();
    reader->Lock();
    __int64 size = -1;
    Check(reader->Size(&size) == reader->Size(nullptr) && size > 512, "available stream length");
    Record(static_cast<unsigned>(size));
    for (__int64 offset : {0LL, 0x100000003LL, size - 7, size, 127LL}) {
        unsigned char block[32];
        std::memset(block, 0xcc, sizeof(block));
        unsigned long read = ~0UL;
        Record(reader->Read(offset, block, sizeof(block), read));
        Record(read);
        Bytes(block, sizeof(block));
    }
    reader->Unlock();
    reader->Unlock();
    Proc<Destroy>(module, "??1MovieJetFileReader@Jet@@UAE@XZ")(reader);
}

struct Player {
    FARPROC* slots;
    const int* offsets;
    const void* factory;
    unsigned state;
    int displacement;
    FARPROC* reference;
    int refs;
};
static_assert(sizeof(Player) == sizeof(MoviePlayer));

void TestPlayer(HMODULE module, Player& p)
{
    auto* table = Proc<FARPROC*>(module, "??_7MoviePlayer@Jet@@6B01@@");
    auto* plugin = Proc<FARPROC*>(module, "??_7MoviePlayer@Jet@@6BPluginInstance@1@@");
    auto* offsets = Proc<const int*>(module, "??_8MoviePlayer@Jet@@7B@");
    Check(offsets[0] == 0 && offsets[1] == 16, "virtual base offsets");
    auto make = Proc<Player*(__thiscall*)(void*, int)>(module, "??0MoviePlayer@Jet@@IAE@XZ");
    Check(make(&p, 1) == &p && p.slots == table && p.offsets == offsets && p.reference == plugin,
          "complete movie player construction");
    Check(!p.state && !p.factory && !p.displacement && p.refs == 1, "initial player state");
    const auto play = Proc<Predicate>(module, "?Play@MoviePlayer@Jet@@UAA_NXZ");
    const auto pause = Proc<Predicate>(module, "?Pause@MoviePlayer@Jet@@UAA_NXZ");
    const auto stop = Proc<Predicate>(module, "?Stop@MoviePlayer@Jet@@UAA_NXZ");
    const auto loop = Proc<bool(__cdecl*)(void*, bool)>(module, "?SetLooping@MoviePlayer@Jet@@UAA_N_N@Z");
    const auto done = Proc<void(__cdecl*)(void*)>(module, "?Done@MoviePlayer@Jet@@UAAXXZ");
    Check(table[2] == FARPROC(done) && table[13] == FARPROC(loop) && table[18] == FARPROC(play) &&
          table[19] == FARPROC(pause) && table[20] == FARPROC(stop), "player slot order");
    const Predicate queries[] = {Proc<Predicate>(module, "?IsPlaying@MoviePlayer@Jet@@QBA_NXZ"),
                                 Proc<Predicate>(module, "?IsStarted@MoviePlayer@Jet@@QBA_NXZ"),
                                 Proc<Predicate>(module, "?IsInPause@MoviePlayer@Jet@@QBA_NXZ"),
                                 Proc<Predicate>(module, "?IsLooping@MoviePlayer@Jet@@QBA_NXZ")};
    for (unsigned bits = 0x1240; bits < 0x1250; ++bits) {
        p.state = bits;
        for (auto query : queries) Record(query(&p));
        for (auto action : {play, pause, stop}) {
            p.state = bits;
            Record(action(&p));
            Record(p.state);
        }
        p.state = bits;
        for (bool on : {true, false}) {
            Record(loop(&p, on));
            Record(p.state);
        }
        done(&p);
        Record(p.state);
    }
    alignas(void*) unsigned char derived[0x30]{};
    const int shifted[] = {0, 0x20};
    At<const int*>(derived, 4) = shifted;
    At<int>(derived, 0x28) = 9;
    make(derived, 0);
    Check(At<FARPROC*>(derived, 0x24) == plugin && At<int>(derived, 0x20) == 16 && At<int>(derived, 0x28) == 9,
          "derived player keeps caller's virtual base");
    At<FARPROC*>(derived, 0x24) = nullptr;
    Proc<Destroy>(module, "??1MoviePlayer@Jet@@MAE@XZ")(derived + 0x14);
    Check(At<FARPROC*>(derived, 0x24) == plugin && At<int>(derived, 0x20) == 16, "player destructor adjustment");
}

// A reader-backed player would supply these slots. Record the canvas-to-plugin contract without a codec.
int initCode;
MoviePlayer::Result* __cdecl Init(Player*, MoviePlayer::Result* out, const PString& base, const char* path,
                                  Bitmap::Format format, bool alpha)
{
    Check(!base.node && path && !std::strcmp(path, "clip.avi"), "player Init path and base");
    Record(format);
    Record(alpha);
    out->code = initCode;
    return out;
}
const Size& __cdecl FrameSize(Player*) { static const Size frame{1024, 525}; return frame; }
Bitmap::Format __cdecl Format(Player*) { Record(5); return Bitmap::ARGB; }
void __cdecl Update(Player*, float time) { Record(3); Float(time); }
void __cdecl Lock(Player*) { Record(7); }
void __cdecl Unlock(Player*) { Record(8); }
int __cdecl FrameNumber(Player*) { Record(21); return -1; }
bool __cdecl ColorKey(Player*, unsigned long color, unsigned long mask) { Record(color); Record(mask); return true; }
bool __cdecl Image(Player*, const void*) { Record(10); return false; }
bool __cdecl Pixels(Player*, const void*) { Record(11); return true; }
bool __cdecl Rate(Player*, float rate) { Float(rate); return rate != 0; }
bool __cdecl Seek(Player*, float time) { Float(time); return time != 13; }
float __cdecl Time(Player*) { return 1.25f; }
float __cdecl Length(Player*) { return 7.5f; }
int __cdecl Declaration(Display*, int format)
{
    Check(format == 0x13, "movie vertex format");
    return 0x341;
}
void __cdecl Draw(Display*, int declaration, int primitive, int primitives, const void* vertices, unsigned count)
{
    Check(primitive == 4 && primitives == 2 && count == 4, "movie tile strip");
    Record(declaration);
    Bytes(vertices, 24 * count);
}

struct Lookup : ResourceDatabase {
    Lookup() : ResourceDatabase(PString("MovieTest"), PString(".")) {}
    MovieCanvas* canvas;
    Player* source;
    MovieTextureResource* movie = nullptr;
    const Resource* __cdecl Get(const PString& name, int flags) const override
    {
        Record(flags);
        Bytes(name.Text(), name.Length() + 1);
        if (movie) {
            // Supply a borrowed player at the resource callback, before the optional factory lookup.
            At<Player*>(canvas, 0x7c) = source;
            movie->InlineAddReference();
        }
        return movie;
    }
};

void TestCanvas(HMODULE module, Player& p)
{
    FARPROC slots[22];
    std::memcpy(slots, p.slots, sizeof(slots));
    slots[1] = FARPROC(Init);
    slots[3] = FARPROC(Update);
    slots[4] = FARPROC(FrameSize);
    slots[5] = FARPROC(Format);
    slots[7] = FARPROC(Lock);
    slots[8] = FARPROC(Unlock);
    slots[9] = FARPROC(ColorKey);
    slots[10] = FARPROC(Image);
    slots[11] = FARPROC(Pixels);
    slots[12] = FARPROC(Rate);
    slots[15] = FARPROC(Seek);
    slots[16] = FARPROC(Time);
    slots[17] = FARPROC(Length);
    slots[21] = FARPROC(FrameNumber);
    p.slots = slots;
    OS os("movie-test", "", nullptr, nullptr);
    os.GetOptions()->ProcessRaw("-NullRender -ResourceCaching-");
    Check(!Proc<MoviePlayer*(__cdecl*)(OS*)>(module, "?CreateInstance@MoviePlayer@Jet@@SAPAV12@PAVOS@2@@Z")(&os),
          "no movie plugin configured");
    ResourceSystem resources;
    resources.Init(os.GetOptions());
    auto render = GetModuleHandleA("RenderSystem_7c.dll");
    alignas(void*) unsigned char storage[0xe8]{};
    using KernelCtor = RenderKernel*(__thiscall*)(void*, SceneGraph*, float);
    auto* kernel = Proc<KernelCtor>(render, "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z")(storage, nullptr, 0);
    Check(VCall<bool>(kernel, 0x14, &os, nullptr), "null renderer");
    auto& table = At<FARPROC*>(kernel->GetDisplay(), 0);
    FARPROC displaySlots[152];
    auto* original = table;
    std::memcpy(displaySlots, table, sizeof(displaySlots));
    displaySlots[0xe4 / 4] = FARPROC(Draw);
    displaySlots[0x10c / 4] = FARPROC(Declaration);
    table = displaySlots;
    alignas(void*) unsigned char a[sizeof(MovieCanvas)], b[sizeof(MovieCanvas)], c[sizeof(MovieCanvas)];
    std::memset(a, 0xa6, sizeof(a));
    std::memset(b, 0xee, sizeof(b));
    std::memset(c, 0xcc, sizeof(c));
    using Group = MovieCanvas*(__thiscall*)(void*, LayerGroup*, const PString&, int, bool);
    auto make = Proc<Group>(module, "??0MovieCanvas@Jet@@QAE@PAVLayerGroup@1@ABVPString@1@H_N@Z");
    auto drop = Proc<Destroy>(module, "??1MovieCanvas@Jet@@UAE@XZ");
    const PString name("movie");
    auto* canvas = make(a, nullptr, name, 5, true);
    make(c, nullptr, name, 8, false);
    Check(At<FARPROC*>(a, 0) == Proc<FARPROC*>(module, "??_7MovieCanvas@Jet@@6B@"), "canvas table");
    Bytes(a + 0x3c, 0x45);
    const auto play = Proc<Setter>(module, "?Play@MovieCanvas@Jet@@QAA_NM@Z");
    const auto rate = Proc<Setter>(module, "?SetRate@MovieCanvas@Jet@@QAA_NM@Z");
    const auto pause = Proc<Predicate>(module, "?Pause@MovieCanvas@Jet@@QAA_NXZ");
    const auto playing = Proc<Predicate>(module, "?IsPlaying@MovieCanvas@Jet@@QBA_NXZ");
    const auto paused = Proc<Predicate>(module, "?IsInPause@MovieCanvas@Jet@@QBA_NXZ");
    const auto time = Proc<Getter>(module, "?GetTime@MovieCanvas@Jet@@QBAMXZ");
    const auto length = Proc<Getter>(module, "?GetLength@MovieCanvas@Jet@@QBAMXZ");
    const auto close = Proc<void(__cdecl*)(void*)>(module, "?Close@MovieCanvas@Jet@@QAAXXZ");
    Record(play(a, 0)); Record(pause(a)); Record(rate(a, 1)); Float(time(a)); Float(length(a));
    canvas->Update(0.125f);
    canvas->Render();

    canvas->SetRenderKernel(kernel);
    Proc<void*(__thiscall*)(void*, const PString&, int, bool)>(module, "??0MovieCanvas@Jet@@QAE@ABVPString@1@H_N@Z")(
        b, name, 6, false);
    drop(b);

    Lookup lookup;
    lookup.canvas = canvas;
    lookup.source = &p;
    using Open = bool(__cdecl*)(void*, const ResourceDatabase*, const PString&, unsigned long);
    auto open = Proc<Open>(module, "?Open@MovieCanvas@Jet@@QAA_NPBVResourceDatabase@2@ABVPString@2@K@Z");
    for (const auto* key : {"clip", "clip-Tex.avi", "clip.mOvie", ".movie", "clip.movie.bak"})
        Record(open(canvas, &lookup, PString(key), 3));
    using ResourceCtor = MovieTextureResource*(__thiscall*)(void*, const PString&, const ResourceDatabase*);
    auto create = Proc<ResourceCtor>(module, "??0MovieTextureResource@Jet@@QAE@ABVPString@1@PBVResourceDatabase@1@@Z");
    auto* movie = create(Alloc::New(sizeof(MovieTextureResource)), PString("clip.avi"), nullptr);
    movie->InlineAddReference();
    movie->rate = 1.5f;
    movie->transparentColor = 0x2468;
    movie->transparentMask = 0xffffff;
    lookup.movie = movie;
    initCode = 3;
    Record(open(canvas, &lookup, name, 0));
    Check(!movie->IsLocked(), "failed player Init unlocks movie resource");
    initCode = 0;
    Check(open(canvas, &lookup, name, 13), "open tiled movie");
    Check(At<unsigned>(a, 0x70) == 4 && p.refs == 5 && !movie->IsLocked(), "four retained movie tiles");
    Record(*Proc<unsigned long*>(module, "?uniqueTexId@MovieCanvas@Jet@@1KA"));
    Proc<SetVector>(module, "?SetPosition@MovieCanvas@Jet@@QAAXABVVector2@2@@Z")(a, {-1.375f, .75f});
    Proc<SetVector>(module, "?SetSize@MovieCanvas@Jet@@QAAXABVVector2@2@@Z")(a, {.852f, 1.679f});
    Proc<void(__cdecl*)(void*, float)>(module, "?SetOpacity@MovieCanvas@Jet@@QAAXM@Z")(a, .375f);
    Bytes(a + 0x3c, 0x3c);
    Record(Proc<bool(__cdecl*)(void*, unsigned long, unsigned long)>(module,
           "?SetTransparentColor@MovieCanvas@Jet@@QAA_NKK@Z")(a, 0xabcdef, 0x012345));
    using Alpha = bool(__cdecl*)(void*, const void*);
    Record(Proc<Alpha>(module, "?SetAlphaImage@MovieCanvas@Jet@@QAA_NPBVBitmap@2@@Z")(a, nullptr));
    Record(Proc<Alpha>(module, "?SetAlphaImage@MovieCanvas@Jet@@QAA_NPBVBitmapBaseResource@2@@Z")(a, nullptr));
    Record(rate(a, 0)); Record(rate(a, 2));
    for (float t : {13.0f, 0.0f, -1.0f}) {
        Record(play(a, t)); Record(playing(a)); Record(paused(a));
        Record(pause(a)); Record(playing(a)); Record(paused(a));
    }
    Float(time(a)); Float(length(a));
    canvas->Update(.0625f);
    canvas->Render();
    Check(At<int>(canvas, 0x64) == 0x341, "movie vertex declaration");
    table = original;

    // Layer copies include the intrusive links. Detach both objects before copying.
    canvas->SetParent(nullptr);
    reinterpret_cast<MovieCanvas*>(c)->SetParent(nullptr);
    Proc<void*(__thiscall*)(void*, const void*)>(module, "??0MovieCanvas@Jet@@QAE@ABV01@@Z")(b, a);
    Proc<void*(__thiscall*)(void*, const void*)>(module, "??4MovieCanvas@Jet@@QAEAAV01@ABV01@@Z")(c, a);
    for (auto* object : {a, b, c}) {
        Bytes(object + 0x3c, 0x3c);
        Record(At<MovieTexture**>(object, 0x78)[0]->GetReferenceCount());
        close(object);
        Record(p.refs);
        Record(At<unsigned>(object, 0x74));
        Record(playing(object));
        drop(object);
    }
    Check(p.refs == 1 && movie->GetReferenceCount() == 1, "close releases tile references");
    movie->ReleaseReference();
    // Retail dereferences the null database in Resource::Inactive on this overload.
    if (module == GetModuleHandleA("Render3DFoundation_7c.dll")) {
        canvas = make(a, nullptr, name, 5, true);
        canvas->SetRenderKernel(kernel);
        using OpenPlayer = bool(__cdecl*)(MovieCanvas*, Player*, unsigned long);
        auto openPlayer = Proc<OpenPlayer>(module, "?Open@MovieCanvas@Jet@@QAA_NPAVMoviePlayer@2@K@Z");
        const auto before = trace.size();
        Check(openPlayer(canvas, &p, 3) && p.refs == 5 && At<unsigned>(a, 0x70) == 4,
              "external player retains a tile for each region");
        drop(canvas);
        Check(p.refs == 1, "external player left with its original reference");
        Check(trace.size() == before + 4 && trace[before] == 5 && trace[before + 1] == 5 &&
              trace[before + 2] == 5 && trace[before + 3] == 5, "external player supplies each texture format");
        trace.resize(before);
    }
    Proc<Destroy>(render, "??1RenderKernel@Jet@@UAE@XZ")(kernel);
}

void Run(HMODULE module, const std::string& path)
{
    for (const auto* name : {"?MEDIASUBTYPE_AVI@MovieStream@Jet@@2VUId@2@A", "?MEDIASUBTYPE_QTMOVIE@MovieStream@Jet@@2VUId@2@A",
                             "?MEDIASUBTYPE_MPEG1SYSTEM@MovieStream@Jet@@2VUId@2@A", "?MEDIASUBTYPE_MPEG1VIDEO@MovieStream@Jet@@2VUId@2@A",
                             "?MEDIASUBTYPE_MPEG1VIDEOCD@MovieStream@Jet@@2VUId@2@A", "?uid@MoviePlayer@Jet@@2VUId@2@A"})
        Bytes(Proc<const UId*>(module, name), sizeof(UId));
    auto* results = Proc<const char* const*>(module, "?results@MoviePlayer@Jet@@2QBUResultTable@2@B");
    for (int i = 0; i < 14; ++i) Bytes(results[i], std::strlen(results[i]) + 1);
    Check(!results[14] && !results[15], "result table terminator");
    TestReader(module, path);
    Player player{};
    TestPlayer(module, player);
    TestCanvas(module, player);
    Proc<Destroy>(module, "??_DMoviePlayer@Jet@@IAEXXZ")(&player);
    Check(player.slots == Proc<FARPROC*>(module, "??_7MoviePlayer@Jet@@6B01@@"), "vbase destructor restores player table");
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 2 || !SetDllDirectoryA(argv[1])) return 2;
    const std::string dir = std::string(argv[1]) + "\\";
    const std::string path = dir + "Render3DFoundation_7c.dll";
    auto original = LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str());
    auto local = LoadLibraryA(path.c_str());
    Check(original && local && original != local, "load foundation DLLs");
    Run(original, path);
    auto expected = std::move(trace);
    trace.clear();
    Run(local, path);
    Check(trace.size() == expected.size(), "complete movie trace");
    for (size_t i = 0; i < trace.size(); ++i) {
        if (trace[i] != expected[i]) {
            std::fprintf(stderr, "movie trace mismatch at %zu: local %08x, original %08x\n", i, trace[i], expected[i]);
            return 1;
        }
    }
    std::printf("Movie playback: %u checks, %zu trace values, 0 mismatches\n", checks, trace.size());
    return 0;
}
