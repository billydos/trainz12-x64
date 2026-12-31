#include "SaveScheduler.h"

#include <chrono>
#include <utility>

namespace Trainz {

SaveScheduler::SaveScheduler(Operation rotate, Operation writeTemp, Operation publish)
    : rotate(std::move(rotate)), writeTemp(std::move(writeTemp)), publish(std::move(publish)) {}

SaveScheduler::~SaveScheduler()
{
    if (worker.valid()) worker.wait();
}

void SaveScheduler::Touch(float now)
{
    std::lock_guard lock(index);
    clock = now;
    activity = now;
}

bool SaveScheduler::MarkDirty(unsigned mask, float now)
{
    std::lock_guard lock(index);
    if (closed) return false;
    clock = now;
    return SetDirty(mask, now);
}

bool SaveScheduler::SetDirty(unsigned mask, float now)
{
    // 447D60 tests the entire requested mask before testing bit zero.
    activity = now;
    changes |= mask;
    if ((dirty & mask) == mask) return true;
    dirty |= mask;
    if (!(mask & 1) || shutdown) return true;
    std::lock_guard disk(publication);
    return rotate();
}

unsigned SaveScheduler::Dirty()
{
    std::lock_guard lock(index);
    return dirty;
}

// 446FF0: defer notifications instead of waiting for an in-progress writer.
unsigned SaveScheduler::TakeChanges()
{
    std::unique_lock lock(index, std::try_to_lock);
    if (!lock) return 0;
    return std::exchange(changes, 0u);
}

bool SaveScheduler::Write()
{
    std::unique_lock lock(index);
    if (writeTemp()) {
        // 44B235 clears only the snapshot. 46B65C advances even if the rename fails.
        dirty = 0;
        lastWrite = clock.load();
        {
            // Reserve the temporary file against rotation before releasing readers (44B393).
            std::lock_guard disk(publication);
            lock.unlock();
            if (publish()) return true;
        }
        lock.lock();
    }
    SetDirty(1, clock.load());  // 46B632 / 46B7D7; keep any concurrent changes.
    return false;
}

void SaveScheduler::Start()
{
    worker = std::async(std::launch::async, &SaveScheduler::Write, this);
}

bool SaveScheduler::Join()
{
    if (worker.valid()) success = worker.get();
    return success;
}

bool SaveScheduler::Wait()
{
    std::lock_guard guard(control);
    return Join();
}

bool SaveScheduler::Tick(float now, float ipcElapsed, bool busy)
{
    clock = now;
    std::unique_lock guard(control, std::try_to_lock);
    if (!guard || busy) return false;
    if (worker.valid() && worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return false;
    Join();
    std::lock_guard lock(index);
    if (closed || !(dirty & 0x5b)) return false;
    if (lastWrite < 0) lastWrite = now;
    // 46B970/46B950: stored times are floats; x87 does not round the sums to float.
    const double delay = (dirty & 1) ? 15.0 : 120.0;
    if (!(ipcElapsed > 5.0f || activity + delay < now || lastWrite + 120.0 < now)) return false;
    Start();
    return true;
}

bool SaveScheduler::Flush(bool owner, bool stopping)
{
    std::lock_guard guard(control);
    if (!owner) return true;
    if (stopping) {
        std::lock_guard lock(index);
        shutdown = true;
    }
    Join();
    if (!Dirty()) return true;
    if (closed) return false;
    Start();  // 46B910 waits for the same worker as a timer write, without the timer mask.
    return Join();
}

bool SaveScheduler::Close()
{
    std::lock_guard guard(control);
    Join();
    {
        std::lock_guard lock(index);
        if (closed) return !dirty;
        closed = shutdown = true;
        if (!dirty) return true;
    }
    success = Write();  // 46C288 bypasses the worker.
    return success;
}

}  // namespace Trainz
