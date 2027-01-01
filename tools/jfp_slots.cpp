// Win32 61388: observe the real KR slot locks in a disposable process, not in the game.
#include <jet/Resource.h>
#include <windows.h>
#include <wct.h>
#include <cstdio>
#include <thread>

using namespace Jet;
static_assert(sizeof(void*) == 4);

static void check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL %s (%lu)\n", message, GetLastError());
        std::fflush(stderr);
        TerminateProcess(GetCurrentProcess(), 2);
    }
}

static HWCT session;
static HANDLE entered, proceed;
static DWORD mainThread;
static CriticalSection* first;

// Only the probe's threads are queried. A timeout is a setup failure, never a witness.
static void blocked(DWORD thread, DWORD owner = 0)
{
    ULONGLONG until = GetTickCount64() + 3000;
    do {
        WAITCHAIN_NODE_INFO nodes[WCT_MAX_NODE_COUNT]{};
        DWORD n = WCT_MAX_NODE_COUNT;
        BOOL cycle = FALSE;
        check(GetThreadWaitChain(session, 0, 0, thread, &n, nodes, &cycle), "wait chain");
        if (n && nodes[0].ObjectStatus == WctStatusBlocked && (!owner ||
            (n >= 3 && nodes[1].ObjectType == WctCriticalSectionType &&
             nodes[2].ObjectType == WctThreadType && nodes[2].ThreadObject.ThreadId == owner))) return;
        SwitchToThread();
    } while (GetTickCount64() < until);
    check(false, owner ? "no observed critical-section owner" : "thread not waiting");
}

struct Item final : Resource {
    Item() : Resource(PString("slot"), nullptr) {}
    ~Item() override = default;
    Result __cdecl Load(const char*) override
    {
        if (GetCurrentThreadId() == mainThread) {
            // One extra recursion holds the slot after KR clears used and returns its permit.
            check(first->Lock(INFINITE), "hold first slot");
            check(ReleaseSemaphore(entered, 1, nullptr), "first callback");
            check(WaitForSingleObject(proceed, 5000) == WAIT_OBJECT_0, "second entered slot");
            return 1;
        }
        check(ReleaseSemaphore(entered, 1, nullptr), "entered Load");
        check(WaitForSingleObject(proceed, INFINITE) == WAIT_OBJECT_0, "release Load");
        return 1;
    }
};

static void waitLoad()
{
    check(WaitForSingleObject(entered, 3000) == WAIT_OBJECT_0, "entered Load");
}

static void run(Item* r)
{
    check(r->Lock().code == 1, "load rejection");
}

static void same(Semaphore& free, const volatile unsigned char& used)
{
    Item item;
    std::thread waiter([&] {
        waitLoad();
        check(item.Lock().code == 7, "invalid on reacquisition");
    });
    DWORD id = GetThreadId(waiter.native_handle());
    std::thread gate([&] {
        blocked(id, mainThread);
        check(SetEvent(proceed), "release first callback");
    });
    run(&item);
    gate.join();
    check(!used, "used cleared on failure");
    for (int i = 0; i < 8; ++i) check(free.Wait(0), "isolate permit wait");
    check(!free.Wait(0), "eight permits");
    check(first->Unlock(), "handoff");
    ULONGLONG until = GetTickCount64() + 3000;
    while (first->Lock(0)) {
        first->Unlock();
        check(GetTickCount64() < until, "waiter took slot");
        SwitchToThread();
    }
    blocked(id);
    check(!first->Lock(0), "slot still held");
    std::printf("same used-at-wait=%u\n", unsigned(used));
    check(free.Unlock(8), "restore permits");
    waiter.join();
    check(!used && ResetEvent(proceed), "reset");
    std::puts("same first=1 second=7 released=1");
}

int main()
{
    session = OpenThreadWaitChainSession(0, nullptr);
    entered = CreateSemaphoreA(nullptr, 0, 9, nullptr);
    proceed = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    mainThread = GetCurrentThreadId();
    check(session && entered && proceed, "objects");
    ResourceSystem system;
    system.Init(nullptr);
    auto* bytes = reinterpret_cast<unsigned char*>(&system);
    auto& table = *reinterpret_cast<CriticalSection*>(bytes + 0xc8);
    auto& free = *reinterpret_cast<Semaphore*>(bytes + 0xd4);
    first = reinterpret_cast<CriticalSection*>(bytes + 0x2c);
    same(free, bytes[0x38]);
    Item item[9];
    std::thread threads[9];
    for (int i = 0; i < 8; ++i) {
        threads[i] = std::thread(run, &item[i]);
        waitLoad();
    }
    check(table.Lock(0) && !free.Wait(0), "eight slots without permits");
    for (int i = 0; i < 8; ++i) check(bytes[0x38 + 0x14 * i] == 1, "used slot");
    table.Unlock();
    threads[8] = std::thread(run, &item[8]);
    DWORD ninth = GetThreadId(threads[8].native_handle());
    blocked(ninth);
    check(!table.Lock(0) && !free.Wait(0), "ninth holds table without permit");
    check(SetEvent(proceed), "finish loads");
    for (int i = 0; i < 8; ++i) blocked(GetThreadId(threads[i].native_handle()), ninth);
    check(!table.Lock(0) && !free.Wait(0) && WaitForSingleObject(entered, 0) == WAIT_TIMEOUT, "cycle");
    CloseThreadWaitChainSession(session);
    std::puts("occupied=8 permits=0 ninth-load=0 releases-blocked-by-ninth=8\ncomplete");
    std::fflush(stdout);
    // The demonstrated cycle cannot be unwound by a normal ResourceSystem destructor.
    TerminateProcess(GetCurrentProcess(), 0);
}
