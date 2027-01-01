#undef NDEBUG
#include "../SaveScheduler.h"

#include <barrier>
#include <cassert>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <thread>

namespace {
using Trainz::SaveScheduler;

bool Ok() { return true; }
float Next(float time) { return std::nextafter(time, time + 1.0f); }

void Activity()
{
    int rotations = 0, writes = 0;
    SaveScheduler saves([&] { ++writes; return true; }, [&] { ++rotations; return true; }, Ok);
    assert(saves.MarkDirty(1, 0) && saves.Dirty() == 1);
    assert(saves.MarkDirty(3, 1) && saves.MarkDirty(1, 10) && !rotations);
    assert(!saves.Tick(25));
    saves.Touch(20);
    assert(!saves.Tick(35));
    assert(saves.Tick(Next(35)) && saves.Wait());
    assert(!saves.Dirty() && writes == 1 && rotations == 1);
    assert(saves.Close() && writes == 1);

    // Both sums would round up to the very float that must trigger the write.
    SaveScheduler fast(Ok, Ok, Ok), slow(Ok, Ok, Ok);
    assert(fast.MarkDirty(1, 0.0000007f));
    assert(!fast.Tick(15) && fast.Tick(Next(15)) && fast.Wait());
    assert(slow.MarkDirty(2, 0.000004f) && !slow.Tick(0.000004f));
    slow.Touch(10);
    assert(!slow.Tick(120) && slow.Tick(Next(120)) && slow.Wait());
}

void Gates()
{
    const auto caller = std::this_thread::get_id();
    int writes = 0;
    SaveScheduler saves([&] {
        assert(std::this_thread::get_id() != caller);
        ++writes;
        return true;
    }, Ok, Ok);
    assert(saves.MarkDirty(0xa4, 380));
    assert(!saves.Tick(500, 6) && saves.Tick(Next(500), 6, true) && saves.Wait());
    assert(!saves.Dirty() && writes == 1);
    for (unsigned bit : {1u, 2u, 8u, 0x10u, 0x40u}) {
        assert(saves.MarkDirty(bit, 501));
        assert(!saves.Tick(501, 6, true));
        assert(!saves.Tick(501, 5));
        assert(saves.Tick(501, Next(5)) && saves.Wait());
    }
    assert(writes == 6);
    // A long clean interval counts towards the stock last-write deadline, not the age bound.
    assert(saves.MarkDirty(2, 621));
    assert(!saves.Tick(621) && !saves.Tick(Next(621), 0, true));
    assert(saves.Tick(Next(621)) && saves.Wait() && writes == 7);
    assert(saves.MarkDirty(4, 800) && !saves.Tick(800, 6));
    assert(saves.Flush() && saves.Close() && writes == 8);

    SaveScheduler delayed(Ok, Ok, Ok);
    assert(delayed.MarkDirty(2, 1));
    assert(!delayed.Tick(1, 0, true));
    delayed.Touch(100);
    assert(!delayed.Tick(121) && delayed.Tick(Next(121), 0, true) && delayed.Wait());
}

void Retry()
{
    int rotations = 0, writes = 0, publications = 0;
    SaveScheduler saves([&] { return ++writes != 1; }, [&] { return ++rotations != 1; },
                        [&] { return ++publications != 1; });
    assert(saves.MarkDirty(2, 0) && !saves.Tick(0));
    assert(!saves.Tick(120) && saves.Tick(121) && !saves.Wait());
    assert(saves.Dirty() == 2 && !rotations && !publications);
    assert(saves.MarkDirty(8, 122) && !saves.Tick(125, 6));
    assert(saves.Tick(126) && !saves.Wait() && saves.Dirty() == 10 && !publications);
    assert(saves.Tick(131) && !saves.Wait() && saves.Dirty() == 10 && publications == 1);
    assert(saves.Tick(136) && saves.Wait() && !saves.Dirty());
    assert(writes == 4 && rotations == 3 && publications == 2);

    // The next float below the retry deadline must not trigger a write.
    int attempts = 0;
    SaveScheduler rounded([&] {
        if (++attempts == 1) throw std::length_error("snapshot");
        return true;
    }, Ok, Ok);
    assert(rounded.MarkDirty(1, 0.0000002f) && !rounded.Flush());
    assert(!rounded.Tick(5, 6) && rounded.Tick(Next(5), 0, true) && rounded.Wait());
    assert(!rounded.Dirty() && attempts == 2);
}

void RetryGeneration()
{
    std::barrier phase(2);
    int writes = 0;
    SaveScheduler saves([&] {
        if (++writes <= 2) {
            phase.arrive_and_wait();
            phase.arrive_and_wait();
        }
        if (writes == 1) throw std::bad_alloc();
        return true;
    }, Ok, Ok);
    assert(saves.MarkDirty(8, 1) && saves.Tick(1, 6));
    phase.arrive_and_wait();
    assert(saves.TakeChanges() == 8 && !saves.Tick(20));
    assert(saves.MarkDirty(2, 18));  // Arrived with an older timestamp than the last tick.
    phase.arrive_and_wait();
    assert(!saves.Wait() && saves.Dirty() == 10 && saves.TakeChanges() == 2);
    assert(!saves.Tick(24, 6) && saves.Tick(25, 0, true));
    phase.arrive_and_wait();
    assert(saves.MarkDirty(2, 26));
    phase.arrive_and_wait();
    assert(saves.Wait() && saves.Dirty() == 2 && saves.TakeChanges() == 2);
    assert(!saves.Tick(26) && saves.Tick(26, 6) && saves.Wait());
    assert(!saves.Dirty() && !saves.TakeChanges() && writes == 3);
}

void SilentMetadata()
{
    int writes = 0;
    SaveScheduler saves([&] { return ++writes != 1; }, Ok, Ok);
    assert(saves.MarkDirty(0, 1) && !saves.TakeChanges());
    assert(!saves.Tick(121, 6) && saves.Tick(Next(121), 6, true) && !saves.Wait());
    assert(saves.Dirty() && !saves.TakeChanges() && !saves.Tick(125));
    assert(saves.Tick(127) && saves.Wait() && !saves.Dirty());
    assert(saves.MarkDirty(2, 128) && saves.MarkDirty(0, 129));
    assert(saves.TakeChanges() == 2 && saves.Close() && writes == 3);
}

void Contention()
{
    std::barrier phase(2);
    SaveScheduler pending(Ok, Ok, Ok);
    std::jthread editor([&] {
        std::lock_guard lock(pending.Mutex());
        assert(pending.MarkDirty(1, 1));
        phase.arrive_and_wait();
        phase.arrive_and_wait();
    });
    phase.arrive_and_wait();
    assert(!pending.TakeChanges() && !pending.Tick(17));
    phase.arrive_and_wait();
    editor.join();
    assert(pending.TakeChanges() == 1 && pending.Tick(17) && pending.Wait());

    int writes = 0;
    auto pause = [&] {
        if (writes == 1) {
            phase.arrive_and_wait();
            phase.arrive_and_wait();
        }
        return true;
    };
    SaveScheduler saves([&] { ++writes; return pause(); }, pause, pause);
    assert(saves.MarkDirty(2, 0) && saves.Tick(6, 6));
    for (unsigned bit : {2u, 1u, 8u}) {
        phase.arrive_and_wait();
        std::unique_lock query(saves.Mutex(), std::try_to_lock);
        assert(query && (saves.Dirty() & 2) && saves.MarkDirty(bit, 21));
        query.unlock();
        assert(!saves.Tick(22, 6));
        phase.arrive_and_wait();
    }
    assert(saves.Wait() && saves.Dirty() == 11);
    saves.Touch(139);
    assert(!saves.Tick(141) && saves.Tick(Next(141)) && saves.Wait());
    assert(writes == 2 && !saves.Dirty());
}

void CloseDuringCapture()
{
    std::barrier phase(2);
    int writes = 0, publications = 0;
    SaveScheduler saves([&] {
        if (++writes == 1) {
            phase.arrive_and_wait();
            phase.arrive_and_wait();
        }
        return true;
    }, Ok, [&] { ++publications; return true; });
    assert(saves.MarkDirty(2, 0) && saves.Tick(6, 6));
    phase.arrive_and_wait();
    assert(saves.TakeChanges() == 2);
    assert(saves.MarkDirty(2, 7) && saves.MarkDirty(0x40, 8) && saves.MarkDirty(0, 9));
    auto closing = std::async(std::launch::async, [&] { return saves.Close(); });
    phase.arrive_and_wait();
    assert(closing.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    assert(closing.get() && writes == 2 && publications == 2 && !saves.Dirty());
    // Joining and draining two saves must not consume or duplicate the pending change notice.
    assert(saves.TakeChanges() == 0x42 && !saves.TakeChanges());
}

void Shutdown()
{
    const auto caller = std::this_thread::get_id();
    int writes = 0, rotations = 0;
    SaveScheduler saves([&] {
        ++writes;
        assert((writes == 2) == (std::this_thread::get_id() == caller));
        return true;
    }, [&] { ++rotations; return true; }, [&] { return writes == 2; });
    assert(saves.MarkDirty(4, 1) && !saves.Flush());
    assert(rotations == 1 && saves.Dirty() == 4);
    assert(saves.Close() && saves.Close() && writes == 2);
    assert(!saves.MarkDirty(1, 2) && !saves.Tick(200, 6));

    std::barrier phase(2);
    int attempts = 0;
    SaveScheduler failed([&] {
        ++attempts;
        return true;
    }, Ok, [&] {
        phase.arrive_and_wait();
        phase.arrive_and_wait();
        return false;
    });
    assert(failed.MarkDirty(2, 0) && failed.Tick(6, 6));
    phase.arrive_and_wait();
    assert(failed.MarkDirty(8, 7) && failed.Dirty() == 10);
    phase.arrive_and_wait();
    std::jthread closing([&] { assert(!failed.Close()); });
    phase.arrive_and_wait();  // Inline retry: no new generation may start.
    assert(!failed.MarkDirty(1, 8) && !failed.Tick(130, 6) && failed.Dirty() == 10);
    phase.arrive_and_wait();
    closing.join();
    assert(!failed.Close() && !failed.Flush() && !failed.Wait());
    assert(attempts == 2 && failed.Dirty() == 10);
}
}  // namespace

int main()
{
    Activity();
    Gates();
    Retry();
    SilentMetadata();
    RetryGeneration();
    Contention();
    CloseDuringCapture();
    Shutdown();
}
