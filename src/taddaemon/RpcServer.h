#pragma once

#include "AssetIndex.h"
#include "Transport.h"

#include <condition_variable>
#include <atomic>
#include <deque>
#include <filesystem>
#include <memory>
#include <optional>
#include <mutex>
#include <thread>

namespace Jet { class DynamicBuffer; }

namespace Trainz {

class AssetStore;

class RpcServer {
public:
    explicit RpcServer(const AssetIndex& index) : index(index) {}
    using HostLauncher = bool (*)(const std::filesystem::path&, bool minimized);
    explicit RpcServer(AssetStore& store, HostLauncher launch = nullptr);

    void Ready();
    // One reader per accepted connection. Return the number of unclaimed requests cancelled on exit.
    size_t Serve(Connection socket);
    void RunWorker(std::stop_token stop);
    void RunValidation();
    bool ValidateNext();
    bool PumpMain();
    bool Tick(float now, bool busy = false);
    bool Stopping();
    bool HasClients();
    void Shutdown();

private:
    struct Session;
    struct Pending {
        std::shared_ptr<Session> session;
        Frame request;
        unsigned long started;
    };
    void Process(Pending& job);
    void Broadcast(uint32_t changes);
    bool Notify(unsigned owner, unsigned event, std::span<const uint8_t> body);
    bool ServeIndependentRead(const Session& editor);
    bool Validate(Pending& job, Jet::DynamicBuffer& output);
    std::optional<bool> CheckPackage(unsigned caller, const std::string& package, const std::string& path,
                                     Jet::DynamicBuffer& result, uint8_t& flags);
    bool HostCall(unsigned caller, Jet::DynamicBuffer& request, Jet::DynamicBuffer& reply, unsigned attempts);
    struct Tasks;
    std::shared_ptr<Tasks> tasks;
    bool stop = false, drainAnnounced = false, draining = false;
    HostLauncher launchHost = nullptr;
    bool ready = false;
    bool starting = false;
    bool hostMinimized = false;
    size_t counted = 0;
    std::vector<std::shared_ptr<Session>> sessions;
    std::condition_variable hostReply;
    double lastNotice = 0;
    size_t validationEnd = SIZE_MAX;
    uint64_t exhaustedRevision = 0;
    std::atomic<unsigned> indexWaiters{0};
    const AssetIndex& index;
    AssetStore* store = nullptr;
    std::mutex mutex;
    std::condition_variable_any work;
    std::deque<Pending> pending;
    size_t pendingBytes = 0;
    uint32_t nextConnection = 0;
};

}  // namespace Trainz
