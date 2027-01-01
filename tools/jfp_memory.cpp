// JFP3: one Win32 process, one normal-name KernelStandard, no patched imports.
#include <jet/KernelStandard.h>
#include <jet/PString.h>

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <thread>

namespace {
using namespace Jet;

[[noreturn]] void fail(const char* test, int line)
{
    std::fprintf(stderr, "memory:%d: %s\n", line, test);
    std::_Exit(2); // a worker or main may still be at the gate
}
#define CHECK(x) ((x) ? (void)0 : fail(#x, __LINE__))

static_assert(sizeof(void*) == 4);

unsigned header(const void* p)
{
    CHECK(p);
    unsigned word;
    std::memcpy(&word, static_cast<const unsigned char*>(p) - 4, 4);
    return word;
}

unsigned char* take(unsigned size, unsigned cls)
{
    auto* p = static_cast<unsigned char*>(Alloc::New(size));
    CHECK(header(p) == ((cls << 9) | ((cls ^ 0x155) & 0x1ff)));
    CHECK((uintptr_t(p) & 7) == 4);
    return p;
}

void payload(const unsigned char* p, unsigned n, unsigned char value)
{
    for (unsigned i = 0; i < n; ++i) CHECK(p[i] == value);
}

// Only compare saved addresses to busy entries. Never read a freed block.
unsigned busy(HANDLE heap, const uintptr_t* addresses, int count)
{
    unsigned mask = 0;
    PROCESS_HEAP_ENTRY entry{};
    CHECK(HeapLock(heap));
    while (HeapWalk(heap, &entry)) {
        if (!(entry.wFlags & PROCESS_HEAP_ENTRY_BUSY)) continue;
        for (int i = 0; i < count; ++i)
            if (uintptr_t(entry.lpData) + 4 == addresses[i]) mask |= 1u << i;
    }
    const DWORD error = GetLastError();
    CHECK(HeapUnlock(heap));
    CHECK(error == ERROR_NO_MORE_ITEMS);
    return mask;
}

void allocation()
{
    const auto crt = GetModuleHandleA("msvcr80.dll");
    CHECK(crt);
    const auto getHeap = reinterpret_cast<intptr_t(__cdecl*)()>(GetProcAddress(crt, "_get_heap_handle"));
    CHECK(getHeap);
    const auto heap = reinterpret_cast<HANDLE>(getHeap());
    CHECK(heap);

    auto* zero = take(0, 1);
    const uintptr_t first = uintptr_t(zero);
    Alloc::Delete(zero);
    auto* four = take(4, 1);
    CHECK(uintptr_t(four) == first);
    Alloc::Delete(four);

    // Fill the last pooled class past its nine-slot cap, plus its first large neighbour.
    unsigned char* p[11];
    uintptr_t addresses[11];
    for (int i = 0; i < 11; ++i) {
        p[i] = i == 10 ? take(1013, 128) : take(1012, 127);
        addresses[i] = uintptr_t(p[i]);
        std::memset(p[i], i, i == 10 ? 1013 : 1012);
    }
    const unsigned live = busy(heap, addresses, 11);
    CHECK(live == 0x7ff);
    for (int i = 0; i < 11; ++i) {
        payload(p[i], i == 10 ? 1013 : 1012, static_cast<unsigned char>(i));
        Alloc::Delete(p[i]);
    }
    const unsigned cached = busy(heap, addresses, 11);
    CHECK(cached == 0x1ff);
    for (int i = 0; i < 9; ++i) {
        p[i] = take(1005, 127);
        CHECK(uintptr_t(p[i]) == addresses[8 - i]);
    }
    for (int i = 0; i < 9; ++i) Alloc::Delete(p[i]);
    std::printf("alloc vc80=%03x->%03x zero=4 lifo=9\n", live, cached);
}

void pool()
{
    PoolBlockAlloc items(20, 3, 16);
    void* a = items.Alloc();
    const uintptr_t block = header(a);
    CHECK(block + 24 == uintptr_t(a) && !(uintptr_t(a) & 15));
    int offset;
    std::memcpy(&offset, reinterpret_cast<void*>(block + 8), 4);
    CHECK(offset <= 0 && offset > -16);
    const uintptr_t raw = block + offset;
    void* b = items.Alloc();
    CHECK(header(b) == block && uintptr_t(b) == uintptr_t(a) + 32);
    std::memset(b, 0x5a, 20);
    const uintptr_t slot = uintptr_t(a);
    items.Free(a);
    void* c = items.Alloc();
    CHECK(header(c) == block && uintptr_t(c) == slot + 64);
    a = items.Alloc();
    CHECK(uintptr_t(a) == slot && header(a) == block);
    items.Free(c);
    items.Free(a);
    payload(static_cast<unsigned char*>(b), 20, 0x5a);
    items.Free(b);
    auto* released = take(3 * 32 + 20 + 15, 17);
    CHECK(uintptr_t(released) == raw);
    Alloc::Delete(released);
    std::puts("pool align=16 stride=32 carve=0,1,2,0 last-free=raw");
}

void boundary(PackedHeapMP& heap)
{
    CHECK(heap.IsEmpty());
    auto* full = heap.Alloc(0xffff0);
    CHECK(header(full) == 0xffff0 && !heap.IsEmpty());
    full[0] = 17;
    full[0xfffef] = 31;
    bool caught = false;
    try {
        heap.Alloc(0xffff1);
    } catch (const std::bad_alloc&) {
        caught = true;
    }
    CHECK(caught && full[0] == 17 && full[0xfffef] == 31);
    heap.Free(full);
    CHECK(heap.IsEmpty());
    std::puts("packed max=ffff0 ffff1=bad_alloc empty=1");
}

void sweep(PStringCache& cache, int watched)
{
    for (int i = 0; i < cache.bucketCount; ++i) {
        const int next = (cache.gcBucket + 1) % cache.bucketCount;
        const int before = cache.buckets[watched].count;
        cache.CollectGarbage();
        CHECK(cache.gcBucket == next);
        CHECK(next == watched || cache.buckets[watched].count == before);
    }
}

void overlap(PStringCache& cache, const PString& pin, PackedHeapMP& heap)
{
    constexpr int count = 4, rounds = 512;
    constexpr DWORD timeout = 10000;
    const int live = cache.liveRefs, used = cache.usedNodes, hits = cache.hits, nodes = cache.nodes;
    auto* sentinel = heap.Alloc(1); // keep the block's free chains alive across handoff
    CHECK(header(sentinel) == 16);
    auto* large = take(1013, 128);
    std::memset(large, 0x51, 1013);
    const HANDLE start = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(start);
    HANDLE ready[count], done[count];
    std::thread threads[count];
    unsigned char* pooled[count];
    unsigned char* packed[count];
    for (int i = 0; i < count; ++i) {
        ready[i] = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        CHECK(ready[i]);
        threads[i] = std::thread([&, i] {
            if (i == 0) {
                payload(large, 1013, 0x51);
                Alloc::Delete(large);
            }
            PString held;
            held.node = cache.Create('x', 134);
            PString copy(held);
            CHECK(copy == pin);
            pooled[i] = take(1012, 127);
            packed[i] = heap.Alloc(67);
            CHECK(header(packed[i]) == 68);
            std::memset(pooled[i], i + 1, 1012);
            std::memset(packed[i], i + 1, 67);
            CHECK(SetEvent(ready[i]));
            CHECK(WaitForSingleObject(start, timeout) == WAIT_OBJECT_0);

            // No lock or scheduling script around Jet calls. The repeated-char overload
            // takes the cache lock before incrementing liveRefs, unlike Create(text).
            for (int j = 0; j < rounds; ++j) {
                const auto mark = static_cast<unsigned char>(j + 37 * i);
                auto* p = take(1012, 127);
                auto* q = heap.Alloc(67);
                CHECK(header(q) == 68);
                std::memset(p, mark, 1012);
                std::memset(q, mark, 67);
                const unsigned length = 133 + ((i + j) & 1);
                PString s;
                s.node = cache.Create('x', length);
                PString alias(s);
                CHECK(alias.Length() == length && (alias == pin) == (length == 134));
                CHECK(std::memcmp(alias.Text(), pin.Text(), length) == 0 && !alias.Text()[length]);
                payload(q, 67, mark);
                heap.Free(q);
                payload(p, 1012, mark);
                Alloc::Delete(p);
            }
        });
        done[i] = threads[i].native_handle();
    }
    CHECK(WaitForMultipleObjects(count, ready, TRUE, timeout) == WAIT_OBJECT_0);
    CHECK(pin.node->refs == 1 + 2 * count && cache.liveRefs == live + 2 * count);
    CHECK(cache.usedNodes == used && cache.nodes == nodes && cache.hits == hits + count);
    std::printf("held refs=%d live=%d hits=%d\n", pin.node->refs, cache.liveRefs - live, cache.hits - hits);
    uintptr_t oldPool[count], oldPack[count];
    for (int i = 0; i < count; ++i) {
        payload(pooled[i], 1012, static_cast<unsigned char>(i + 1));
        payload(packed[i], 67, static_cast<unsigned char>(i + 1));
        oldPool[i] = uintptr_t(pooled[i]);
        oldPack[i] = uintptr_t(packed[i]);
        Alloc::Delete(pooled[i]);
        heap.Free(packed[i]);
    }
    for (int i = 0; i < count; ++i) {
        pooled[i] = take(1005, 127);
        packed[i] = heap.Alloc(68);
        CHECK(uintptr_t(pooled[i]) == oldPool[count - i - 1]);
        CHECK(uintptr_t(packed[i]) == oldPack[count - i - 1]);
    }
    for (int i = 0; i < count; ++i) {
        Alloc::Delete(pooled[i]);
        heap.Free(packed[i]);
    }
    CHECK(SetEvent(start));
    CHECK(WaitForMultipleObjects(count, done, TRUE, timeout) == WAIT_OBJECT_0);
    for (int i = 0; i < count; ++i) {
        threads[i].join();
        CHECK(CloseHandle(ready[i]));
    }
    CHECK(CloseHandle(start));
    heap.Free(sentinel);
    CHECK(heap.IsEmpty() && pin.node->refs == 1);
    CHECK(cache.liveRefs == live && cache.usedNodes == used && cache.nodes == nodes + 1);
    CHECK(cache.hits == hits + count * (rounds + 1) - 1);
    std::printf("joined lifo=%d+%d refs=%d live=%d hits=%d nodes=%d empty=%d\n", count, count,
                pin.node->refs, cache.liveRefs - live, cache.hits - hits, cache.nodes - nodes, heap.IsEmpty());
}

void strings(PStringCache& cache, PackedHeapMP& heap)
{
    CHECK(cache.bucketCount == 997 && cache.buckets);
    char text[136];
    std::memset(text, 'x', 135);
    text[135] = 0;
    const auto* bytes = reinterpret_cast<const unsigned char*>(text);
    const unsigned hash = cache.GetHash(bytes, 135);
    CHECK(hash == cache.GetHash(bytes, 134));
    const int bucket = static_cast<int>(hash % cache.bucketCount);
    auto& chain = cache.buckets[bucket];
    sweep(cache, bucket);
    const int live = cache.liveRefs, used = cache.usedNodes, hits = cache.hits, nodes = cache.nodes;
    const int probes = cache.probes;
    CHECK(!cache.Create(nullptr, 0) && !cache.Create('x', 0));
    CHECK(chain.count == 0);
    PString pin(text + 1);
    CHECK(pin.node && pin.node->capacity == 136 && header(pin.node) == 160);
    uintptr_t big;
    {
        PString other(text);
        CHECK(other.node && other.node->capacity == 152 && header(other.node) == 0x2f42);
        big = uintptr_t(other.node);
        CHECK(chain.count == 2 && chain.head == other.node && chain.tail == pin.node);
        PString edit(text + 1);
        CHECK(edit == pin && edit.node->refs == 2 && chain.head == pin.node);
        CHECK(cache.Find(edit.node, 'z', 0) == -1);
        edit.node = cache.Ins(edit.node, 'x', 134, 1);
        CHECK(edit == other && other.node->refs == 2 && pin.node->refs == 1);
        CHECK(!std::strcmp(pin.Text(), text + 1) && !std::strcmp(other.Text(), text));
        CHECK(chain.head == other.node && chain.head->next == pin.node && pin.node->prev == other.node);
        CHECK(cache.liveRefs == live + 3 && cache.usedNodes == used + 2);
        CHECK(cache.nodes == nodes + 2 && cache.hits == hits + 2 && cache.probes == probes + 3);
        std::printf("intern capacities=%u,%u live=%d used=%d hits=%d probes=%d\n", pin.node->capacity,
                    other.node->capacity, cache.liveRefs - live, cache.usedNodes - used, cache.hits - hits,
                    cache.probes - probes);
    }
    CHECK(chain.head->refs == 0 && cache.usedNodes == used + 1 && cache.liveRefs == live + 1);
    {
        PString revived(text);
        CHECK(uintptr_t(revived.node) == big && revived.node->refs == 1);
        CHECK(cache.usedNodes == used + 2 && cache.liveRefs == live + 2 && cache.nodes == nodes + 2);
    }
    overlap(cache, pin, heap);
    const int before = chain.count;
    CHECK(before == 3);
    sweep(cache, bucket);
    CHECK(chain.count == 1 && chain.head == pin.node && chain.tail == pin.node);
    CHECK(!pin.node->prev && !pin.node->next && !std::strcmp(pin.Text(), text + 1));
    auto* released = take(176, 23);
    CHECK(uintptr_t(released) == big);
    Alloc::Delete(released);
    pin = PString();
    CHECK(chain.count == 1 && chain.head->refs == 0);
    sweep(cache, bucket);
    CHECK(!chain.head && !chain.tail && chain.count == 0);
    CHECK(cache.usedNodes == used && cache.liveRefs == live && cache.nodes == nodes + 3);
    std::printf("gc bucket=%u chain=%d->1->%d live=%d used=%d nodes=%d returned=176\n",
                hash % cache.bucketCount, before, chain.count, cache.liveRefs - live, cache.usedNodes - used,
                cache.nodes - nodes);
    const int oldHits = cache.hits;
    {
        PString fresh(text + 1);
        CHECK(chain.count == 1 && chain.head == fresh.node && fresh.node->refs == 1);
        CHECK(cache.nodes == nodes + 4 && cache.hits == oldHits && cache.liveRefs == live + 1);
        CHECK(header(fresh.node) == 160 && !std::strcmp(fresh.Text(), text + 1));
    }
    sweep(cache, bucket);
    CHECK(!chain.count && cache.liveRefs == live && cache.usedNodes == used);
    std::printf("reload nodes=%d hits=%d remaining=%d\n", cache.nodes - nodes, cache.hits - oldHits, chain.count);
}

// Separate diagnostic: the text overload's unlocked count can vary even within one build.
void textOverlap(PStringCache& cache)
{
    constexpr int count = 8, rounds = 4096;
    constexpr char key[] = "jfp-text-overlap";
    PString pin(key);
    auto* held = new PString[count * rounds];
    const int live = cache.liveRefs, hits = cache.hits, nodes = cache.nodes;
    HANDLE gate = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(gate);
    std::thread workers[count];
    for (int i = 0; i < count; ++i) {
        workers[i] = std::thread([&, i] {
            CHECK(WaitForSingleObject(gate, 10000) == WAIT_OBJECT_0);
            for (int j = 0; j < rounds; ++j) {
                PString& target = held[i * rounds + j];
                target.node = cache.Create(reinterpret_cast<const unsigned char*>(key), sizeof key - 1);
                CHECK(target == pin);
            }
        });
    }
    CHECK(SetEvent(gate));
    for (auto& worker : workers) worker.join();
    CHECK(CloseHandle(gate));
    CHECK(pin.node->refs == 1 + count * rounds && cache.nodes == nodes && cache.hits == hits + count * rounds);
    const int delta = cache.liveRefs - live;
    delete[] held;
    CHECK(pin.node->refs == 1 && cache.liveRefs - live == delta - count * rounds);
    std::printf("text held=%d counted=%d after=%d node=%d\n", count * rounds, delta, cache.liveRefs - live, pin.node->refs);
}
} // namespace

int main(int argc, char** argv)
{
    CHECK(Jet::PString::Cache());
    if (argc == 2 && !std::strcmp(argv[1], "text")) {
        textOverlap(*Jet::PString::Cache());
        return 0;
    }
    CHECK(argc == 1);
    allocation();
    pool();
    {
        Jet::PackedHeapMP heap("JFP3");
        boundary(heap);
        strings(*Jet::PString::Cache(), heap);
    }
    std::puts("complete");
}
