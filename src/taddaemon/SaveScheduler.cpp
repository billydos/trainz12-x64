#include "SaveScheduler.h"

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
    if (!dirty) oldest = now;
    activity = now;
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
        saved = writeTemp() && rotate() && publish();
    } catch (const std::bad_alloc&) {
        // A Win32 snapshot can exhaust address space. Keep the entire batch pending.
    } catch (const std::length_error&) {
        // An oversized field must not terminate the worker or clear its dirty bits.
    }
    std::lock_guard lock(index);
    if (!saved) {
        oldest = since;
        dirty |= saving;
        retryAt = clock.load() + 5.0f;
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
        return false;
    } catch (const std::bad_alloc&) {
        return false;
    }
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
    if (!guard) return false;
    if (worker.valid() && worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return false;
    Join();
    std::lock_guard lock(index);
    if (closed || !dirty || now < retryAt) return false;
    // Activity and busy work can delay the idle timer, never the age limit.
    const double delay = (dirty & 1) ? 15.0 : 120.0;
    if (!retryAt && oldest + 120.0 >= now &&
        (busy || !(dirty & 0x5b) || !(ipcElapsed > 5.0f || activity + delay < now))) return false;
    if (Start()) return true;
    retryAt = now + 5.0f;
    return false;
}

bool SaveScheduler::Flush()
{
    std::lock_guard guard(control);
    Join();
    if (!Dirty()) return true;
    if (closed) return false;
    return Start() && Join();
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
