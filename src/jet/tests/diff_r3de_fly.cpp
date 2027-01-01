#include "../graphics/Render3DExtension_7c/FlyThrough.h"

#include <jet/Config.h>
#include <jet/Render3DCorePrimitives.h>
#include <jet/VCall.h>

#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

using Jet::ConfigData;
using Jet::ConfigParser;
using Jet::FlyThrough;
using Jet::PStringCache;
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

struct Name {
    PStringCache::Node* node = nullptr;

    static PStringCache* Cache()
    {
        static auto slot = Proc<PStringCache**>(GetModuleHandleA("KernelStandard_7c.dll"),
                                               "?cache@PString@Jet@@0PAVPStringCache@2@A");
        return *slot;
    }

    static PStringCache::Node* Intern(const char* text)
    {
        using Create = PStringCache::Node*(__cdecl*)(PStringCache*, const unsigned char*);
        static const Create create = Proc<Create>(GetModuleHandleA("KernelStandard_7c.dll"),
                                                  "?Create@PStringCache@Jet@@QAAPAUNode@12@PBE@Z");
        return create(Cache(), reinterpret_cast<const unsigned char*>(text));
    }

    Name() = default;
    explicit Name(const char* text) : node(Intern(text)) {}
    Name(const Name&) = delete;
    Name& operator=(const Name&) = delete;
    ~Name()
    {
        using Destroy = void(__cdecl*)(PStringCache*, PStringCache::Node*);
        static const Destroy destroy = Proc<Destroy>(GetModuleHandleA("KernelStandard_7c.dll"),
                                                     "?Destroy@PStringCache@Jet@@QAAXPAUNode@12@@Z");
        if (node)
            destroy(Cache(), node);
    }
};

struct Names {
    using Chunk = Jet::DynamicArray<Name>::Chunk;
    Chunk* head = nullptr;
    Chunk chunk{&chunk, &chunk};

    Names(std::initializer_list<const char*> values)
    {
        Check(values.size() <= std::size(chunk.data), "fixture name capacity");
        for (const char* value : values) {
            head = &chunk;
            chunk.data[chunk.count++].node = Name::Intern(value);
        }
    }
};

static_assert(sizeof(Name) == sizeof(Jet::PString));
static_assert(sizeof(Names::Chunk) == sizeof(Jet::DynamicArray<Jet::PString>::Chunk));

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
    using LoadFile = Method<bool, Jet::ResourceDatabase*, const Name&>;
    using Save = Method<bool, ConfigData&, const Names&, const Names&, bool>;
    using SaveFile = Method<bool, Jet::ResourceDatabase*, const Name&, const Names&, const Names&>;
    using Point = Method<void, const Vector3&, const Vector3&>;
    using Next = Method<bool, float, Vector3&, Quaternion&>;

    Construct construct = Proc<Construct>(module, "??0FlyThrough@Jet@@QAE@XZ");
    Copy copy = Proc<Copy>(module, "??0FlyThrough@Jet@@QAE@ABV01@@Z");
    Assign assign = Proc<Assign>(module, "??4FlyThrough@Jet@@QAEAAV01@ABV01@@Z");
    Destroy destroy = Proc<Destroy>(module, "??1FlyThrough@Jet@@UAE@XZ");
    const FARPROC* table = Proc<const FARPROC*>(module, "??_7FlyThrough@Jet@@6B@");
    Load load = Proc<Load>(module, "?LoadConfigData@FlyThrough@Jet@@QAA_NPAVResourceDatabase@2@ABVConfigData@2@@Z");
    LoadFile loadFile = Proc<LoadFile>(module, "?LoadFile@FlyThrough@Jet@@QAA_NPAVResourceDatabase@2@ABVPString@2@@Z");
    Save save = Proc<Save>(module, "?SaveConfigData@FlyThrough@Jet@@QAA_NAAVConfigData@2@"
        "ABV?$DynamicArray@VPString@Jet@@$0N@U?$Less@VPString@Jet@@V12@@2@@2@1_N@Z");
    SaveFile saveFile = Proc<SaveFile>(module, "?SaveFile@FlyThrough@Jet@@QAA_NPAVResourceDatabase@2@ABVPString@2@"
        "ABV?$DynamicArray@VPString@Jet@@$0N@U?$Less@VPString@Jet@@V12@@2@@2@2@Z");
    Definition path = Proc<Definition>(module, "?GetPathSplineDefinition@FlyThrough@Jet@@QAAAAVSplineDefinition@2@H@Z");
    Definition look = Proc<Definition>(module, "?GetLookAtSplineDefinition@FlyThrough@Jet@@QAAAAVSplineDefinition@2@H@Z");
    Query spline = Proc<Query>(module, "?GetSpline@FlyThrough@Jet@@QAAPBVSpline@2@H@Z");
    Query target = Proc<Query>(module, "?GetLookAtSpline@FlyThrough@Jet@@QAAPBVSpline@2@H@Z");
    Method<float, int> speed = Proc<Method<float, int>>(module, "?GetSpeed@FlyThrough@Jet@@QAAMH@Z");
    Method<void, float, int> setSpeed = Proc<Method<void, float, int>>(module, "?SetSpeed@FlyThrough@Jet@@QAAXMH@Z");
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
        const float active = speed(self, -1);
        setSpeed(self, 3.25f, 1);
        setSpeed(self, 8.0f, 2);
        Check(speed(self, 1) == 3.25f && speed(self, -1) == active, "indexed speed and past-end write");
        setSpeed(self, 2.5f, 1);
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
        if (module == GetModuleHandleA("Render3DExtension_7c.dll")) {
            setSpeed(empty, 8.0f, -1);
            Check(speed(empty, -1) == 0.0f, "empty current path");
            auto saved = self->speed;
            auto& current = self->paths[self->current]->speed;
            const auto prior = current;
            setSpeed(self, 3.0f, -1);
            Check(current == 3.0f && speed(self, -1) == current, "current path and live speed");
            const auto index = self->current;
            const float first = speed(self, 0), second = speed(self, 1);
            for (int invalid : {-2, INT_MIN, 2}) {
                setSpeed(self, 9.0f, invalid);
                self->current = invalid;
                setSpeed(self, 8.0f, -1);
                self->current = index;
                Check(speed(self, 0) == first && speed(self, 1) == second && speed(self, -1) == 3.0f,
                      "invalid explicit and current indices preserve both paths and live speed");
            }
            current = prior;
            self->speed = saved;
        }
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

void CheckConfig(Flight& flight, const Names& routes, const Names& aims)
{
    const HMODULE standard = GetModuleHandleA("KernelStandard_7c.dll");
    using Count = int(__cdecl*)(const ConfigData*);
    using Child = const ConfigData&(__cdecl*)(const ConfigData*, int);
    using Number = float(__thiscall*)(const ConfigData*);
    const Count count = Proc<Count>(standard, "?GetChildCount@ConfigData@Jet@@QBAHXZ");
    const Child child = Proc<Child>(standard, "??AConfigData@Jet@@QBAABV01@H@Z");
    const Number number = Proc<Number>(standard, "??BConfigData@Jet@@QBEMXZ");
    const auto item = [&](const ConfigData& parent, int index, const char* key, int kind) -> const ConfigData& {
        const auto& node = child(&parent, index);
        Check(node.Name().Text() && std::strcmp(node.Name().Text(), key) == 0 && node.Kind() == kind, key);
        return node;
    };

    alignas(ConfigData) unsigned char storage[sizeof(ConfigData)];
    auto* root = reinterpret_cast<ConfigData*>(storage);
    Proc<void(__thiscall*)(ConfigData*)>(standard, "??0ConfigData@Jet@@QAE@XZ")(root);
    const int paths = static_cast<int>(flight.self->paths.Count());
    const int refs = paths ? routes.chunk.data[0].node->refs : 0;
    for (bool version : {false, true}) {
        Check(flight.save(flight.self, *root, routes, aims, version), "SaveConfigData");
        Check(count(root) == (version ? 3 : 1), "append rather than replace");
        if (version)
            Check(number(&item(*root, 1, "version", ConfigData::FLOAT)) == 1.0f, "version value");
        const auto& settings = item(*root, version ? 2 : 0, "FlyThrough", ConfigData::NONE);
        Check(count(&settings) == 2, "one Path even for empty or multiple routes");
        Check(number(&item(settings, 0, "Loop", ConfigData::INT)) == (flight.self->looping ? 1.0f : 0.0f), "saved loop");
        const auto& path = item(settings, 1, "Path", ConfigData::NONE);
        Check(count(&path) == paths * 3, "flat path triples");
        for (int index = 0; index < paths; ++index) {
            const auto& speed = item(path, index * 3, "Speed", ConfigData::FLOAT);
            const auto& route = item(path, index * 3 + 1, "Spline", ConfigData::PSTRING);
            const auto& aim = item(path, index * 3 + 2, "LookAtSpline", ConfigData::PSTRING);
            Check(SameBits(number(&speed), flight.self->paths[index]->speed), "per-path speed bits");
            Check(route.Value().node == routes.chunk.data[index].node &&
                  aim.Value().node == aims.chunk.data[index].node, "ordered spline names");
        }
    }
    if (paths) {
        Check(routes.chunk.data[0].node->refs == refs + 2, "both trees retain names");
        float& speed = flight.self->paths[0]->speed;
        const float saved = speed;
        const unsigned signaling = 0xff812345u;
        std::memcpy(&speed, &signaling, sizeof(speed));
        Check(flight.save(flight.self, *root, routes, aims, false), "save signaling NaN");
        const auto& settings = item(*root, 3, "FlyThrough", ConfigData::NONE);
        const auto& path = item(settings, 1, "Path", ConfigData::NONE);
        const auto& stored = item(path, 0, "Speed", ConfigData::FLOAT);
        Check(reinterpret_cast<uintptr_t>(stored.Data()) == 0xffc12345u &&
              !std::memcmp(&speed, &signaling, sizeof(speed)), "x87 quiets only the stored speed");
        speed = saved;
    }
    Proc<void(__thiscall*)(ConfigData*)>(standard, "??1ConfigData@Jet@@QAE@XZ")(root);
    if (paths)
        Check(routes.chunk.data[0].node->refs == refs, "tree releases names");
}

std::string Read(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);
    Check(file.is_open(), path.c_str());
    return std::string(std::istreambuf_iterator<char>(file), {});
}

struct Database {
    FARPROC* table = slots;
    FARPROC slots[4]{nullptr, nullptr, nullptr, reinterpret_cast<FARPROC>(&Resolve)};
    std::vector<std::string> calls;

    Jet::ResourceDatabase* Object() { return reinterpret_cast<Jet::ResourceDatabase*>(this); }

    static Jet::PString* __cdecl Resolve(Database* database, Jet::PString* output, const Jet::PString& name)
    {
        database->calls.emplace_back(name.Text());
        if (database->calls.back() == "route0.txt")
            Check(!Read("db-tour.txt").empty(), "main file closed before writing splines");
        const auto mapped = "db-" + fs::path(name.Text()).filename().string();
        output->node = Name::Intern(mapped.c_str());
        return output;
    }
};

std::vector<std::string> CheckSave(Flight& flight)
{
    unsigned char snapshot[sizeof(FlyThrough)];
    std::memcpy(snapshot, flight.self, sizeof(snapshot));
    const Names routes{"route0.txt", "route1.txt"};
    const Names aims{"aim0.txt", "aim1.txt"};
    const Name logical("scenes/tour.txt");
    const Name direct("tour.txt");
    const Names empty{};
    CheckConfig(flight, routes, aims);
    Database database;
    auto* db = database.Object();
    std::ofstream("db-tour.txt") << "keep";
    Check(!flight.saveFile(flight.self, db, Name{}, routes, aims) &&
          !flight.saveFile(flight.self, db, logical, empty, aims) &&
          !flight.saveFile(flight.self, db, logical, routes, empty), "reject missing name or count mismatch");
    Check(database.calls.empty() && Read("db-tour.txt") == "keep", "validate before lookup or truncation");

    const std::vector<std::string> files{"tour.txt", "route0.txt", "aim0.txt", "route1.txt", "aim1.txt"};
    Check(flight.saveFile(flight.self, nullptr, direct, routes, aims), "direct save");
    std::vector<std::string> contents;
    for (const auto& file : files) {
        contents.push_back(Read(file));
        Check(!contents.back().empty() && fs::remove(file), "direct files complete and closed");
    }
    Check(contents[0].starts_with("version = ") && contents[0].find("FlyThrough") != std::string::npos &&
          contents[1] != contents[2] && contents[1] != contents[3], "config and distinct spline data");
    Check(flight.saveFile(flight.self, db, logical, routes, aims), "database save");
    Check(database.calls == std::vector<std::string>{"scenes/tour.txt", "route0.txt", "aim0.txt",
                                                     "route1.txt", "aim1.txt"}, "raw save names in pair order");
    for (size_t index = 0; index < files.size(); ++index) {
        const auto mapped = "db-" + files[index];
        Check(Read(mapped) == contents[index] && fs::remove(mapped), "mapped file bytes and close");
    }

    database.calls.clear();
    Check(fs::create_directory("db-aim0.txt"), "block first look-at write");
    Check(!flight.saveFile(flight.self, db, logical, routes, aims), "look-at open failure");
    Check(database.calls == std::vector<std::string>{"scenes/tour.txt", "route0.txt", "aim0.txt"} &&
          !fs::exists("db-route1.txt") && !fs::exists("db-aim1.txt"), "stop at first failed spline");
    Check(Read("db-tour.txt") == contents[0] && Read("db-route0.txt") == contents[1], "prior writes survive");
    Check(fs::remove("db-aim0.txt") && fs::remove("db-tour.txt") && fs::remove("db-route0.txt"), "close on failure");
    Check(!std::memcmp(snapshot, flight.self, sizeof(snapshot)), "save preserves filename and playback");
    return contents;
}

void CheckLoad(HMODULE module, const Core& core)
{
    Flight flight(module);
    Database database;
    const Name logical("scenes/load.txt");
    const Name missing("scenes/missing.txt");
    std::ofstream("db-load.txt", std::ios::binary)
        << "version 1.00\r\nFlyThrough { Loop = 0; Path { Speed = 3.25; "
           "Spline = \"./path.txt\"; LookAtSpline = \"aim.txt\"; } }\r\n";
    for (const char* file : {"db-path.txt", "db-aim.txt"})
        std::ofstream(file, std::ios::binary)
            << "version 1.00\r\nSpline(Bezier) { Loop = 0; Points { "
               "a = 0.0,0.0,0.0; b = 1.0,0.0,0.0; c = 2.0,0.0,0.0; d = 3.0,0.0,0.0; } }\r\n";
    auto* self = flight.self;
    Check(flight.loadFile(self, database.Object(), logical), "load paired text splines");
    Check(database.calls == std::vector<std::string>{"scenes/load.txt", "scenes/path.txt", "scenes/aim.txt"},
          "normalize relative to logical filename");
    Check(self->fileName.node == logical.node && self->paths.Count() == 1 && !self->looping &&
          self->speed == 3.25f && flight.Cursor() == 0, "load initializes playback");
    core.CheckSpline(flight.spline(self, 0), 1);
    core.CheckSpline(flight.target(self, 0), 1);
    const auto cursor = self->pathSegment;
    Check(!flight.loadFile(self, database.Object(), missing) && self->fileName.node == missing.node &&
          self->paths.Count() == 1 && SameBits(cursor, self->pathSegment), "failed parse retains new filename");
    Check(fs::remove("db-aim.txt"), "loaded spline closed");
    Check(!flight.loadFile(self, database.Object(), logical) && self->fileName.node == logical.node &&
          self->paths.Count() == 2 && flight.path(self, 1).count == 4 && !flight.look(self, 1).count &&
          !flight.spline(self, 1) && SameBits(cursor, self->pathSegment), "partial load appends without reset");
    Check(fs::remove("db-load.txt") && fs::remove("db-path.txt"), "files closed after failed load");
}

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

void CheckDebugPaths(Flight& original, Flight& local)
{
    using namespace Jet;
    OS os("fly", "", nullptr, nullptr);
    os.GetOptions()->ProcessRaw("-NullRender");
    const auto render = GetModuleHandleA("RenderSystem_7c.dll");
    alignas(void*) unsigned char storage[0xe8]{};
    using Make = RenderKernel*(__thiscall*)(void*, SceneGraph*, float);
    auto* kernel = Proc<Make>(render, "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z")(storage, nullptr, 0);
    Check(VCall<bool>(kernel, 0x14, &os, nullptr), "debug renderer");
    for (auto* flight : {&original, &local}) {
        Particle parent;
        Proc<Method<void, Particle*, RenderKernel*>>(flight->module,
            "?TestRender@FlyThrough@Jet@@QAAXPAVParticle@2@PAVRenderKernel@2@@Z")(flight->self, &parent, kernel);
        Check(parent.Count() == 4, "path and aim attached for both routes");
        unsigned i = 0;
        for (auto it = parent.First(); it != parent.End(); ++it, ++i) {
            auto* line = static_cast<RenderSpline*>(*it);
            const auto& c = line->GetColor();
            Check(c.r == 1 - i % 2 && c.g == 0 && c.b == i % 2 && c.a == 1, "debug path and aim colours");
        }
        parent.DeleteAll();
    }
    Proc<void(__thiscall*)(RenderKernel*)>(render, "??1RenderKernel@Jet@@UAE@XZ")(kernel);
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
        CheckConfig(original, {}, {});
        CheckConfig(local, {}, {});
        original.Prepare(core);
        local.Prepare(core);
        CheckDebugPaths(original, local);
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
        const auto previous = fs::current_path();
        const auto work = fs::absolute(dir) / ("fly-" + std::to_string(GetCurrentProcessId()));
        Check(fs::create_directory(work), "new isolated file fixture");
        fs::current_path(work);
        const auto expected = CheckSave(original);
        Check(CheckSave(local) == expected, "retail and replacement file bytes");
        CheckLoad(retail, core);
        CheckLoad(replacement, core);
        fs::current_path(previous);
        Check(fs::remove(work), "no stray files");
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
