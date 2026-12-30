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
using Words = std::vector<unsigned>;

void Check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        std::exit(1);
    }
}

template <class T>
T Proc(HMODULE module, const char* name)
{
    auto proc = GetProcAddress(module, name);
    Check(proc != nullptr, name);
    return reinterpret_cast<T>(proc);
}

unsigned Tag(const char* text)
{
    unsigned word;
    std::memcpy(&word, text, sizeof word);
    return word;
}

unsigned Bits(float value) { return std::bit_cast<unsigned>(value); }

Words Animation(unsigned format)
{
    const bool scaled = format == 102;
    Words w{Tag("JIRF"), 0, Tag("ANIM"), Tag("INFO"), 0, format, 4, Tag("name"), 3, 24, Bits(2)};
    if (scaled) w.insert(w.end(), {14, 4, Tag("xref")});
    w.insert(w.end(), {Tag("EVNT"), 0, 100, 1, 2, 3, 4, Tag("bell"), Tag("SKEL"), 0, 100});
    for (unsigned child : {0U, 1U}) {
        w.insert(w.end(), {Tag("BONE"), 0, 100, 4, Tag(child ? "leaf" : "root")});
        if (scaled) w.push_back(Bits(1.25f + child));
        w.push_back(1 - child);
    }
    for (unsigned i = 0; i < 3; ++i) {
        w.insert(w.end(), {Tag("FRAM"), 0, scaled ? 101U : 100U, i});
        for (unsigned child : {0U, 1U}) {
            w.insert(w.end(), {Bits(0.33f*i), Bits(7.5f*child), Bits(2.31f*i), Bits(0.125f), Bits(-0.2f), 0, Bits(0.97f)});
            if (scaled) w.insert(w.end(), {Bits(1), Bits(2.25f + i), Bits(1)});
        }
    }
    return w;
}

void Load(HMODULE module, const Words& data, int expected, const char* path, Words& trace)
{
    using LoadFile = int*(__cdecl*)(void*, int*, const PString&, MemoryFile&, void*&, float*);
    using SaveFile = int*(__cdecl*)(void*, int*, void*, const PString&);
    alignas(4) unsigned loader[6];
    Proc<void*(__thiscall*)(void*)>(module, "??0AnimationModifierLoader@Jet@@QAE@XZ")(loader);
    MemoryFile stream(data.data(), static_cast<unsigned>(data.size() * 4), false, 0);
    stream.SetName("sample.kin");
    void* anim = loader;
    float version = -1;
    int result = -1;
    Proc<LoadFile>(module, "?Load@AnimationModifierLoader@Jet@@QAA?AV?$ResultClass@$1?results@AnimationModifierLoader@Jet@@2QBUResultTable@2@BW4Results@AnimationModifierLoader@Jet@@@2@ABVPString@2@AAVMemoryFile@2@AAPAVAnimationModifier@2@PAM@Z")(
        loader, &result, PString("requested"), stream, anim, &version);
    Check(result == expected && (anim != nullptr) == !expected, "animation result and ownership");
    trace.insert(trace.end(), {stream.Tell(), Bits(version)});
    trace.insert(trace.end(), loader, loader + 6);
    if (!anim) return;
    for (const char* name : {"?GetTotalTime@AnimationModifier@Jet@@QBAMXZ", "?GetTotalDistance@AnimationModifier@Jet@@QBAMXZ"})
        trace.push_back(Bits(Proc<float(__cdecl*)(void*)>(module, name)(anim)));
    result = -1;
    Proc<SaveFile>(module, "?Save@AnimationModifierLoader@Jet@@QBA?AV?$ResultClass@$1?results@AnimationModifierLoader@Jet@@2QBUResultTable@2@BW4Results@AnimationModifierLoader@Jet@@@2@PBVAnimationModifier@2@ABVPString@2@@Z")(
        loader, &result, anim, PString(path));
    Check(result == 0, "save animation");
    MemoryFile saved;
    Check(!saved.Open(path, 0x10, false, 0).code && saved.Size() >= 12 && !(saved.Size() % 4), "read saved animation");
    auto* bytes = static_cast<const unsigned*>(saved.Data());
    Check(bytes[0] == Tag("JIRF") && bytes[1] == saved.Size() - 8, "JIRF size backpatch");
    trace.insert(trace.end(), bytes, bytes + saved.Size()/4);
    auto table = *static_cast<void***>(anim);
    reinterpret_cast<void*(__thiscall*)(void*, unsigned)>(table[0])(anim, 1);
}

Words Run(HMODULE module, const char* path)
{
    Words trace;
    alignas(ParticleBone) unsigned char storage[sizeof(ParticleBone)];
    Proc<void*(__thiscall*)(void*)>(module, "??0ParticleBone@Jet@@QAE@XZ")(storage);
    auto* bone = reinterpret_cast<ParticleBone*>(storage);
    Check(bone->GetID() == 23 && bone->IsOfType(1) && !bone->IsOfType(2), "bone type slots");
    using SetVector = void(__cdecl*)(void*, const Vector3&);
    Proc<SetVector>(module, "?SetFramePosition@ParticleBone@Jet@@QAAXABVVector3@2@@Z")(bone, {0.0031f, 4.2f, -7.35f});
    trace.push_back(Bits(Proc<float(__cdecl*)(void*)>(module, "?GetFrameDistance@ParticleBone@Jet@@QBAMXZ")(bone)));
    Proc<void(__cdecl*)(void*, const Quaternion&)>(module, "?SetFrameOrientation@ParticleBone@Jet@@QAAXABVQuaternion@2@@Z")(
        bone, {-0.21f, 0.351f, 0.101f, 0.879f});
    for (float x : {1.f, -0.5f, 0.0007f, 450.25f}) {
        Proc<SetVector>(module, "?SetGeometryScale@ParticleBone@Jet@@QAAXABVVector3@2@@Z")(bone, {x, 1, 1});
        trace.push_back(Proc<bool(__cdecl*)(void*)>(module, "?IsScaleIdentity@ParticleBone@Jet@@QBA_NXZ")(bone));
        Vector3 p{x, 2, -3};
        Quaternion q{x, 0.77f, 0.52f, 0.25f};
        Proc<void(__cdecl*)(void*, Vector3&)>(module, "?ConvertToParent@ParticleBone@Jet@@QAAXAAVVector3@2@@Z")(bone, p);
        Proc<void(__cdecl*)(void*, Quaternion&)>(module, "?ConvertToParent@ParticleBone@Jet@@QAAXAAVQuaternion@2@@Z")(bone, q);
        trace.insert(trace.end(), {Bits(p.x), Bits(p.y), Bits(p.z), Bits(q.x), Bits(q.y), Bits(q.z), Bits(q.w)});
    }
    Proc<void(__thiscall*)(void*)>(module, "??1ParticleBone@Jet@@UAE@XZ")(bone);
    Load(module, {Tag("JIRF"), 4, Tag("MESH")}, 3, path, trace);
    const auto* results = Proc<const char* const*>(module, "?results@AnimationModifierLoader@Jet@@2QBUResultTable@2@B");
    Check(!std::strcmp(results[10], "RES_BONE_LIST_READ_ERROR") && !results[12] && !results[13], "loader result table");
    for (const char* type : {"AnimationResource", "AnimationTxtResource"}) {
        const auto tableName = std::string("??_7") + type + "@Jet@@6B@";
        const auto loadName = std::string("?Load@") + type +
            "@Jet@@MAA?AV?$ResultClass@$1?results@Resource@Jet@@2QBUResultTable@2@BW4Results@Resource@Jet@@@2@PBD@Z";
        const auto* table = Proc<FARPROC*>(module, tableName.c_str());
        Check(table[10] == Proc<FARPROC>(module, loadName.c_str()), "resource load slot");
        Check(table[16] == Proc<FARPROC>(module, "?CalculateDataSize@AnimationResource@Jet@@MBAIXZ"), "size slot");
    }
    Load(module, Animation(103), 4, path, trace);
    auto bad = Animation(102);
    bad[8] = 0;
    Load(module, bad, 5, path, trace);
    bad = Animation(102);
    bad[25] = Tag("FAIL");
    Load(module, bad, 6, path, trace);
    for (unsigned version : {20U, 50U, 101U, 102U}) Load(module, Animation(version), 0, path, trace);
    return trace;
}
}  // namespace

int main(int argc, char** argv)
{
    Check(argc > 1 && SetDllDirectoryA(argv[1]), "fixture directory");
    const std::string dir = std::string(argv[1]) + "\\";
    auto original = LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str());
    auto local = LoadLibraryA((dir + "Render3DFoundation_7c.dll").c_str());
    Check(original && local && original != local, "load both modules");
    char path[MAX_PATH];
    Check(GetTempFileNameA(argv[1], "anm", 0, path) != 0, "private animation file");
    const Words expected = Run(original, path);
    const Words actual = Run(local, path);
    DeleteFileA(path);
    Check(expected.size() == actual.size(), "trace length");
    for (size_t i = 0; i < expected.size(); ++i) {
        if (expected[i] != actual[i]) {
            std::fprintf(stderr, "word %zu: expected %08x, got %08x\n", i, expected[i], actual[i]);
            return 1;
        }
    }
    std::printf("Animation files and ParticleBone: %zu words compared\n", actual.size());
    return 0;
}
