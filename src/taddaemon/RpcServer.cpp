#include "RpcServer.h"
#include "AssetFilter.h"
#include "AssetState.h"
#include "AssetStore.h"
#include "Stream.h"
#include "Commands.h"

#include <algorithm>
#include <chrono>
#include <optional>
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

bool Dispatch(const AssetIndex& index, AssetStore* store, Transaction& tx)
{
    TBuffer input(tx.input), output(tx.output);
    if (IsAssetQuery(tx.command)) return DispatchAssetQuery(tx.command, index, input, output);
    if (store && (tx.command == 5 || tx.command == 8 || (tx.command >= 50 && tx.command <= 55) ||
                  tx.command == 103 || tx.command == 105 || tx.command == 107))
        return store->Update(tx.command, input, output);
    const auto& archives = index.tables.archives;
    switch (tx.command) {
    case 0:  // 45C5D0: acknowledgement with no body
        return true;
    case 2:
        return FilterAssets(index, input, output);
    case 22: {
        const auto key = input.ReadKUID();
        if (input.Failed() || !input.AtEnd()) return false;
        return output.WriteKUID(index.ResolveRecordKUID(key)) == 4 && !output.Failed();
    }
    case 100: {
        const auto section = input.ReadString();
        return !input.Failed() && input.AtEnd() && index.tables.WriteSection(output, section);
    }
    case 102:
    case 104:
    case 106: {
        auto section = input.ReadString();
        auto key = input.ReadString();
        const unsigned fallback = tx.command == 104 ? input.Read32() : 0;
        if (input.Failed() || !input.AtEnd()) return false;
        if (tx.command == 104) return output.Write32(index.tables.ReadWord(section, key, fallback)) == 4;
        if (tx.command == 106) return output.WriteKUID(index.tables.ReadKUID(section, key)) == 4 && !output.Failed();
        const auto entry = index.settings.find({std::move(section), std::move(key)});
        // Missing settings produce a non-null empty PString, including the terminating NUL.
        return output.WriteString(entry == index.settings.end() ? std::string_view("") : entry->second);
    }
    case 190:  // 460C60: archive handles, not ordinal positions.
        if (!input.AtEnd() || output.Write32(static_cast<unsigned>(archives.size())) != 4) return false;
        for (const auto& row : archives) if (output.Write32(row.word120) != 4) return false;
        return true;
    case 191: {
        Jet::File::Path wanted(input.ReadString().c_str());
        if (input.Failed() || !input.AtEnd()) return false;
        wanted.ReplaceForwardSlashes();
        for (const auto& row : archives) {
            Jet::File::Path path(row.path.c_str());
            path.ReplaceForwardSlashes();
            if (Jet::File::Path::IsEqual(path.text, wanted.text)) return output.Write32(row.word120) == 4;
        }
        return output.Write32(0) == 4;
    }
    case 198:
    case 200:
    case 201: {
        const auto handle = input.Read32();
        const auto it = std::find_if(archives.begin(), archives.end(), [handle](const auto& a) {
            return a.word120 == handle;
        });
        const bool found = it != archives.end();
        if (tx.command == 201) {
            const auto key = input.ReadKUID();
            const uint8_t member = found && std::find(it->assets.begin(), it->assets.end(), key) != it->assets.end();
            return !input.Failed() && input.AtEnd() && output.Write(&member, 1) == 1;
        }
        if (input.Failed() || !input.AtEnd()) return false;
        if (tx.command == 198) return output.WriteString(found ? std::string_view(it->label) : "");
        return output.Write32(found ? it->word08 : 0) == 4 &&
               output.WriteString(found ? std::string_view(it->path) : "");
    }
    default:
        std::fprintf(stderr, "Unsupported TAD handler: %s (%u)\n", FindCommand(tx.command)->name, tx.command);
        return false;
    }
}
}  // namespace

RpcServer::RpcServer(AssetStore& db) : index(db.Index()), store(&db) {}

struct RpcServer::Session {
    Connection socket;
    uint32_t id;
    std::mutex writes;
    bool host = false, waiting = false, disconnected = false;
    std::optional<bool> result;
    explicit Session(Connection s) : socket(std::move(s)) {}
};

namespace {
// 59CD80 / 573DB0: a versioned diagnostic list precedes the validation result.
bool HostResult(TStream& input, bool& result)
{
    if (input.Read32() != 0) return false;
    const unsigned count = input.Read32();
    if (input.Failed() || count > (input.Size() - input.Position()) / 12) return false;
    for (unsigned i = 0; i < count; ++i) {
        input.Read32();
        input.ReadString();
        if (input.Read32()) {
            input.ReadString();
            input.ReadString();
        }
        if (input.Failed()) return false;
    }
    uint8_t byte;
    if (input.Read(&byte, 1) != 1 || !input.AtEnd()) return false;
    result = byte != 0;
    return true;
}
} // namespace

// 476794 / 45AAD0: at most two attempts. A host connection identifies its own outstanding job.
bool RpcServer::Validate(Pending& job, Jet::DynamicBuffer& output)
{
    auto& payload = job.request.payload;
    Jet::DynamicBuffer request(payload.data(), static_cast<unsigned>(payload.size()), true);
    TBuffer input(request), reply(output);
    const auto package = input.ReadString();
    const auto path = input.ReadString();
    if (input.Failed() || !input.AtEnd() || path.empty() || path.size() >= 260 ||
        path.front() == '\\' || path.front() == '/' || path.find(':') != path.npos ||
        path.find("..") != path.npos || (package != "local" && package != "original" && package != "editing"))
        return false;
    Jet::DynamicBuffer data;
    TBuffer body(data);
    if (body.Write32(0) != 4 || !body.WriteString(package) || !body.WriteString(path)) return false;
    uint8_t valid = 0;
    std::unique_lock lock(mutex);
    for (int attempt = 0; attempt < 2; ++attempt) {
        const auto it = std::find_if(sessions.begin(), sessions.end(), [&](const auto& peer) {
            return peer->host && peer != job.session && !peer->waiting && !peer->disconnected;
        });
        if (it == sessions.end()) break;
        auto peer = *it;
        peer->waiting = true;
        peer->result.reset();
        lock.unlock();
        bool sent;
        {
            std::lock_guard writer(peer->writes);
            sent = peer->socket.SendNotice(1, {data.data, data.size});
        }
        lock.lock();
        if (sent) hostReply.wait_for(lock, std::chrono::milliseconds(600000), [&] {
            return peer->result || peer->disconnected || job.session->disconnected;
        });
        peer->waiting = false;
        if (peer->result) {
            valid = *peer->result;
            break;
        }
        // Do not attribute a late reply to a later request.
        peer->host = false;
        if (job.session->disconnected) break;
    }
    return reply.Write(&valid, 1) == 1;
}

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
    const auto process = [&] {
        if (tx.command == 38) return Validate(job, tx.output);
        if (tx.command == 140) {
            if (!body.empty()) return false;
            std::lock_guard lock(mutex);
            session.host = true;
            return true;
        }
        if (tx.command == 141) {
            TBuffer input(tx.input);
            bool result;
            if (!HostResult(input, result)) return false;
            std::lock_guard lock(mutex);
            if (session.waiting && !session.result) {
                session.result = result;
                hostReply.notify_all();
            }
            return true;
        }
        if (!store) return Dispatch(index, nullptr, tx);
        std::lock_guard lock(store->Mutex());
        if (tx.command == 22) store->Touch();  // 4B6DD0 -> 44E6F0; unrelated reads do not defer saving.
        return Dispatch(index, store, tx);
    };
    if (!process()) {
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
        sessions.push_back(session);
    }
    Frame request;
    unsigned long started;
    while (session->socket.ReadRequest(request, &started)) {
        Pending job{session, std::move(request), started};
        if (!session->socket.SessionFlag() || job.request.command == 141) {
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
    session->disconnected = true;
    std::erase(sessions, session);
    hostReply.notify_all();
    return std::erase_if(pending, [&](const Pending& job) {
        if (job.session != session) return false;
        pendingBytes -= job.request.payload.size();
        return true;
    });
}

bool RpcServer::Tick(float now, bool busy)
{
    if (!store) return false;
    const bool started = store->Tick(now, busy);
    // 46ABC0: one main-loop sender, coalescing changes for five seconds between notices.
    if (now < lastNotice + 5.0) return started;
    const unsigned changes = store->TakeChanges();
    if (!changes) return started;
    lastNotice = now;
    std::vector<std::shared_ptr<Session>> recipients;
    {
        std::lock_guard lock(mutex);
        recipients = sessions;
    }
    // 446FF0 -> 46AAC0. No index or queue lock while a client can block.
    for (auto& peer : recipients) {
        std::lock_guard lock(peer->writes);
        if (!peer->socket.SendNotice(0, {reinterpret_cast<const uint8_t*>(&changes), sizeof(changes)}))
            peer->socket.Shutdown();
    }
    return started;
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
