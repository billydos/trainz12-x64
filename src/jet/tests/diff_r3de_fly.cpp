#include "../graphics/Render3DExtension_7c/FlyThrough.h"

#include <jet/Config.h>

#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>

namespace {

using Jet::ConfigData;
using Jet::ConfigParser;
using Jet::FlyThrough;
using Jet::Quaternion;
using Jet::Spline;
using Jet::SplineDefinition;
using Jet::Vector3;

unsigned checks;
unsigned sample;

void Check(bool condition, const char* label)
{
    ++checks;
    if (!condition) {
        std::fprintf(stderr, "FlyThrough: %s (check %u, sample %u)\n", label, checks, sample);
        std::exit(1);
    }
}

bool InModule(HMODULE module, FARPROC address)
{
    MEMORY_BASIC_INFORMATION info{};
    return VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) &&
           info.AllocationBase == module;
}

template <class Function>
Function Proc(HMODULE module, const char* name)
{
    const FARPROC address = GetProcAddress(module, name);
    Check(address && InModule(module, address), name);
    return reinterpret_cast<Function>(address);
}

const FARPROC* Table(const void* object)
{
    const FARPROC* table;
    std::memcpy(&table, object, sizeof(table));
    return table;
}

template <class Value>
bool SameBits(const Value& left, const Value& right)
{
    return std::memcmp(&left, &right, sizeof(Value)) == 0;
}

struct Core {
    HMODULE module = GetModuleHandleA("Render3DCore_7c.dll");
    FARPROC create = Proc<FARPROC>(module, "?CreateSpline@SplineDefinition@Jet@@UAAPAVSpline@2@XZ");
    FARPROC ratio = Proc<FARPROC>(module, "?GetRatio@SplineSegment@Jet@@UBAMMMMI@Z");
    FARPROC length = Proc<FARPROC>(module, "?GetLength@SplineSegment@Jet@@UBAMMMI@Z");
    using SetType = void(__cdecl*)(SplineDefinition*, SplineDefinition::SplineType);
    using Parameters = void(__cdecl*)(SplineDefinition*, bool, float, float, float);
    using Add = void(__cdecl*)(SplineDefinition*, const Vector3&);
    SetType setType = Proc<SetType>(module, "?SetType@SplineDefinition@Jet@@QAAXW4SplineType@12@@Z");
    Parameters parameters = Proc<Parameters>(module, "?SetParameters@SplineDefinition@Jet@@QAAX_NMMM@Z");
    Add add = Proc<Add>(module, "?AddPoint@SplineDefinition@Jet@@QAAXABVVector3@2@@Z");

    void Configure(SplineDefinition& definition, SplineDefinition::SplineType type) const
    {
        Check(Table(&definition)[1] == create, "SplineDefinition slot 1");
        setType(&definition, type);
        parameters(&definition, false, 0.25f, 0.0f, 0.0f);
    }

    void CheckSpline(const Spline* spline, unsigned count) const
    {
        Check(spline && spline->segments.Count() == count, "segment count");
        Check(InModule(module, Table(spline)[0]), "Spline deleting destructor owner");
        for (auto iter = spline->segments.First(); iter.node; ++iter) {
            const auto table = Table(*iter);
            Check(table[2] == ratio && table[3] == length, "SplineSegment slots 2/3");
        }
    }
};

template <class Result, class... Args>
using Method = Result(__cdecl*)(FlyThrough*, Args...);

struct Flight {
    HMODULE module;
    using Construct = void(__thiscall*)(FlyThrough*);
    using Copy = void(__thiscall*)(FlyThrough*, const FlyThrough&);
    using Assign = FlyThrough&(__thiscall*)(FlyThrough*, const FlyThrough&);
    using Destroy = void(__thiscall*)(FlyThrough*);
    using Deleting = void*(__thiscall*)(FlyThrough*, unsigned);
    using Definition = Method<SplineDefinition&, int>;
    using Query = Method<const Spline*, int>;
    using Load = Method<bool, Jet::ResourceDatabase*, const ConfigData&>;
    using Point = Method<void, const Vector3&, const Vector3&>;
    using Next = Method<bool, float, Vector3&, Quaternion&>;

    Construct construct = Proc<Construct>(module, "??0FlyThrough@Jet@@QAE@XZ");
    Copy copy = Proc<Copy>(module, "??0FlyThrough@Jet@@QAE@ABV01@@Z");
    Assign assign = Proc<Assign>(module, "??4FlyThrough@Jet@@QAEAAV01@ABV01@@Z");
    Destroy destroy = Proc<Destroy>(module, "??1FlyThrough@Jet@@UAE@XZ");
    const FARPROC* table = Proc<const FARPROC*>(module, "??_7FlyThrough@Jet@@6B@");
    Load load = Proc<Load>(module, "?LoadConfigData@FlyThrough@Jet@@QAA_NPAVResourceDatabase@2@ABVConfigData@2@@Z");
    Definition path = Proc<Definition>(module, "?GetPathSplineDefinition@FlyThrough@Jet@@QAAAAVSplineDefinition@2@H@Z");
    Definition look = Proc<Definition>(module, "?GetLookAtSplineDefinition@FlyThrough@Jet@@QAAAAVSplineDefinition@2@H@Z");
    Query spline = Proc<Query>(module, "?GetSpline@FlyThrough@Jet@@QAAPBVSpline@2@H@Z");
    Query target = Proc<Query>(module, "?GetLookAtSpline@FlyThrough@Jet@@QAAPBVSpline@2@H@Z");
    Method<float, int> speed = Proc<Method<float, int>>(module, "?GetSpeed@FlyThrough@Jet@@QAAMH@Z");
    Method<bool> loop = Proc<Method<bool>>(module, "?GetLoopingFlag@FlyThrough@Jet@@QAA_NXZ");
    Method<void, bool> setLoop = Proc<Method<void, bool>>(module, "?SetLoopingFlag@FlyThrough@Jet@@QAAX_N@Z");
    Method<bool> init = Proc<Method<bool>>(module, "?InitSplines@FlyThrough@Jet@@QAA_NXZ");
    Method<void> reset = Proc<Method<void>>(module, "?Reset@FlyThrough@Jet@@QAAXXZ");
    Method<void> clear = Proc<Method<void>>(module, "?ResetPointArrays@FlyThrough@Jet@@IAAXXZ");
    Point add = Proc<Point>(module, "?AddPoint@FlyThrough@Jet@@QAAXABVVector3@2@0@Z");
    Next next = Proc<Next>(module, "?GetNextPoint@FlyThrough@Jet@@QAA_NMAAVVector3@2@AAVQuaternion@2@@Z");

    alignas(FlyThrough) unsigned char storage[sizeof(FlyThrough)];
    FlyThrough* self = reinterpret_cast<FlyThrough*>(storage);

    explicit Flight(HMODULE image) : module(image)
    {
        std::memset(storage, 0xcd, sizeof(storage));
        construct(self);
        Check(Table(self) == table && InModule(module, table[0]), "live FlyThrough slot 0");
        Check(loop(self) && speed(self, -1) == 0.0f && self->segmentLength == 10.0f, "constructor defaults");
        Check(!spline(self, 0) && !target(self, 0), "empty spline queries");
    }

    ~Flight()
    {
        Check(Table(self) == table, "destructor vptr");
        Check(reinterpret_cast<Deleting>(table[0])(self, 0) == self, "slot 0 destructor return");
    }

    void Append(std::string text, unsigned expected)
    {
        const HMODULE standard = GetModuleHandleA("KernelStandard_7c.dll");
        using ParserCtor = void(__thiscall*)(ConfigParser*);
        using Parse = ConfigParser::Result*(__cdecl*)(ConfigParser*, ConfigParser::Result*, const char*, void*, unsigned);
        alignas(ConfigParser) unsigned char bytes[sizeof(ConfigParser)];
        auto* parser = reinterpret_cast<ConfigParser*>(bytes);
        Proc<ParserCtor>(standard, "??0ConfigParser@Jet@@QAE@XZ")(parser);
        const Parse parse = Proc<Parse>(standard, "?Parse@ConfigParser@Jet@@QAA?AV?$ResultClass@$1?results@ConfigParser"
            "@Jet@@2QBUResultTable@2@BW4Results@ConfigParser@Jet@@@2@PBDPAXI@Z");
        ConfigParser::Result result(-1);
        parse(parser, &result, "fly.txt", text.data(), static_cast<unsigned>(text.size()));
        Check(result.code == 0 && parser->RootPtr(), "in-memory config");
        Check(!load(self, nullptr, parser->Root()), "missing spline key");
        Proc<void(__thiscall*)(ConfigParser*)>(standard, "??1ConfigParser@Jet@@UAE@XZ")(parser);
        Check(self->paths.Count() == expected, "path retained on load failure");
    }

    void Prepare(const Core& core)
    {
        Append("version 1.00\r\nFlyThrough { Loop = 0; }\r\n", 0);
        Check(!loop(self), "loop without paths");
        Append("version 1.00\r\nFlyThrough { Path { Speed = 1.0; } }\r\n", 1);
        Check(loop(self) && self->paths.Size() == 128, "default loop and array growth");
        auto& route = path(self, 0);
        auto& aim = look(self, 0);
        Check(&route == &self->paths[0]->pathDefinition && &aim == &self->paths[0]->lookAtDefinition,
              "embedded path and look-at definitions");
        core.Configure(route, SplineDefinition::Cardinal);
        core.Configure(aim, SplineDefinition::Cardinal);
        Check(!init(self) && !spline(self, 0) && !target(self, 0), "empty definitions");
        for (int index = 0; index < 16; ++index) {
            const float coord = static_cast<float>(index);
            core.add(&route, Vector3(coord, 0.0f, 0.0f));
            if (index < 15)
                core.add(&aim, Vector3(coord + 1.0f, 2.0f, coord * 0.25f));
        }
        Check(!init(self) && !spline(self, 0) && !target(self, 0), "mismatched segment counts");
        core.add(&aim, Vector3(16.0f, 2.0f, 3.75f));
        Check(init(self), "first path");
        Append("version 1.00\r\nFlyThrough { Loop = 0; Path { Speed = 2.5; } }\r\n", 2);
        Check(!init(self) && spline(self, 0) && target(self, 0) && !spline(self, 1) && !target(self, 1),
              "failed second path keeps first");
        Check(!self->pathSegment.node && !self->lookAtSegment.node, "failed init clears iterators");
        Check(!loop(self) && speed(self, 0) == 1.0f && speed(self, 99) == 2.5f, "speed clamp");
        Check(&path(self, 99) == &path(self, 1) && &look(self, 99) == &look(self, 1), "definition clamp");
        for (auto* definition : {&path(self, 1), &look(self, 1)}) {
            core.Configure(*definition, SplineDefinition::Bezier);
            core.add(definition, Vector3(20.0f, 1.0f, 0.0f));
            core.add(definition, Vector3(21.0f, 3.0f, 1.0f));
            core.add(definition, Vector3(22.0f, 2.0f, 2.0f));
            core.add(definition, Vector3(24.0f, 1.0f, 2.0f));
        }
        Check(init(self) && !spline(self, 2) && !target(self, 2), "paired paths and past-end queries");
        Check(spline(self, 0) == self->paths[0]->spline && target(self, 0) == self->paths[0]->lookAtSpline,
              "path and look-at spline identities");
        core.CheckSpline(spline(self, 0), 15);
        core.CheckSpline(target(self, 0), 15);
        core.CheckSpline(spline(self, 1), 1);
        core.CheckSpline(target(self, 1), 1);
    }

    void CheckCopies()
    {
        alignas(FlyThrough) unsigned char emptyBytes[sizeof(FlyThrough)];
        alignas(FlyThrough) unsigned char copyBytes[sizeof(FlyThrough)];
        auto* empty = reinterpret_cast<FlyThrough*>(emptyBytes);
        auto* other = reinterpret_cast<FlyThrough*>(copyBytes);
        construct(empty);
        Check(init(empty), "empty source");
        copy(other, *self);
        for (int pass = 0; pass < 2; ++pass) {
            if (pass)
                Check(&assign(other, *self) == other, "assignment return");
            Check(Table(other) == table && other->paths.data != self->paths.data &&
                  other->paths.Size() == self->paths.Size() && other->paths.Count() == 2 &&
                  other->paths[0] == self->paths[0] && other->paths[1] == self->paths[1], "shallow path copy");
            Check(other->current == self->current && SameBits(other->pathSegment, self->pathSegment) &&
                  SameBits(other->lookAtSegment, self->lookAtSegment) && SameBits(other->distance, self->distance) &&
                  SameBits(other->finalOrientation, self->finalOrientation), "copied cursor");
            assign(other, *empty);
            Check(other->paths.IsEmpty() && other->paths.Size() == 128, "assignment retains capacity");
        }
        destroy(other);
        destroy(empty);
    }

    int Cursor() const
    {
        if (self->paths.IsEmpty())
            return -1;
        const int index = self->current;
        Check(index == 0 || index == 1, "current path index");
        Check(&path(self, -1) == &path(self, index) && &look(self, -1) == &look(self, index) &&
              spline(self, -1) == spline(self, index) && target(self, -1) == target(self, index) &&
              speed(self, -1) == speed(self, index), "current path queries");
        const auto& route = spline(self, index)->segments;
        const auto& aim = target(self, index)->segments;
        Check(self->pathSegment.head == route.head && self->lookAtSegment.head == aim.head, "iterator owners");
        if (!self->pathSegment.node) {
            Check(!self->lookAtSegment.node && self->pathSegment.chunk == route.head &&
                  self->lookAtSegment.chunk == aim.head, "exhausted iterators");
            return -1;
        }
        const auto offset = route.Index(self->pathSegment);
        Check(offset < route.Count() && offset == aim.Index(self->lookAtSegment), "paired segment indices");
        return static_cast<int>(offset);
    }
};

int Step(Flight& original, Flight& local, float elapsed, bool expected)
{
    ++sample;
    Vector3 originalPosition{}, localPosition{};
    Quaternion originalRotation{}, localRotation{};
    const bool active = original.next(original.self, elapsed, originalPosition, originalRotation);
    Check(local.next(local.self, elapsed, localPosition, localRotation) == active && active == expected, "active");
    Check(SameBits(originalPosition, localPosition), "position bits");
    Check(SameBits(originalRotation, localRotation), "orientation bits");
    const auto& before = *original.self;
    const auto& after = *local.self;
    Check(SameBits(before.finalPosition, after.finalPosition) &&
          SameBits(before.finalOrientation, after.finalOrientation), "cached endpoint bits");
    Check(before.current == after.current && before.looping == after.looping &&
          SameBits(before.speed, after.speed) && SameBits(before.distance, after.distance) &&
          SameBits(before.segmentLength, after.segmentLength), "playback state bits");
    const int cursor = original.Cursor();
    Check(cursor == local.Cursor(), "segment cursor");
    return cursor;
}

}

int main(int argc, char** argv)
{
    if (argc != 2 || !SetDllDirectoryA(argv[1])) {
        std::fprintf(stderr, "usage: diff_r3de_fly <isolated bin directory>\n");
        return 2;
    }
    const std::string dir = argv[1];
    HMODULE retail = LoadLibraryA((dir + "\\Render3DExtension_7c_orig.dll").c_str());
    HMODULE replacement = LoadLibraryA((dir + "\\Render3DExtension_7c.dll").c_str());
    if (!retail || !replacement || retail == replacement) {
        std::fprintf(stderr, "Cannot load FlyThrough pair (%lu)\n", GetLastError());
        return 2;
    }
    {
        const Core core;
        Flight original(retail);
        Flight local(replacement);
        Check(reinterpret_cast<const unsigned char*>(original.table[0]) ==
              reinterpret_cast<const unsigned char*>(retail) + 0x38c0, "retail slot 0 RVA");
        Check(std::memcmp(original.storage + sizeof(void*), local.storage + sizeof(void*),
                          sizeof(FlyThrough) - sizeof(void*)) == 0, "constructor write footprint");
        Check(original.init(original.self) && local.init(local.self), "empty initialization");
        Step(original, local, 0.0f, false);
        original.Prepare(core);
        local.Prepare(core);
        Step(original, local, -0.125f, true);
        for (auto* flight : {&original, &local})
            flight->reset(flight->self);
        Check(Step(original, local, original.self->segmentLength, true) == 0, "exact boundary");
        Check(Step(original, local, 0.125f, true) == 1, "next segment");
        for (auto* flight : {&original, &local}) {
            unsigned char snapshot[sizeof(FlyThrough)];
            std::memcpy(snapshot, flight->self, sizeof(snapshot));
            flight->add(flight->self, Vector3(1, 2, 3), Vector3(4, 5, 6));
            flight->clear(flight->self);
            flight->setLoop(flight->self, false);
            Check(!std::memcmp(snapshot, flight->self, sizeof(snapshot)), "point operations and unchanged loop");
        }
        Check(Step(original, local, 13.25f, true) == 14, "second segment chunk");
        Step(original, local, 1.0f, true);
        Check(original.self->current == 1 && original.self->speed == 2.5f, "speed transition");
        original.CheckCopies();
        local.CheckCopies();
        Step(original, local, 20.0f, false);
        Step(original, local, 0.0f, false);
        for (auto* flight : {&original, &local}) {
            flight->setLoop(flight->self, true);
            Check(flight->loop(flight->self) && flight->self->current == 0, "loop rebuild");
        }
        for (unsigned index = 0; index < 128; ++index)
            Step(original, local, index % 17 == 0 ? 39.125f : index * 0.03125f, true);
    }
    std::printf("FlyThrough: %u checks, %u samples passed\n", checks, sample);
    return 0;
}
