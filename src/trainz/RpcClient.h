#pragma once

#include "Transport.h"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <unordered_set>

namespace Trainz {

class RpcClient {
public:
    // Notification callbacks run on the receiver thread and must not wait for a reply.
    explicit RpcClient(Connection socket, std::function<void(Frame)> notify = {});
    ~RpcClient();
    bool Call(Frame& request);  // replaces the payload with the reply, assigns a nonzero ID
    bool SendOneWay(Frame& request);
    void Shutdown();

private:
    void Receive();
    Connection socket;
    std::function<void(Frame)> notify;
    std::mutex writes, mutex;
    std::condition_variable changed;
    std::unordered_set<uint32_t> waiting;
    uint32_t serial = 0, ready = 0;
    bool closed = false;
    std::jthread receiver;
};

}  // namespace Trainz
