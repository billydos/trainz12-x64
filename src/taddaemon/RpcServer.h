#pragma once

#include "AssetIndex.h"
#include "Transport.h"

#include <condition_variable>
#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace Jet { class DynamicBuffer; }

namespace Trainz {

class AssetStore;

class RpcServer {
public:
    explicit RpcServer(const AssetIndex& index) : index(index) {}
    explicit RpcServer(AssetStore& store);

    // One reader per accepted connection. Return the number of unclaimed requests cancelled on exit.
    size_t Serve(Connection socket);
    void RunWorker(std::stop_token stop);
    bool PumpMain();
    bool Tick(float now, bool busy = false);
    bool Stopping();
    void Shutdown();

private:
    struct Session;
    struct Pending {
        std::shared_ptr<Session> session;
        Frame request;
        unsigned long started;
    };
    void Process(Pending& job);
    bool Validate(Pending& job, Jet::DynamicBuffer& output);
    bool HostCall(unsigned caller, Jet::DynamicBuffer& request, Jet::DynamicBuffer& reply);
    struct Tasks;
    std::shared_ptr<Tasks> tasks;
    bool stop = false, draining = false;
    std::vector<std::shared_ptr<Session>> sessions;
    std::condition_variable hostReply;
    double lastNotice = 0;
    const AssetIndex& index;
    AssetStore* store = nullptr;
    std::mutex mutex;
    std::condition_variable_any work;
    std::deque<Pending> pending;
    size_t pendingBytes = 0;
    uint32_t nextConnection = 0;
};

}  // namespace Trainz
