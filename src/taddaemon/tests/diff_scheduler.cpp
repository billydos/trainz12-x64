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
    assert(saves.MarkDirty(0xa4, 0));
    assert(!saves.Tick(120, 6) && saves.Tick(Next(120), 6, true) && saves.Wait());
    assert(!saves.Dirty() && writes == 1);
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
        assert(!saves.Tick(22, 6));
        phase.arrive_and_wait();
    }
    assert(saves.Wait() && saves.Dirty() == 11);
    saves.Touch(139);
    assert(!saves.Tick(141) && saves.Tick(Next(141)) && saves.Wait());
    assert(writes == 2 && !saves.Dirty());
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
        if (attempts == 1) {
            phase.arrive_and_wait();
            phase.arrive_and_wait();
        }
        return false;
    });
    assert(failed.MarkDirty(2, 0) && failed.Tick(6, 6));
    phase.arrive_and_wait();
    assert(failed.MarkDirty(8, 7) && failed.Dirty() == 10);
    phase.arrive_and_wait();
    assert(!failed.Close() && !failed.Close());
    assert(attempts == 2 && failed.Dirty() == 10);
}
}  // namespace

int main()
{
    Activity();
    Gates();
    Retry();
    SilentMetadata();
    Contention();
    Shutdown();
}
