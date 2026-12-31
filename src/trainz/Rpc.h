#pragma once

#include "Stream.h"
#include "Transport.h"

#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace Trainz {

struct KUIDHash {
    size_t operator()(const KUID& id) const noexcept
    {
        return (unsigned(id.asset) << 5) ^ unsigned(id.author) ^ unsigned(id.revision);
    }
};

// Read-only during dispatch. A record's linked KUID (+18) is not the record key.
struct AssetIndex {
    std::unordered_map<KUID, KUID, KUIDHash> links;
    std::unordered_map<KUID, KUID, KUIDHash> mappings;
    std::map<std::pair<std::string, std::string>, std::string> settings;

    KUID ResolveRecordKUID(const KUID& id) const;
};

class RpcServer {
public:
    explicit RpcServer(const AssetIndex& index) : index(index) {}

    // One reader per accepted connection. Return the number of unclaimed requests cancelled on exit.
    size_t Serve(Connection socket);
    void RunWorker(std::stop_token stop);
    bool PumpMain();

private:
    struct Session;
    struct Pending {
        std::shared_ptr<Session> session;
        Frame request;
        unsigned long started;
    };
    void Process(Pending& job);
    const AssetIndex& index;
    std::mutex mutex;
    std::condition_variable_any work;
    std::deque<Pending> pending;
    size_t pendingBytes = 0;
    uint32_t nextConnection = 0;
};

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
