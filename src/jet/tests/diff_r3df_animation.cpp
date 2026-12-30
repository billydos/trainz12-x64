#include "../graphics/Render3DFoundation_7c/AnimationFiles.h"
#include "../graphics/Render3DFoundation_7c/Animator.h"
#include "../graphics/Render3DFoundation_7c/ParticleBone.h"

#include <windows.h>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace Jet;
using Anim = AnimationModifier;
using Bone = Anim::BoneData;
using Event = AnimationEvent;
using U = unsigned long;
using Dtor = void(__thiscall*)(void*);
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

std::vector<unsigned> reference;
unsigned cursor;
bool compare;
void Record(unsigned value, const char* label)
{
    if (!compare) reference.push_back(value);
    else {
        if (cursor >= reference.size() || reference[cursor] != value) {
            std::fprintf(stderr, "Mismatch %s at sample %u: %#x vs %#x\n", label, cursor, value,
                         cursor < reference.size() ? reference[cursor] : 0);
            std::exit(1);
        }
        ++cursor;
    }
}
void Bytes(const void* data, unsigned size, const char* label)
{
    for (unsigned i = 0; i < size; ++i) Record(static_cast<const unsigned char*>(data)[i], label);
}
template<class T> void Bits(const T& value, const char* label) { Bytes(&value, sizeof(value), label); }
template<class T> struct Storage {
    alignas(T) unsigned char data[sizeof(T)];
    unsigned guard = 0xa57c1234;
    Storage() { std::memset(data, 0xa5, sizeof data); }
    ~Storage() { Check(guard == 0xa57c1234, "storage guard"); }
};

// Ordinals are part of the 61388 contract. Struct returns have an explicit buffer after this.
struct Api {
    HMODULE dll;
    HMODULE original;
    template<class T> T Get(unsigned ordinal) const
    {
        auto address = GetProcAddress(dll, MAKEINTRESOURCEA(ordinal));
        Check(address && (!original || address != GetProcAddress(original, MAKEINTRESOURCEA(ordinal))), "local export");
        return reinterpret_cast<T>(address);
    }
    Anim*(__thiscall* make)(void*, const PString&, float) = Get<decltype(make)>(5);
    Dtor destroy = Get<Dtor>(89);
    void(__cdecl* setFlags)(Anim*, U) = Get<decltype(setFlags)>(879);
    void(__cdecl* setSpeed)(Anim*, float) = Get<decltype(setSpeed)>(936);
    void(__cdecl* setProgress)(Anim*, float) = Get<decltype(setProgress)>(917);
    void(__cdecl* setEnd)(Anim*, float) = Get<decltype(setEnd)>(918);
    void(__cdecl* setFrame)(Anim*, U) = Get<decltype(setFrame)>(870);
    void(__cdecl* setCount)(Anim*, U) = Get<decltype(setCount)>(942);
    void(__cdecl* setRate)(Anim*, float) = Get<decltype(setRate)>(872);
    void(__cdecl* setTime)(Anim*, float) = Get<decltype(setTime)>(943);
    void(__cdecl* setDistance)(Anim*, float) = Get<decltype(setDistance)>(941);
    double(__cdecl* current)(const Anim*) = Get<decltype(current)>(429);
    double(__cdecl* speed)(const Anim*) = Get<decltype(speed)>(622);
    double(__cdecl* cycle)(const Anim*) = Get<decltype(cycle)>(431);
    U(__cdecl* first)(const Anim*) = Get<decltype(first)>(458);
    U(__cdecl* final)(const Anim*) = Get<decltype(final)>(457);
    U(__cdecl* next)(const Anim*, U) = Get<decltype(next)>(539);
    U(__cdecl* previous)(const Anim*, U) = Get<decltype(previous)>(583);
    Event*(__thiscall* makeEvent)(void*, const PString&, U, U, Anim*) = Get<decltype(makeEvent)>(2);
    const Event*(__cdecl* events)(const Anim*) = Get<decltype(events)>(448);
    U(__cdecl* count)(const Anim*) = Get<decltype(count)>(451);
    void(__cdecl* addEvent)(Anim*, const Event&) = Get<decltype(addEvent)>(237);
    void(__cdecl* addObserver)(Anim*, void*) = Get<decltype(addObserver)>(242);
    int*(__cdecl* removeObserver)(Anim*, int*, void*) = Get<decltype(removeObserver)>(824);
    void(__cdecl* interpolate)(Anim*, const Quaternion&, const Quaternion&, Quaternion&, float) = Get<decltype(interpolate)>(705);

    Anim* Make(void* memory, const PString& name) const
    {
        Anim* a = make(memory, name, 0.25f);
        Check(*reinterpret_cast<void**>(a) == Get<void*>(170), "animation vtable");
        setCount(a, 9);
        setRate(a, 6.25f);
        setTime(a, 1.28f);
        setDistance(a, 4.375f);
        Get<void(__cdecl*)(Anim*, U)>(947)(a, 3);
        return a;
    }
    void State(Anim* a) const
    {
        auto* raw = reinterpret_cast<unsigned char*>(a);
        Record(raw[0x10] & 1, "complete");
        static constexpr const char* labels[] = {
            "event count", "flags", "influence", "influence limit", "fade in", "fade out",
            "progress", "progress end", "playing", "elapsed", "speed", "previous", "from",
            "to", "fraction", "total frames", "time", "distance", "rate", "unit type"
        };
        for (unsigned i = 0; i < 20; ++i) {
            unsigned bits;
            std::memcpy(&bits, raw + 0x34 + i * 4, sizeof bits);
            Record(i == 8 ? bits & 0xff : bits, labels[i]);
        }
        Record(raw[0x84] & 7, "ownership and frame bits");
        Bits(current(a), "unrounded frame");
        Bits(speed(a), "unrounded speed");
        Bits(cycle(a), "unrounded cycle time");
        Record(first(a), "first frame");
        Record(final(a), "final frame");
        Record(next(a, final(a)), "next at boundary");
        Record(previous(a, first(a)), "previous at boundary");
    }
};

struct Listener {
    virtual ~Listener() = default;
    virtual void __cdecl EventReceived(const Event& event)
    {
        Record(id, "observer order");
        const auto type = api->Get<U(__cdecl*)(const Event*)>(642)(&event);
        Record(type, "event type");
        Record(api->Get<U(__cdecl*)(const Event*)>(466)(&event), "event frame");
        if (remove) {
            int code;
            api->removeObserver(animation, &code, remove);
            Record(code, "observer removed during dispatch");
            remove = nullptr;
        }
    }
    virtual void __cdecl Destroyed() { animator = nullptr; Record(id, "animator destroyed"); }
    Animator* animator = nullptr;
    const Api* api;
    Anim* animation;
    Listener* remove = nullptr;
    unsigned id;
};

void Playback(const Api& api, const PString& name)
{
    for (U flags : {0u, 1u, 2u, 3u, 0x40u, 0x80u, 0x100u, 0x200u, 0x240u, 0x20u, 0x23u}) {
        Storage<Anim> storage;
        auto* a = api.Make(storage.data, name);
        api.setFlags(a, flags);
        a->SetInfluenceInTime(name, 0.125f);
        a->SetInfluenceOutTime(name, 0.25f);
        if (flags & 2) a->SetInfluenceLimit(name, 0.35f);
        for (auto v : {0.0f, -0.75f, 10000.0f, 2.7f}) {
            api.setSpeed(a, v);
            api.State(a);
        }
        for (U frame : {1u, 4u, 7u, 99u}) {
            api.setFrame(a, frame);
            api.setEnd(a, 0.713f);
            api.State(a);
        }
        api.setProgress(a, flags & 2 ? 0.95f : 0.04f);
        api.setEnd(a, flags & 2 ? 0.2f : 0.85f);
        api.setSpeed(a, 1.125f);
        for (auto dt : {0.0f, 0.03125f, 0.1f, 0.35f, 0.65f, 0.3f, 0.01f, 15.0f}) {
            const int result = a->Update(dt).code;
            Record(result, "modifier update");
            api.State(a);
            if (result == 3) break;
        }
        api.setSpeed(a, 0);
        api.Get<void(__cdecl*)(Anim*, float)>(919)(a, 0.625f);
        Record(a->Update(0).code, "deferred seek");
        api.State(a);
        Storage<Anim> copied;
        auto* copy = api.Get<Anim*(__thiscall*)(void*, const Anim*)>(4)(copied.data, a);
        api.State(copy);
        api.Get<void(__cdecl*)(Anim*, U, bool)>(877)(a, 2, !(flags & 2));
        api.Get<Anim*(__thiscall*)(Anim*, const Anim*)>(133)(copy, a);
        api.State(copy);
        api.destroy(copy);
        api.destroy(a);
    }
}

void Events(const Api& api, const PString& name)
{
    Storage<Anim> storage;
    auto* a = api.Make(storage.data, name);
    Storage<Event> item;
    auto* event = api.makeEvent(item.data, name, 3, 5, nullptr);
    for (U frame : {5u, 1u, 5u, 7u, 3u}) {
        api.Get<void(__cdecl*)(Event*, U)>(883)(event, frame);
        api.addEvent(a, *event);
    }
    Check(api.count(a) == 4, "duplicate event suppressed");
    api.Get<void(__cdecl*)(Event*, U)>(883)(event, 4);
    api.Get<void(__cdecl*)(Anim*, int, const Event&)>(771)(a, 1, *event);
    api.Get<void(__cdecl*)(Anim*, int)>(341)(a, 2);
    auto* instance = api.Get<Anim*(__cdecl*)(Anim*, U)>(319)(a, 1);
    Check(api.count(instance) == 3 && api.events(instance) != api.events(a), "independent event array");
    for (U i = 0; i < api.count(instance); ++i) {
        const Event* value = &api.events(instance)[i];
        Check(api.Get<const Anim*(__cdecl*)(const Event*)>(388)(value) == instance, "event rebound");
        Record(api.Get<U(__cdecl*)(const Event*)>(466)(value), "sorted event frame");
    }
    Listener listeners[15];
    for (unsigned i = 0; i < 15; ++i) {
        auto& l = listeners[i];
        l.api = &api;
        l.animation = instance;
        l.id = i;
        api.addObserver(instance, &l);
    }
    api.addObserver(instance, &listeners[14]);
    listeners[14].remove = &listeners[0];
    listeners[13].remove = &listeners[13];
    api.setSpeed(instance, 1);
    Record(instance->Update(2.5f).code, "multiple loops");
    api.setFlags(instance, 3);
    Record(instance->Update(1.0f).code, "reverse loop");
    instance->SetComplete(true);
    Record(instance->Update(0).code, "completed animation");
    int code;
    api.removeObserver(instance, &code, &listeners[0]);
    Check(code == 2, "removed observer absent");
    delete instance;
    api.Get<Dtor>(88)(event);
    api.destroy(a);
}

void Frames(const Api& api, const PString& name)
{
    Storage<Anim> storage;
    auto* a = api.Make(storage.data, name);
    const Quaternion q{0.25f, 0.125f, -0.375f, 0.875f};
    for (auto r : {q, Quaternion{0, 0, 0, 1}, Quaternion{-0.4f, 0.2f, 0.65f, -0.6f}}) {
        for (int i = -3; i <= 20; ++i) {
            Quaternion out = r;
            api.interpolate(a, q, out, out, i / 17.0f);
            Bits(out, "slerp into second operand");
        }
    }
    auto* bones = ::new (Alloc::New(sizeof(Anim::BoneArray))) Anim::BoneArray;
    Bone* root = nullptr;
    for (int i = 0; i < 2; ++i) {
        auto* b = api.Get<Bone*(__thiscall*)(void*)>(18)(Alloc::New(sizeof(Bone)));
        b->name = i ? PString("b.child") : name;
        b->frames = static_cast<Anim::Frame*>(Alloc::New(9 * sizeof(Anim::Frame)));
        if (!i) b->scales = static_cast<Vector3*>(Alloc::New(9 * sizeof(Vector3)));
        for (int j = 0; j < 9; ++j) {
            b->frames[j] = {{j * 0.6f, j * -0.3f, float(i + j)}, j % 2 ? q : Quaternion{0, 0, 0, 1}};
            if (!i) b->scales[j] = {j * 0.7f, j * 0.2f, 1};
        }
        if (root) { b->parent = root; root->children.Add(b); }
        else root = b;
        bones->Add(b);
    }
    api.Get<void(__cdecl*)(Anim*, Anim::BoneArray*)>(864)(a, bones);
    DynamicArray<PString> names;
    a->EnumerateBones(names);
    Check(names.Count() == 2 && *names.First() == name, "hierarchy order");
    Record(a->GetMemorySize(), "scaled memory footprint");
    api.Get<void(__cdecl*)(Anim*)>(765)(a);
    Bytes((*bones->Last())->frames, 9 * sizeof(Anim::Frame), "child relative frame");
    Storage<ParticleBone> particle;
    auto* p = api.Get<ParticleBone*(__thiscall*)(void*)>(53)(particle.data);
    p->SetName(name);
    api.Get<void(__cdecl*)(ParticleBone*, const Vector3&)>(885)(p, {0.85f, -0.35f, 0.75f});
    api.Get<void(__cdecl*)(ParticleBone*, const Quaternion&)>(884)(p, q);
    for (int local = 0; local < 2; ++local) {
        if (local) {
            auto convert = api.Get<bool(__cdecl*)(Anim*, Particle*)>(767);
            Check(convert(a, p) && !convert(a, p), "local frame converted once");
            Bytes(root->frames, 9 * sizeof(Anim::Frame), "local frames");
        }
        for (U flags : {0u, 4u, 8u, 16u, 31u}) {
            api.setFlags(a, flags);
            for (float weight : {1.0f, 0.25f, 0.75f}) {
                api.setProgress(a, 0.39f + weight / 4);
                a->UpdateBone(name, p, 0.1f, true, weight);
                Bits(p->GetPosition(), "blended position");
                Bits(p->GetOrientation(), "blended orientation");
                Bits(api.Get<const Vector3&(__cdecl*)(ParticleBone*)>(473)(p), "geometry scale");
            }
        }
    }
    api.Get<Dtor>(113)(p);
    api.destroy(a);
}

struct Database : ResourceDatabase {
    Database() : ResourceDatabase(PString("animation-test")) {}
    AnimationResource* resource = nullptr;
    const Resource* __cdecl Get(const PString& name, int flags) const override
    {
        Check(flags == 0, "animation lookup flags");
        if (name != resource->GetName()) return nullptr;
        resource->InlineAddReference();
        return resource;
    }
};

void Channels(const Api& api, const PString& name, HMODULE resources)
{
    Database db;
    Storage<AnimationResource> asset;
    auto* r = api.Get<AnimationResource*(__thiscall*)(void*, const PString&, const ResourceDatabase*)>(10)(asset.data, name, &db);
    db.resource = r;
    auto* prototype = api.Make(Alloc::New(sizeof(Anim)), name);
    std::memcpy(asset.data + sizeof(Resource), &prototype, sizeof(prototype));
    auto status = reinterpret_cast<void(__thiscall*)(Resource*, Resource::ResStatus)>(
        GetProcAddress(resources, "?SetStatus@Resource@Jet@@ABEXW4ResStatus@12@@Z"));
    Check(status != nullptr, "resource status");
    status(r, Resource::STATUS_AVAILABLE);
    Particle parent, bone;
    bone.SetName(name);
    parent.Add(&bone);
    {
        SkeletonModifier skeleton(&parent, 0.5f);
        Storage<Animator> storage;
        auto* animator = api.Get<Animator*(__thiscall*)(void*, Display*, const ResourceDatabase*, SkeletonModifier*)>(14)(
            storage.data, nullptr, &db, &skeleton);
        Check(*reinterpret_cast<void**>(animator) == api.Get<void*>(174), "animator vtable");
        Storage<AnimationObserver> observer;
        auto* o = api.Get<AnimationObserver*(__thiscall*)(void*)>(8)(observer.data);
        animator->AddObserver(o);
        Check(api.Get<Animator*(__cdecl*)(void*)>(390)(o) == animator, "observer registration");
        auto add = api.Get<int*(__cdecl*)(Animator*, int*, Anim**, const PString&, const PString&, U,
                                          float, float, float, float, float, float)>(228);
        Anim* instance = nullptr;
        int result;
        add(animator, &result, &instance, name, name, 2, 0.8f, 0.1f, 0.65f, 0.3f, 0.4f, 0.9f);
        Check(!result && instance, "add by progress");
        api.State(instance);
        Anim* found = nullptr;
        api.Get<int*(__cdecl*)(Animator*, int*, Anim**, const PString&)>(385)(animator, &result, &found, name);
        Check(!result && found == instance, "lookup by name");
        api.Get<int*(__cdecl*)(Animator*, int*, const PString&, U)>(880)(animator, &result, name, 0x20);
        Check(!result, "change animation flags");
        api.Get<int*(__cdecl*)(Animator*, int*, const PString&, float)>(937)(animator, &result, name, 3.125f);
        float speed = -1;
        api.Get<int*(__cdecl*)(Animator*, int*, const PString&, float&)>(623)(animator, &result, name, speed);
        Bits(speed, "animator single-precision speed");
        api.Get<Dtor>(90)(o);
        Check(animator->RemoveObserver(o).code == 4, "observer unregisters on destruction");
        Anim* newest = nullptr;
        add(animator, &result, &newest, name, name, 1, 0.6f, 0.5f, 1, 0.3f, 0.4f, 0.9f);
        api.Get<int*(__cdecl*)(Animator*, int*, Anim**, const PString&)>(385)(animator, &result, &found, name);
        Check(!result && found == newest, "newest animation wins lookup");
        api.Get<int*(__cdecl*)(Animator*, int*, const Anim*)>(817)(animator, &result, newest);
        Check(!result, "remove by pointer");
        skeleton.Remove(newest);
        delete newest;
        api.Get<int*(__cdecl*)(Animator*, int*, const PString&)>(816)(animator, &result, name);
        Check(!result, "remove by name");
        api.State(instance);
        skeleton.Remove(instance);
        delete instance;
        add(animator, &result, &instance, name, name, 0, 0.8f, 0.25f, 0.65f, 0.3f, 0.4f, 0.9f);
        Check(!result && r->IsLocked(), "active instance for animator destruction");
        api.Get<Dtor>(93)(animator);
        Check(!r->IsLocked(), "active animation released by destructor");
    }
    {
        SkeletonModifier skeleton(&parent, 0.5f);
        Storage<AnimatorChannels> channels;
        auto* c = api.Get<AnimatorChannels*(__thiscall*)(void*, Display*, const ResourceDatabase*, SkeletonModifier*)>(16)(
            channels.data, nullptr, &db, &skeleton);
        Check(*reinterpret_cast<void**>(c) == api.Get<void*>(175), "channel vtable");
        Listener listener;
        listener.api = &api;
        listener.id = 42;
        c->AddObserver(reinterpret_cast<AnimationObserver*>(&listener));
        Check(listener.animator == c, "observer bound");
        api.Get<void(__thiscall*)(AnimatorChannels*, float, float)>(854)(c, 0.35f, 0.625f);
        auto add = api.Get<int*(__cdecl*)(Animator*, int*, Anim**, const PString&, U, float, int, int, float, float, float)>(229);
        Anim* instance = nullptr;
        int result;
        add(c, &result, &instance, PString("missing"), 1, 1, 2, 6, 0.2f, 0.5f, 0.8f);
        Check(result == 3 && !instance, "missing resource");
        add(c, &result, &instance, name, 1, 1, 2, 6, 0.2f, 0.5f, 0.8f);
        Check(!result && instance && r->IsLocked() && r->GetReferenceCount() == 1, "resource instance acquired");
        listener.animation = instance;
        api.State(instance);
        Bits(instance->GetPriority(), "channel priority");
        Bits(instance->GetInfluenceLimit(name), "channel influence");
        Anim* primary = nullptr;
        api.Get<int*(__cdecl*)(Animator*, int*, Anim**)>(584)(c, &result, &primary);
        Record(result, "primary result");
        Record(primary == instance, "primary root match");
        auto change = api.Get<int*(__cdecl*)(Animator*, int*, U, float)>(938);
        for (U allowed : {0u, 3u}) {
            change(c, &result, allowed, 0.375f);
            Record(result, "bulk speed result");
            api.State(instance);
        }
        DynamicArray<PString> names;
        names.Add(PString("stale"));
        api.Get<void(__thiscall*)(Animator*, DynamicArray<PString>&)>(389)(c, names);
        Check(names.Count() == 1 && *names.First() == name, "active name enumeration");
        api.Get<void(__thiscall*)(AnimatorChannels*, float)>(343)(c, 0.35f);
        Record(instance->Update(0).code, "channel completion");
        api.Get<void(__thiscall*)(Animator*, DynamicArray<PString>&)>(389)(c, names);
        Check(!names.Count(), "maintenance observer removed completed channel");
        skeleton.Remove(instance);
        delete instance;
        api.Get<Dtor>(94)(c);
        Check(!listener.animator, "observer disconnected");
    }
    parent.Remove(&bone);
    Check(!r->IsLocked() && !r->GetReferenceCount(), "balanced animation resource");
    status(r, Resource::STATUS_READY);
    api.Get<Dtor>(91)(r);
}

void Run(const Api& api, HMODULE resources)
{
    const PString name("b.root");
    Check(name.node != nullptr, "interned animation name");
    const auto refs = name.node->refs;
    Playback(api, name);
    unsigned short saved;
    __asm fnstcw saved
    const unsigned short single = saved & ~0x300;
    __asm fldcw single
    Playback(api, name);
    __asm fldcw saved
    Events(api, name);
    Frames(api, name);
    Channels(api, name, resources);
    Check(refs == name.node->refs, "animation name references");
}
}  // namespace

int main(int argc, char** argv)
{
    if (argc != 2 || !SetDllDirectoryA(argv[1])) return 2;
    const auto dir = std::string(argv[1]) + "\\";
    auto original = LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str());
    auto local = LoadLibraryA((dir + "Render3DFoundation_7c.dll").c_str());
    auto resources = GetModuleHandleA("KernelResource_7c.dll");
    Check(original && local && local != original && resources, "fixture modules");
    ResourceSystem system;
    for (auto name : {"?InitRS@Resource@Jet@@CAXPAVResourceSystem@2@@Z", "?InitRS@ResourceDatabase@Jet@@CAXPAVResourceSystem@2@@Z"}) {
        auto init = reinterpret_cast<void(__cdecl*)(ResourceSystem*)>(GetProcAddress(resources, name));
        Check(init != nullptr, name);
        init(&system);
    }
    Run({original, nullptr}, resources);
    compare = true;
    Run({local, original}, resources);
    Check(cursor == reference.size(), "complete trace");
    std::printf("Animation: %u checks, %u samples, 0 mismatches\n", checks, cursor);
}
