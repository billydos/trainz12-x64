#include "SaveScheduler.h"

#include <algorithm>
#include <stdexcept>
#include <chrono>
#include <utility>

namespace Trainz {

SaveScheduler::SaveScheduler(Operation writeTemp, Operation rotate, Operation publish)
    : writeTemp(std::move(writeTemp)), rotate(std::move(rotate)), publish(std::move(publish)) {}

SaveScheduler::~SaveScheduler()
{
    if (worker.valid()) worker.wait();
}

// A caller can sample time before waiting for the index. Don't rewind a writer's retry clock.
void SaveScheduler::Advance(float now)
{
    float previous = clock.load();
    while (previous < now && !clock.compare_exchange_weak(previous, now)) {}
}

void SaveScheduler::Touch(float now)
{
    std::lock_guard lock(index);
    Advance(now);
    activity = std::max(activity, now);
}

bool SaveScheduler::MarkDirty(unsigned mask, float now)
{
    std::lock_guard lock(index);
    if (closed) return false;
    Advance(now);
    if (!dirty) oldest = now;
    activity = std::max(activity, now);
    changes |= mask;
    dirty |= mask ? mask : 0x100u;  // Internal only, outside the eight notice bits.
    return true;
}

unsigned SaveScheduler::Dirty()
{
    std::lock_guard lock(index);
    return dirty | saving;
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
    float since;
    {
        std::lock_guard lock(index);
        since = oldest;
        saving = std::exchange(dirty, 0u);
    }
    // A second edit of the same bit belongs to the next generation.
    bool saved = false;
    try {
        if (writeTemp()) {
            lastWrite = clock.load();  // 46B65C: before rename. Tick joins before reading it.
            saved = rotate() && publish();
        }
    } catch (const std::bad_alloc&) {
        // A Win32 snapshot can exhaust address space. Keep the entire batch pending.
    } catch (const std::length_error&) {
        // An oversized field must not terminate the worker or clear its dirty bits.
    }
    std::lock_guard lock(index);
    if (!saved) {
        oldest = since;
        dirty |= saving;
        retryAt = clock.load() + 5.0;
    } else {
        retryAt = 0;
    }
    saving = 0;
    return saved;
}

bool SaveScheduler::Start()
{
    try {
        worker = std::async(std::launch::async, &SaveScheduler::Write, this);
        return true;
    } catch (const std::system_error&) {
        // Thread creation failed; the pending batch has not been claimed.
    } catch (const std::bad_alloc&) {
        // The future itself can fail to allocate.
    }
    retryAt = clock.load() + 5.0;
    success = false;
    return false;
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
    Advance(now);
    std::unique_lock guard(control, std::try_to_lock);
    if (!guard) return false;
    if (worker.valid() && worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return false;
    Join();
    std::unique_lock lock(index, std::try_to_lock);
    if (!lock || closed || !dirty || now < retryAt) return false;
    // Keep the unsaved-age bound even when the stock gates at 46B9E1–46BA55 defer work.
    if (!retryAt && oldest + 120.0 >= now) {
        if (busy || !(dirty & 0x5b)) return false;
        if (lastWrite < 0) lastWrite = now;
        const double delay = (dirty & 1) ? 15.0 : 120.0;
        if (!(ipcElapsed > 5.0f || activity + delay < now || lastWrite + 120.0 < now)) return false;
    }
    return Start();
}

bool SaveScheduler::Flush()
{
    std::lock_guard guard(control);
    Join();
    {
        std::lock_guard lock(index);
        if (!dirty) return true;
        if (closed || !Start()) return false;
    }
    return Join();
}

bool SaveScheduler::Close()
{
    std::lock_guard guard(control);
    Join();
    {
        std::lock_guard lock(index);
        if (closed) return !dirty;
        closed = true;
        if (!dirty) return true;
    }
    success = Write();  // 46C288 bypasses the worker.
    return success;
}

}  // namespace Trainz
