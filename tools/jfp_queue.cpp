// Win32 61388: real ResourceLoader and file-backed EXE plugin in a disposable directory.
#include <jet/Resource.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

using namespace Jet;
static_assert(sizeof(void*) == 4);

static void check(bool ok, const char* step)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", step);
        std::fflush(stderr);
        std::_Exit(2);
    }
}

static DWORD mainThread, worker;
static HANDLE drained;
static int created, destroyed, loaded, finished, notified, factories;
static int order[32];
static constexpr int batch = 24;

struct Payload final : Resource {
    explicit Payload(const PString& n, const ResourceDatabase* db) : Resource(n, db) { ++created; }
    ~Payload() override { ++destroyed; }
    unsigned value = 0;
    int calls = 0;

    Result __cdecl Load(const char* path) override
    {
        File file;
        PString full = GetOwner()->GetFileName(PString(path));
        check(!file.Open(full.Text(), File::READ, 0).code, "open through substitute");
        // Jet divides bytes read by the last argument, not the first.
        unsigned read = file.Read(&value, sizeof value, 1);
        file.Close();
        ++calls;
        DWORD thread = GetCurrentThreadId();
        if (thread != mainThread) {
            if (!worker) worker = thread;
            check(worker == thread && GetStatus() == STATUS_LOADING && loaded < batch + 2, "worker identity");
            order[loaded++] = read == sizeof value ? int(value) : -1;
            if (loaded == batch + 2) check(SetEvent(drained), "last load");
        }
        return read == sizeof value ? 0 : 1;
    }

    Result __cdecl LoadComplete() override
    {
        check(GetCurrentThreadId() == mainThread && GetStatus() == STATUS_LOADED && calls == 1, "completion");
        ++finished;
        return value == 98 ? 3 : 0;
    }
    unsigned __cdecl CalculateSize() const override { return sizeof(Payload); }
    unsigned __cdecl CalculateDataSize() const override { return sizeof value; }
};

// Jet loads the '*' library from the executable's export and owns the factory.
extern "C" __declspec(dllexport) void __cdecl JetGetPlugins()
{
    ++factories;
    new ResourceType<Payload>(PString("jfp"), UId("7ED69040-18B1-4727-981F-E9BC85B190CE"),
                              UId("4C414E80-BBDA-11d4-9AD7-0001025364B8"));
}

struct Watch : ResourceObserver {
    void __cdecl OnLoad(const Resource* r) const override
    {
        check(GetCurrentThreadId() == mainThread && r->IsAvailable(), "observer");
        ++notified;
    }
};

static PString key(unsigned n)
{
    char name[32];
    sprintf_s(name, "%u.jfp", n);
    return PString(name);
}

static void writeInput(const char* dir, unsigned n, bool truncate = false)
{
    char path[64];
    sprintf_s(path, "%s/%u.jfp", dir, n);
    FILE* file = nullptr;
    check(fopen_s(&file, path, "wb") == 0, "create input");
    if (!truncate) check(std::fwrite(&n, sizeof n, 1, file) == 1, "write input");
    check(std::fclose(file) == 0, "close input");
}

static unsigned counter(const ResourceSystem& system, int offset)
{
    unsigned value;
    std::memcpy(&value, reinterpret_cast<const char*>(&system) + offset, sizeof value);
    return value;
}

static void runQueue(ResourceSystem& system)
{
    check(CreateDirectoryA("assets", nullptr) && CreateDirectoryA("cancel", nullptr), "private directories");
    Watch watch;
    ResourceDatabase db(PString("assets"), PString("."));
    system.PauseProcessing();
    system.PauseProcessing();
    const Resource* items[batch + 2]{};
    for (int i = 0; i < batch + 2; ++i) {
        unsigned id = i < batch ? i + 1 : 98 + (i - batch);
        writeInput("assets", id, id == 99);
        items[i] = db.Get(key(id), 2);
        auto* r = items[i];
        check(r && r->GetStatus() == Resource::STATUS_READY && r->GetReferenceCount() == 1, "ready");
        r->SetPriority(100.0f * i);
        r->AddObserver(&watch);
        r->Cache(false);
        r->Cache(false);
        check(r->GetStatus() == Resource::STATUS_CACHED, "queued");
    }
    check(!db.Get(PString("absent.jfp"), 4), "no negative cache");
    writeInput("assets", 42);
    const Resource* claimed = db.Get(PString("missing.jfp;42.jfp"), 0);
    check(claimed && system.GetQueuedResourceCount() == batch + 3, "fallback queued");
    claimed->AddObserver(&watch);
    check(!claimed->Lock().code && static_cast<const Payload*>(claimed)->value == 42, "claim queued");
    claimed->Unlock();
    check(notified == 1 && finished == 1 && system.GetQueuedResourceCount() == batch + 2, "claim removed");
    {
        ResourceDatabase other(PString("cancel"), PString("."));
        writeInput("cancel", 55);
        const Resource* obsolete = other.Get(key(55), 0);
        check(obsolete && obsolete->ReleaseReference() && system.GetQueuedResourceCount() == batch + 3, "cancel queued");
    }
    system.ResumeProcessing();
    check(destroyed == 1 && !loaded && system.GetQueuedResourceCount() == batch + 2, "database cancellation");
    std::printf("queued=%d claimed=42 cancelled=%d factories=%d\n", system.GetQueuedResourceCount(), destroyed, factories);
    system.ResumeProcessing();
    check(WaitForSingleObject(drained, 5000) == WAIT_OBJECT_0, "worker drained");
    // The last Load callback has fired. Take the work mutex to wait for publication too.
    system.PauseProcessing();
    check(worker && worker != mainThread && loaded == batch + 2 && !system.GetQueuedResourceCount(), "no queued work");
    check(finished == 1 && notified == 1 && order[0] == -1 && order[1] == 98, "failure dispatch");
    check(items[batch + 1]->GetStatus() == Resource::STATUS_INVALID, "load failure");
    for (int i = 0; i < batch; ++i) {
        check(order[i + 2] == batch - i && items[i]->GetStatus() == Resource::STATUS_LOADED, "priority/preload");
        check(static_cast<const Payload*>(items[i])->value == unsigned(i + 1), "disk payload");
    }
    std::printf("worker=other loads=%d order=%d,%d,%d..%d callbacks-before-update=%d\n",
                loaded, order[0], order[1], order[2], order[batch + 1], notified - 1);
    // One foreground lock takes a preloaded resource out of the completion batch.
    check(items[0]->Lock().code == 0 && items[0]->GetHitCount() == 1, "preloaded claim");
    items[0]->Unlock();
    for (int want : {6, 5, 5, 5, 3}) {
        int before = finished;
        system.Update(0.0f);
        std::printf("update=%d observers=%d\n", finished - before, notified);
        check(finished - before == want, "batch size");
    }
    check(finished == batch + 2 && notified == batch + 1 &&
          items[batch]->GetStatus() == Resource::STATUS_INVALID, "completion rejection");
    for (int i : {batch, batch + 1}) {
        check(items[i]->Lock().code == 7 && !items[i]->DebugGetObserversNotified(), "invalid retry");
        items[i]->RemoveObserver(&watch);
    }
    items[0]->AddObserver(&watch);
    check(notified == batch + 2, "immediate observer");
    for (auto* r : items) {
        r->RemoveObserver(&watch);
        check(r->ReleaseReference(), "last reference");
    }
    check(counter(system, 0xe4) == batch + 1 && counter(system, 0xf0) == 4 * (batch + 1), "published totals");
    // Init(nullptr) gives a zero-byte budget. A positive dt triggers a real LRU pass.
    system.Update(0.25f);
    check(counter(system, 0xe8) == 5 && claimed->IsAvailable(), "five unreferenced items binned");
    int first = 0;
    while (first < batch && items[first]->GetStatus() != Resource::STATUS_INACTIVE) ++first;
    check(first < batch, "inactive item");
    auto* reused = db.Get(key(first + 1), 2);
    check(reused == items[first] && reused->IsAvailable() && counter(system, 0xe8) == 4, "bin reuse");
    std::printf("invalid=2 published=%u bytes=%u reused=1 binned=%u\n", counter(system, 0xe4),
                counter(system, 0xf0), counter(system, 0xe8));
    int before = destroyed;
    system.Update(20.0f);
    check(destroyed == before + 4 && counter(system, 0xe8) == 5, "timed eviction");
    check(reused->ReleaseReference() && claimed->ReleaseReference(), "release pinned");
    system.DumpUnusedResourcesFromCache();
    check(counter(system, 0xe8) == 0, "explicit bin dump");
    std::printf("expired=4 after-dump resources=%u bytes=%u destroyed=%d\n", counter(system, 0xe0),
                counter(system, 0xf0), destroyed);
    system.ResumeProcessing();
}

static void stream(ResourceSystem& system)
{
    Watch watch;
    ResourceDatabase db(PString("assets"), PString("."));
    const Resource* resources[batch];
    int start = finished, callbacks = notified;
    // Let enqueue, file reads and Update overlap. Compare per-item outcomes, not scheduling.
    loaded = 0;
    for (int i = 0; i < batch; ++i) {
        auto* r = db.Get(key(i + 1), 2);
        check(r && r->GetStatus() == Resource::STATUS_READY, "stream ready");
        resources[i] = r;
        r->AddObserver(&watch);
        r->Cache(false);
        system.Update(0.0f);
    }
    ULONGLONG until = GetTickCount64() + 5000;
    while (finished - start < batch) {
        check(GetTickCount64() < until, "stream completion");
        system.Update(0.0f);
        SwitchToThread();
    }
    system.PauseProcessing();
    check(loaded == batch && finished - start == batch && notified - callbacks == batch &&
          !system.GetQueuedResourceCount(), "stream totals");
    for (int i = 0; i < batch; ++i) {
        auto* r = resources[i];
        check(r->IsAvailable() && static_cast<const Payload*>(r)->value == unsigned(i + 1), "stream payload");
        r->RemoveObserver(&watch);
        check(r->ReleaseReference(), "stream release");
    }
    system.ResumeProcessing();
    std::printf("stream loads=%d completions=%d observers=%d\n", loaded, finished - start, notified - callbacks);
}

int main()
{
    mainThread = GetCurrentThreadId();
    drained = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    check(drained != nullptr, "event");
    {
        PluginCollection keep(UId(0));
        ResourceSystem system;
        system.Init(nullptr);
        runQueue(system);
        check(!system.GetQueuedResourceCount() && created == batch + 4 && created == destroyed &&
              !counter(system, 0xe0) && !counter(system, 0xe4) && !counter(system, 0xf0), "database teardown");
        std::printf("created=%d destroyed=%d\n", created, destroyed);
        for (int i = 0; i < 3; ++i) {
            stream(system);
            check(created == destroyed && !counter(system, 0xe0) && !counter(system, 0xf0), "stream teardown");
        }
    }
    CloseHandle(drained);
    std::puts("complete");
}
