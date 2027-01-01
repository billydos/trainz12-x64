#pragma once

#include <atomic>
#include <functional>
#include <future>
#include <mutex>

namespace Trainz {

class SaveScheduler {
public:
    // One writer at a time. No operation runs under the reader lock.
    using Operation = std::function<bool()>;
    SaveScheduler(Operation writeTemp, Operation rotate, Operation publish);
    ~SaveScheduler();

    std::recursive_mutex& Mutex() { return index; }
    void Touch(float now);
    // A zero notice mask still schedules a save at the age limit.
    bool MarkDirty(unsigned mask, float now);
    unsigned Dirty();
    unsigned TakeChanges();

    // Call outside Mutex(). Tick returns true only when it starts a worker.
    bool Tick(float now, float ipcElapsed = 0, bool busy = false);
    bool Wait();
    bool Flush();
    bool Close();  // Join and save remaining changes inline. Destruction only joins.

private:
    void Advance(float now);
    bool Write();
    bool Start();
    bool Join();

    Operation writeTemp, rotate, publish;
    std::recursive_mutex index;
    unsigned dirty = 0, saving = 0, changes = 0;
    float activity = 0, oldest = 0, lastWrite = -1;
    double retryAt = 0;
    bool closed = false;
    std::atomic<float> clock{0};

    std::mutex control;
    std::future<bool> worker;
    bool success = true;
};

}  // namespace Trainz
