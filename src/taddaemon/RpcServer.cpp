#include "RpcServer.h"
#include "Stream.h"
#include "Commands.h"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace Trainz {

namespace {
// 472FB0. The containing pending request owns the input bytes until dispatch returns.
struct Transaction {
    bool queued;
    uint32_t connection, id, command;
    Jet::DynamicBuffer input, output;
    unsigned long started;

    ~Transaction()
    {
        const auto elapsed = static_cast<long>(Jet::Time::Ms() - started);
        if (elapsed > 1000)
            std::fprintf(stderr, "~TADServerTransaction> command=%d duration=%ld\n", static_cast<int>(command), elapsed);
    }
};
JET_LAYOUT32(sizeof(Transaction) == 0x44);
JET_LAYOUT32(offsetof(Transaction, input) == 0x10 && offsetof(Transaction, output) == 0x28);

bool Dispatch(const AssetIndex& index, Transaction& tx)
{
    TBuffer input(tx.input), output(tx.output);
    switch (tx.command) {
    case 0:  // 45C5D0: acknowledgement with no body
        return true;
    case 22: {
        const auto key = input.ReadKUID();
        if (input.Failed() || !input.AtEnd()) return false;
        return output.WriteKUID(index.ResolveRecordKUID(key)) == 4 && !output.Failed();
    }
    case 102: {
        auto section = input.ReadString();
        auto key = input.ReadString();
        if (input.Failed() || !input.AtEnd()) return false;
        const auto entry = index.settings.find({std::move(section), std::move(key)});
        // Missing settings produce a non-null empty PString, including the terminating NUL.
        return output.WriteString(entry == index.settings.end() ? std::string_view("") : entry->second);
    }
    default:
        std::fprintf(stderr, "Unsupported TAD handler: %s (%u)\n", FindCommand(tx.command)->name, tx.command);
        return false;
    }
}
}  // namespace

struct RpcServer::Session {
    Connection socket;
    uint32_t id;
    std::mutex writes;
    explicit Session(Connection s) : socket(std::move(s)) {}
};

void RpcServer::Process(Pending& job)
{
    auto& session = *job.session;
    auto& request = job.request;
    auto& body = request.payload;
    Transaction tx{session.socket.SessionFlag() != 0, session.id, request.id, request.command,
                   {body.data(), static_cast<unsigned long>(body.size()), true}, {}, job.started};
    if (!FindCommand(tx.command)) {
        std::fprintf(stderr, "TADServerTransaction::Process> unknown commandID=%u\n", tx.command);
        return;
    }
    if (!Dispatch(index, tx)) {
        std::fprintf(stderr, "TADServerTransaction::Process> clientTransactionID=%u failed (commandID=%u)\n",
                     tx.id, tx.command);
        session.socket.Shutdown();
    } else if (tx.id) {
        std::lock_guard lock(session.writes);
        if (!session.socket.SendReply(tx.id, {tx.output.data, tx.output.size})) session.socket.Shutdown();
    }
}

size_t RpcServer::Serve(Connection socket)
{
    auto session = std::make_shared<Session>(std::move(socket));
    {
        std::lock_guard lock(mutex);
        session->id = ++nextConnection;
    }
    Frame request;
    unsigned long started;
    while (session->socket.ReadRequest(request, &started)) {
        Pending job{session, std::move(request), started};
        if (!session->socket.SessionFlag()) {
            Process(job);
            continue;
        }
        {
            std::lock_guard lock(mutex);
            // Bound queued memory even when many individually valid frames arrive before a worker.
            if (pending.size() >= 4096 || job.request.payload.size() > 64 * 1024 * 1024 - pendingBytes) break;
            pendingBytes += job.request.payload.size();
            pending.push_back(std::move(job));
        }
        work.notify_one();
    }
    // 4732F0 cancels only work not already claimed. Keep the socket object alive for in-flight workers.
    session->socket.Shutdown();
    std::lock_guard lock(mutex);
    return std::erase_if(pending, [&](const Pending& job) {
        if (job.session != session) return false;
        pendingBytes -= job.request.payload.size();
        return true;
    });
}

void RpcServer::RunWorker(std::stop_token stop)
{
    for (;;) {
        std::unique_lock lock(mutex);
        if (!work.wait(lock, stop, [&] { return !pending.empty(); }) || stop.stop_requested()) return;
        Pending job = std::move(pending.front());
        pending.pop_front();
        pendingBytes -= job.request.payload.size();
        lock.unlock();
        Process(job);
    }
}

bool RpcServer::PumpMain()
{
    // 57BEE0: skip jobs whose exclusion bits intersect the current thread mask.
    std::unique_lock lock(mutex);
    const auto it = std::find_if(pending.begin(), pending.end(), [](const Pending& job) {
        return !(QueueClass(job.request.command) & 0x10);
    });
    if (it == pending.end()) return false;
    Pending job = std::move(*it);
    pending.erase(it);
    pendingBytes -= job.request.payload.size();
    lock.unlock();
    Process(job);
    return true;
}

}  // namespace Trainz
