#pragma once

#include <atomic>
#include <functional>
#include <future>
#include <mutex>

namespace Trainz {

class SaveScheduler {
public:
    // Operations report errors by returning false. Only rotate and writeTemp hold Mutex().
    // publish must not enter the index: a mutation can be waiting to rotate the new primary.
    using Operation = std::function<bool()>;
    SaveScheduler(Operation rotate, Operation writeTemp, Operation publish);
    ~SaveScheduler();

    std::recursive_mutex& Mutex() { return index; }
    void Touch(float now);
    bool MarkDirty(unsigned mask, float now);
    unsigned Dirty();
    unsigned TakeChanges();

    // Call outside Mutex(). Tick returns true only when it starts a worker.
    bool Tick(float now, float ipcElapsed = 0, bool busy = false);
    bool Wait();
    bool Flush(bool owner = true, bool stopping = false);
    bool Close();  // Join and save remaining changes inline. Destruction only joins.

private:
    bool SetDirty(unsigned mask, float now);
    bool Write();
    void Start();
    bool Join();

    Operation rotate, writeTemp, publish;
    std::recursive_mutex index;
    std::mutex publication;
    unsigned dirty = 0, changes = 0;
    float activity = 0, lastWrite = -1;
    bool shutdown = false, closed = false;
    std::atomic<float> clock{0};

    std::mutex control;
    std::future<bool> worker;
    bool success = true;
};

}  // namespace Trainz
