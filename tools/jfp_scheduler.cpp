// Win32 61388, one normal-name Kernel cohort per process. See notes/jfp/Scheduler.md.
#include <jet/Plugin.h>
#include <jet/Task.h>

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>

using namespace Jet;
static_assert(sizeof(void*) == 4);

static std::string events;

static void check(bool ok, const char* condition, int line)
{
    if (!ok) {
        std::fprintf(stderr, "scheduler:%d: %s (events=%s)\n", line, condition, events.c_str());
        std::exit(1);
    }
}
#define CHECK(expr) check((expr), #expr, __LINE__)

static void trace(const char* phase, const char* expected)
{
    std::printf("%s %s running=%d\n", phase, events.c_str(), TaskManager::IsRunning());
    CHECK(events == expected);
    events.clear();
}

struct Probe : Task {
    Probe(const char* name, float priority, bool active = true) : Task(PString(name), priority, active) {}
    ~Probe() override { record('~'); }
    bool accept = true;
    using Task::Resume;
    using Task::Suspend;
    UpdateCode result = CONTINUE;

    void record(char action)
    {
        events += action;
        events += GetName().Text();
    }
    bool __cdecl Init(OS* os) override
    {
        record('+');
        CHECK(TaskManager::IsRunning() && GetTaskManager()->GetOS() == os);
        CHECK(GetTaskManager()->GetTask(GetName()) == this && !IsOnUpdateList());
        return accept && Task::Init(os);
    }
    UpdateCode __cdecl Update(float dt) override
    {
        record('>');
        if (IsOnUpdateList())
            CHECK(dt == 0.25f);
        else
            CHECK(dt == 0.5f && !IsUpdating());
        return result;
    }
    void __cdecl Done() override
    {
        record('-');
        CHECK(TaskManager::IsRunning() && !IsOnUpdateList());
        CHECK(!GetTaskManager()->GetTask(GetName()));
    }
};

struct Lookup : PluginBase {
    using PluginBase::LookupPluginType;
};

// The enclosing PluginCollection keeps the config and its library alive across both runs.
template <class T>
static T field(const void* object, unsigned offset)
{
    T value;
    std::memcpy(&value, static_cast<const char*>(object) + offset, sizeof value);
    return value;
}

struct CodecTask : Probe {
    const PluginConfig& config;
    const ReferenceCount* instance = nullptr;
    bool byId;

    CodecTask(const PluginConfig& c, bool id) : Probe("C", 1), config(c), byId(id) {}

    void library(int expected) const
    {
        const auto lib = field<const void*>(&config, 0x18);
        CHECK(lib && !config.IsMissing());
        const int refs = field<int>(lib, 8);
        const auto types = field<const PluginTypeList::Chunk*>(lib, 0xc);
        const auto module = field<HMODULE>(lib, 0x10);
        std::printf("library refs=%d types=%u loaded=%d\n", refs, types ? types->count : 0u, module != nullptr);
        CHECK(refs == expected);
        if (expected)
            CHECK(types && types->count == 2 && module && module == GetModuleHandleA("Kernel_7c.dll"));
        else
            CHECK(!types && !module);
    }

    bool __cdecl Init(OS* os) override
    {
        CHECK(Probe::Init(os));
        library(0);
        PluginType* type = nullptr;
        const auto r = byId ? Lookup::LookupPluginType(&type, config.GetId())
                            : Lookup::LookupPluginType(&type, config.GetParentId(), config.GetName());
        CHECK(r.code == 0 && type && type->GetId() == config.GetId());
        library(1);
        auto* codec = byId ? Compress::CreateInstance(config.GetName()) : Compress::CreateInstance(config.GetId());
        CHECK(codec && codec->GetID() == config.GetId() && codec->GetName() == config.GetName());
        instance = codec;
        CHECK(instance->GetReferenceCount() == 1);
        library(2);
        type->ReleaseReference();
        instance->AddReference();
        CHECK(instance->GetReferenceCount() == 2 && !instance->ReleaseReference());
        CHECK(instance->GetReferenceCount() == 1);
        library(1);
        return true;
    }

    void __cdecl Done() override
    {
        Probe::Done();
        CHECK(instance && instance->ReleaseReference());
        instance = nullptr;
        library(0);
    }
};

struct Driver : Probe {
    Probe& peer;
    Probe& idle;
    std::optional<Probe> child;

    Driver(Probe& b, Probe& i) : Probe("D", -1), peer(b), idle(i) {}

    UpdateCode __cdecl Update(float dt) override
    {
        Probe::Update(dt);
        if (!child) {
            peer.Suspend();
            CHECK(!peer.IsUpdating() && peer.IsOnUpdateList());
            auto* tm = GetTaskManager();
            CHECK(tm->GetTask(idle.GetName()) == &idle);
            CHECK(tm->UpdateTask(idle.GetName(), 0.5f) == EXIT);
            child.emplace("J", 1.0f);
            CHECK(tm->GetTask(child->GetName()) == &*child && !child->IsOnUpdateList());
        } else if (!peer.IsUpdating()) {
            CHECK(!peer.IsOnUpdateList());
            peer.Resume();
            CHECK(peer.IsUpdating() && !peer.IsOnUpdateList());
        }
        return CONTINUE;
    }
};

static void run(TaskManager& tm, OS& os)
{
    const UId group("8DBDFEB0-52F4-4c1b-BA91-6A7B1CCC6D3E");
    PluginCollection codecs(group);
    CHECK(codecs.Count() == 1 && *codecs.First());
    const PluginConfig& config = **codecs.First();
    CHECK(config.GetId() == UId("8DBDFEB1-52F4-4c1b-BA91-6A7B1CCC6D3E") && config.GetName() == PString("LZSS"));
    CHECK(config.GetParent() && config.GetParentId() == group);
    PluginType* missing = nullptr;
    const int id = Lookup::LookupPluginType(&missing, UId(0)).code;
    CHECK(id == 1 && !missing);
    const int name = Lookup::LookupPluginType(&missing, group, PString("NoSuchCodec")).code;
    CHECK(name == 3 && !missing);
    std::printf("miss id=%d name=%d\n", id, name);

    {
        CodecTask c(config, true);
        Probe fail("F", 0), untouched("U", -1);
        fail.accept = false;
        CHECK(tm.Start(&os) && TaskManager::IsRunning() && tm.GetOS() == &os);
        trace("start", "");
        CHECK(!tm.Update(0.25f) && TaskManager::IsRunning());
        CHECK(c.IsOnUpdateList() && !fail.IsOnUpdateList() && !untouched.IsOnUpdateList());
        CHECK(tm.Start(&os) && !tm.Update(0.25f));
        trace("failed", "+C+F");
        tm.Stop();
        CHECK(!TaskManager::IsRunning() && !tm.GetTask(PString("Frame End")));
        trace("rollback", "-U-F-C");
    }
    trace("destroy", "~U~F~C");
    {
        Probe b("B", 1);
        CodecTask c(config, false);
        Probe idle("I", 0, false), tail("T", 4);
        Driver driver(b, idle);
        idle.result = Task::EXIT;
        tail.result = Task::STOP;
        CHECK(tm.Start(&os) && TaskManager::IsRunning() && tm.GetOS() == &os);
        CHECK(tm.Update(0.25f));
        CHECK(!b.IsUpdating() && b.IsOnUpdateList() && tail.IsUpdating() && !tail.IsOnUpdateList());
        trace("nested", "+B+C+I+T+D>D>I>C>B>T");
        CHECK(tm.Update(0.25f));
        trace("deferred", "+J>D>J>C");
        tail.Resume();
        tail.result = Task::CONTINUE;
        c.result = Task::EXIT;
        CHECK(!tm.Update(0.25f) && TaskManager::IsRunning());
        CHECK(c.IsOnUpdateList() && tail.IsOnUpdateList() && !tm.Update(0.25f));
        trace("exit", ">D>B>J>C");
        tm.Stop();
        tm.Stop();
        CHECK(!TaskManager::IsRunning() && !tm.GetTask(PString("Frame End")));
        trace("stop", "-J-D-T-I-C-B");
    }
    trace("destroy", "~J~D~T~I~C~B");
}

int main()
{
    CHECK(SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32) != 0);
    auto* tm = GetTaskManager();
    CHECK(tm && !TaskManager::IsRunning());
    {
        OS os("jfp_scheduler", "", GetModuleHandleA(nullptr), nullptr);
        CHECK(os.Init());
        run(*tm, os);
    }
    std::puts("complete");
}
