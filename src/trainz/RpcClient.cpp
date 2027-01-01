#include "RpcClient.h"

#include <utility>

namespace Trainz {

RpcClient::RpcClient(Connection s, std::function<void(Frame)> handler)
    : socket(std::move(s)), notify(std::move(handler)), receiver([this] { Receive(); }) {}

RpcClient::~RpcClient()
{
    // A notification callback may be blocked in SendOneWay. Abort rather than interleave the final word.
    std::unique_lock send(writes, std::try_to_lock);
    if (send) socket.Disconnect();
    Shutdown();
}

void RpcClient::Shutdown()
{
    {
        std::lock_guard lock(mutex);
        if (closed) return;
        closed = true;
    }
    socket.Shutdown();
    changed.notify_all();
}

bool RpcClient::SendOneWay(Frame& request)
{
    request.id = 0;
    std::lock_guard lock(writes);
    if (socket.SendRequest(request)) return true;
    Shutdown();
    return false;
}

bool RpcClient::Call(Frame& request)
{
    std::unique_lock lock(mutex);
    if (closed) return false;
    do { ++serial; } while (!serial || waiting.contains(serial));
    request.id = serial;
    waiting.insert(serial);
    lock.unlock();
    {
        std::lock_guard send(writes);
        if (!socket.SendRequest(request)) Shutdown();
    }
    lock.lock();
    changed.wait(lock, [&] { return closed || ready == request.id; });
    waiting.erase(request.id);
    if (closed) return false;
    lock.unlock();
    if (!socket.ReadPayload(request.payload)) {
        Shutdown();
        return false;
    }
    lock.lock();
    ready = 0;
    lock.unlock();
    changed.notify_all();
    return true;
}

void RpcClient::Receive()
{
    Frame frame;
    while (socket.ReadReplyHeader(frame.command, frame.id)) {
        if (frame.command == NoticeType) {
            if (!socket.ReadPayload(frame.payload)) break;
            if (notify) notify(std::move(frame));
            continue;
        }
        // G:831C50 reads just the tag and ID. The matching caller owns the next length and body.
        std::unique_lock lock(mutex);
        if (closed || frame.command != ReplyType || !waiting.contains(frame.id)) break;
        ready = frame.id;
        changed.notify_all();
        changed.wait(lock, [&] { return closed || !ready; });
        if (closed) break;
    }
    Shutdown();
}

}  // namespace Trainz
