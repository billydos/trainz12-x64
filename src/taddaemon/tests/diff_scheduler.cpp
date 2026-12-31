#undef NDEBUG
#include "../SaveScheduler.h"

#include <barrier>
#include <cassert>
#include <cmath>
#include <thread>

namespace {
using Trainz::SaveScheduler;

bool Ok() { return true; }
float Next(float time) { return std::nextafter(time, time + 1.0f); }

void Activity()
{
    int rotations = 0, writes = 0;
    SaveScheduler saves([&] { ++rotations; return false; }, [&] { ++writes; return true; }, Ok);
    assert(!saves.MarkDirty(1, 0) && saves.Dirty() == 1);
    assert(!saves.MarkDirty(3, 1) && rotations == 2);
    assert(saves.MarkDirty(1, 10) && rotations == 2);
    assert(!saves.Tick(25));
    saves.Touch(20);
    assert(!saves.Tick(35));
    assert(saves.Tick(Next(35)) && saves.Wait());
    assert(!saves.Dirty() && writes == 1);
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
    SaveScheduler saves(Ok, [&] {
        assert(std::this_thread::get_id() != caller);
        ++writes;
        return true;
    }, Ok);
    assert(saves.MarkDirty(0xa4, 0));
    assert(!saves.Tick(500, 6));
    assert(saves.Flush(false) && saves.Dirty() == 0xa4 && !writes);
    assert(saves.Flush() && !saves.Dirty() && writes == 1);
    for (unsigned bit : {1u, 2u, 8u, 0x10u, 0x40u}) {
        assert(saves.MarkDirty(bit, 501));
        assert(!saves.Tick(501, 6, true));
        assert(!saves.Tick(501, 5));
        assert(saves.Tick(501, Next(5)) && saves.Wait());
    }
    assert(writes == 6);

    SaveScheduler delayed(Ok, Ok, Ok);
    assert(delayed.MarkDirty(2, 1));
    assert(!delayed.Tick(1, 0, true));
    delayed.Touch(100);
    assert(!delayed.Tick(100) && !delayed.Tick(122));
    delayed.Touch(219);
    assert(!delayed.Tick(220) && delayed.Tick(Next(220)) && delayed.Wait());
}

void Retry()
{
    int rotations = 0, writes = 0, publications = 0;
    SaveScheduler saves([&] { ++rotations; return true; }, [&] { return ++writes != 1; },
                        [&] { return ++publications != 1; });
    assert(saves.MarkDirty(2, 0) && !saves.Tick(0));
    assert(!saves.Tick(120) && saves.Tick(Next(120)) && !saves.Wait());
    assert(saves.Dirty() == 3 && rotations == 1 && !publications);
    // A failed write did not reset the cap. A failed rename does.
    assert(saves.Tick(121) && !saves.Wait());
    assert(saves.Dirty() == 1 && rotations == 2 && publications == 1);
    saves.Touch(240);
    assert(!saves.Tick(241) && saves.Tick(Next(241)) && saves.Wait());
    assert(!saves.Dirty() && writes == 3 && publications == 2);
}

void Contention()
{
    std::barrier phase(2);
    std::atomic<bool> publishing = false;
    int writes = 0, rotations = 0;
    SaveScheduler saves([&] {
        assert(!publishing);
        ++rotations;
        return true;
    }, [&] {
        if (++writes == 1) {
            phase.arrive_and_wait();
            phase.arrive_and_wait();
        }
        return true;
    }, [&] {
        if (writes == 1) {
            publishing = true;
            phase.arrive_and_wait();
            phase.arrive_and_wait();
            publishing = false;
        }
        return true;
    });
    assert(saves.MarkDirty(2, 0) && saves.Tick(6, 6));
    phase.arrive_and_wait();
    assert(!saves.Mutex().try_lock());
    assert(!saves.Tick(20, 6));
    phase.arrive_and_wait();
    phase.arrive_and_wait();
    {
        std::unique_lock query(saves.Mutex(), std::try_to_lock);
        assert(query && !saves.Dirty());
        assert(saves.MarkDirty(2, 21));
    }
    assert(!saves.Tick(22, 6));
    std::promise<void> acquired;
    std::jthread mutation([&] {
        std::lock_guard lock(saves.Mutex());
        acquired.set_value();
        assert(saves.MarkDirty(1, 23));
    });
    acquired.get_future().wait();
    phase.arrive_and_wait();
    mutation.join();
    assert(saves.Wait() && saves.Dirty() == 3 && rotations == 1);
    saves.Touch(139);
    assert(!saves.Tick(140) && saves.Tick(Next(140)) && saves.Wait());
    assert(writes == 2 && !saves.Dirty());
}

void Shutdown()
{
    const auto caller = std::this_thread::get_id();
    int writes = 0, rotations = 0;
    SaveScheduler saves([&] { ++rotations; return true; }, [&] {
        ++writes;
        assert((writes == 2) == (std::this_thread::get_id() == caller));
        return true;
    }, [&] { return writes == 2; });
    assert(saves.MarkDirty(4, 1) && !saves.Flush(true, true));
    assert(!rotations && saves.Dirty() == 1);
    assert(saves.Close() && saves.Close() && writes == 2);
    assert(!saves.MarkDirty(1, 2) && !saves.Tick(200, 6));

    std::barrier phase(2);
    int attempts = 0;
    SaveScheduler failed(Ok, [&] {
        if (++attempts == 2) assert(failed.Dirty() == 9);
        return true;
    }, [&] {
        if (attempts == 1) {
            phase.arrive_and_wait();
            phase.arrive_and_wait();
        }
        return false;
    });
    assert(failed.MarkDirty(2, 0) && failed.Tick(6, 6));
    phase.arrive_and_wait();
    assert(failed.MarkDirty(8, 7));
    phase.arrive_and_wait();
    assert(!failed.Close() && !failed.Close());
    assert(attempts == 2 && failed.Dirty() == 1);
}
}  // namespace

int main()
{
    Activity();
    Gates();
    Retry();
    Contention();
    Shutdown();
}
