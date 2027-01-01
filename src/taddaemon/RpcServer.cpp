#include "RpcServer.h"
#include "AssetFilter.h"
#include "AssetState.h"
#include "AssetStore.h"
#include "Stream.h"
#include "Commands.h"
#include "Acs.h"
#include "ArchiveTasks.h"
#include "DownloadQueue.h"
#include "IndexTasks.h"
#include "InfoQueries.h"
#include "PackageTasks.h"
#include "ServiceTasks.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <optional>
#include <cstdio>
#include <unordered_set>
#include <utility>

namespace Trainz {

namespace {
bool SnapshotReader(unsigned cmd)
{
    return IsAssetQuery(cmd) || cmd == 0 || cmd == 2 || (cmd >= 20 && cmd <= 23) ||
           cmd == 70 || cmd == 100 || cmd == 102 || cmd == 104 || cmd == 106;
}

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
        if (output.Write32(static_cast<unsigned>(archives.size())) != 4) return false;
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

struct RpcServer::Tasks {
    IndexTasks updates;
    ArchiveTasks archives;
    PackageTasks packages;
    DownloadQueue downloads{updates.info};
    ServiceTasks services;
    std::optional<bool> coreReady;

    bool Run(AssetStore& store, Transaction& tx)
    {
        TBuffer input(tx.input), output(tx.output);
        const auto cmd = tx.command, id = tx.connection;
        switch (cmd) {
        case 20: case 21: case 23: case 28: case 29: case 48: case 70:
            return updates.info.Dispatch(cmd, id, store, input, output);
        case 3: case 4: case 30: case 31: case 32: case 33: case 34: case 35: case 36:
        case 39: case 40: case 41: case 49: case 61: case 62: case 63: case 64: case 65:
            return packages.Dispatch(cmd, id, store, input, output);
        case 6: case 7: case 24: case 25: case 47: case 58: case 59: case 73: case 74: case 90:
        case 91: case 94: case 95: case 101: case 120: case 121: case 122: case 123: case 130:
        case 131: case 132: case 133: case 134: case 182: case 183: case 243: case 244:
            return updates.Dispatch(cmd, id, store, input, output);
        case 192: case 193: case 194: case 195: case 196: case 197: case 199: case 202:
        case 203: case 204: case 205: case 206: case 207: case 208: case 209: case 210: case 211:
            return archives.Dispatch(cmd, id, store, input, output, tx.id);
        case 57: case 135: case 136: case 150: case 160: case 161: case 230: case 231: case 232:
        case 235: case 236: case 240: case 241: case 245:
            return downloads.Dispatch(cmd, id, store, input, output);
        case 250: case 251: case 252: case 253: case 254: case 255: case 256: case 257:
        case 280: case 281: case 282: case 283: case 290: case 303: case 304: case 305: case 306:
        case 307: case 308: case 309: case 310: case 311:
            return services.Dispatch(cmd, id, store, input, output);
        case 271: {
            if (!input.AtEnd()) return false;
            // 4CBCC0 looks up GameObject in gs.gsl. Only accept the shipped precompiled library;
            // the local script validator cannot rebuild the core libraries.
            if (!coreReady) {
                std::filesystem::path path;
                coreReady = false;
                if (store.PrivatePath("libraries/gs.gsl", path)) {
                    std::ifstream local(path, std::ios::binary);
                    std::ifstream base(store.GameRoot() / "prebuilt/libraries/gs.gsl", std::ios::binary);
                    using It = std::istreambuf_iterator<char>;
                    if (base && local) {
                        const std::string symbols{It(base), It()};
                        coreReady = symbols.find("GameObject::") != symbols.npos &&
                                    std::equal(symbols.begin(), symbols.end(), It(local), It());
                    }
                }
            }
            const uint8_t loaded = *coreReady;
            return output.Write(&loaded, 1) == 1;
        }
        default:
            return Dispatch(store.Index(), &store, tx);
        }
    }
};

RpcServer::RpcServer(AssetStore& db, HostLauncher launch)
    : tasks(std::make_shared<Tasks>()), launchHost(launch), index(db.Index()), store(&db)
{
    tasks->archives.host = [this](unsigned caller, unsigned transaction, auto& request, auto& reply) {
        // The request owns its snapshot. Never replay a possibly completed install or export.
        struct Relock {
            std::recursive_mutex& lock;
            ~Relock() { lock.lock(); }
        } restore{store->Mutex()};
        store->Mutex().unlock();
        if (!HostCall(caller, request, reply, 1)) return false;
        // 464D68 / 4653A6 read the log from the empty RPC output, not the host response.
        const uint32_t empty[]{transaction, 0, 0};
        return Notify(caller, 3, {reinterpret_cast<const uint8_t*>(empty), sizeof(empty)});
    };
}

struct RpcServer::Session {
    Connection socket;
    uint32_t id;
    std::mutex writes;
    bool host = false, waiting = false, retired = false;
    unsigned completed = 0;
    float idleSince = -1;
    std::atomic<bool> disconnected = false;
    std::optional<std::vector<uint8_t>> result;
    explicit Session(Connection s) : socket(std::move(s)) {}
};

namespace {
// 47698B: only validation consumes a diagnostic prefix from the host response.
bool HostResult(TStream& input, TStream* notice, uint8_t& flags)
{
    if (input.Read32() != 0) return false;
    const unsigned count = input.Read32();
    if (input.Failed() || count > (input.Size() - input.Position()) / 12) return false;
    if (notice && (notice->Write32(0) != 4 || notice->Write32(count) != 4)) return false;
    std::string message, key, value;
    for (unsigned i = 0; i < count; ++i) {
        const auto level = input.Read32(); // 59CC44: warning, error, fatal.
        if (level == 2) flags |= 0x10;
        if (level == 3) flags |= 8; // 476D05 compares errors (+20), not fatal entries (+24).
        if (!Acs::ReadText(input, message)) return false;
        const auto type = input.Read32();
        if (input.Failed() || (type && (!Acs::ReadText(input, key) || !Acs::ReadText(input, value)))) return false;
        if (!notice) continue;
        // 573E6D / 573C94: only a KUID property survives the deserialize/serialize round trip.
        if (notice->Write32(level) != 4 || !notice->WriteString(message) ||
            notice->Write32(type == 8 ? 8 : 0) != 4) return false;
        if (type == 8 && (!notice->WriteString(key) || !notice->WriteString(Acs::KuidText(Acs::TextKUID(value)))))
            return false;
    }
    return !input.Failed();
}
} // namespace

std::optional<bool> RpcServer::CheckPackage(unsigned caller, const std::string& package, const std::string& path,
                                            Jet::DynamicBuffer& result, uint8_t& flags)
{
    // ValidationPath already checked the mounted .ja. RPC 38 accepts private directories only.
    if (package != "local" && package != "original" && package != "editing") return true;
    Jet::DynamicBuffer data, response;
    TBuffer body(data);
    if (body.Write32(0) != 4 || !body.WriteString(package) || !body.WriteString(path) ||
        !HostCall(caller, data, response, 2)) return std::nullopt;
    response.Rewind();
    TBuffer report(response), notice(result);
    if (!HostResult(report, caller ? &notice : nullptr, flags) || report.Position() + 1 != response.size)
        return std::nullopt;
    return response.data[response.size - 1] != 0;
}

// 476794 / 45AAD0: at most two attempts. A host connection identifies its own outstanding job.
bool RpcServer::Validate(Pending& job, Jet::DynamicBuffer& output)
{
    auto& payload = job.request.payload;
    Jet::DynamicBuffer request(payload.data(), static_cast<unsigned>(payload.size()), true);
    TBuffer input(request), reply(output);
    std::string package, path;
    const bool byId = job.request.command == 37;
    KUID id{};
    uint64_t generation = 0;
    if (byId) {
        id = input.ReadKUID();
        if (input.Failed() || !input.AtEnd()) return false;
        std::lock_guard lock(store->Mutex());
        const auto* row = index.Find(id);
        if (!row || !PackageTasks::ValidationPath(*store, *row, package, path))
            return reply.Write("\0", 1) == 1;
        generation = store->PackageGeneration();
    } else {
        if (!Acs::ReadText(input, package) || !Acs::ReadText(input, path) || !input.AtEnd() ||
            path.empty() || path.size() >= 260 ||
            path.front() == '\\' || path.front() == '/' || path.find(':') != path.npos ||
            path.find("..") != path.npos || (package != "local" && package != "original" && package != "editing"))
            return false;
        std::filesystem::path checked;
        auto directory = path;
        if (directory.ends_with('/') || directory.ends_with('\\')) directory.pop_back();
        if (store && (directory.empty() || !store->PrivatePath(package + "/" + directory, checked))) return false;
    }
    // ResultsLogRemote (444639, 4446AB): send the request ID and localized
    // entries to this client only, before replying with the status byte.
    Jet::DynamicBuffer result;
    TBuffer report(result);
    uint8_t flags = 0;
    if (report.Write32(job.request.id) != 4) return false;
    const auto passed = CheckPackage(job.session->id, package, path, result, flags);
    if (!passed) return reply.Write("\0", 1) == 1;
    // 59CF67 notifies the remote listener even when the entry count is zero.
    if (result.size > sizeof(job.request.id)) {
        std::lock_guard writer(job.session->writes);
        if (!job.session->socket.SendNotice(3, {result.data, result.size})) return false;
    }
    if (byId && package != "editing") {
        // A commit can replace the package while the host is running.
        std::scoped_lock lock(store->Mutex(), store->EditGate());
        auto& current = store->MutableIndex();
        const auto* row = current.Find(id);
        if (row && store->PackageGeneration() == generation && row->text5c.empty() &&
            (package == "local" ? row->text68 == "local\\" + path :
             row->text68.empty() && row->text64 == package && row->text60 == path)) {
            // 476D38: the explicit check invalidates a contradictory cached result.
            // Only 4594B0, not this caller, publishes the next installed verdict.
            if (!*passed) flags |= 8;
            if ((row->flags[5] & 0x80) && !(row->flags[6] & 1) && (row->flags[5] & 0x18) != flags) {
                auto& record = current.records[row - current.records.data()];
                record.flags[5] &= 0x7f;
                if (!store->MarkRowDirty(record, 2)) return false;
            }
        }
    }
    const uint8_t status = *passed;
    return reply.Write(&status, 1) == 1;
}

bool RpcServer::HostCall(unsigned caller, Jet::DynamicBuffer& data, Jet::DynamicBuffer& reply, unsigned attempts)
{
    std::unique_lock lock(mutex);
    auto active = [&] {
        if (!caller) return !stop && !draining;
        return !stop && std::any_of(sessions.begin(), sessions.end(), [&](const auto& s) { return s->id == caller; });
    };
    auto available = [&] {
        return std::find_if(sessions.begin(), sessions.end(), [&](const auto& peer) {
            return peer->host && peer->id != caller && !peer->waiting && !peer->retired;
        });
    };
    for (unsigned attempt = 0; attempt < attempts && active(); ++attempt) {
        auto it = available();
        if (starting || it == sessions.end()) {
            // Only the launching caller claims the newly registered host.
            if (!hostReply.wait_for(lock, std::chrono::seconds(600), [&] {
                return !active() || (!starting && (available() != sessions.end() ||
                    std::none_of(sessions.begin(), sessions.end(), [&](const auto& peer) {
                        return peer->waiting && !peer->retired && peer->id != caller;
                    })));
            }) || !active()) break;
            it = available();
        }
        if (it == sessions.end()) {
            if (!launchHost) break;
            // 459E70 / 45A040: let the utility connect and register while CreateProcess runs.
            starting = true;
            const bool minimized = hostMinimized;
            lock.unlock();
            const bool launched = launchHost(store->GameRoot(), minimized);
            lock.lock();
            const bool registered = launched && hostReply.wait_for(lock, std::chrono::seconds(180), [&] {
                return !active() || available() != sessions.end();
            });
            starting = false;
            hostReply.notify_all();
            if (!registered || !active()) break;
            it = available();
            if (minimized != hostMinimized) {
                (*it)->retired = true;
                (*it)->socket.Shutdown();
                continue;
            }
        }
        auto peer = *it;
        peer->waiting = true;
        peer->idleSince = -1;
        peer->result.reset();
        lock.unlock();
        bool sent;
        {
            std::lock_guard writer(peer->writes);
            sent = peer->socket.SendNotice(1, {data.data, data.size});
        }
        lock.lock();
        if (sent) hostReply.wait_for(lock, std::chrono::milliseconds(600000), [&] {
            return peer->result || peer->disconnected || !active();
        });
        peer->waiting = false;
        hostReply.notify_all();
        if (peer->result) {
            auto bytes = std::move(*peer->result);
            lock.unlock();
            TBuffer output(reply);
            const auto size = static_cast<unsigned>(bytes.size());
            return !size || output.Write(bytes.data(), size) == size;
        }
        // Do not attribute a late reply to a later request.
        peer->retired = true;
        peer->socket.Shutdown();
    }
    return false;
}

// 465CFD / 465D38. One background worker; host waits must not stall RPC dispatch.
void RpcServer::RunValidation()
{
    std::unique_lock lock(mutex);
    while (!hostReply.wait_for(lock, std::chrono::seconds(1), [&] { return stop || draining; })) {
        lock.unlock();
        ValidateNext();
        lock.lock();
    }
}

bool RpcServer::ValidateNext()
{
    if (!store) return false;
    std::unique_lock lock(store->Mutex());
    const auto revision = store->ValidationRevision();
    if (revision == exhaustedRevision || tasks->packages.Repairing()) return false;
    // 44B723 scans the display permutation, retaining the last matching KUID.
    const auto& order = index.displayOrder;
    const auto stale = [&](const auto* row) {
        return (row->flags[5] & 0xc4) != 0xc4 && IsLocal(index, *row);
    };
    // A missing archive or unavailable host must not starve the rest of the index.
    size_t end = std::min(validationEnd, order.size());
    size_t remaining = order.size();
    while (remaining) {
        if (!end) end = order.size();
        const auto count = std::min({remaining, end, size_t{2048}});
        const auto first = order.rend() - end;
        const auto it = std::find_if(first, first + count, stale);
        if (it != first + count) {
            end = size_t(order.rend() - it);
            break;
        }
        end -= count;
        remaining -= count;
        if (remaining) {
            // Only offsets survive a yield. A changed order or new invalidation needs a fresh pass.
            lock.unlock();
            // An immediate relock can beat a queued RPC on every batch, even with yield().
            if (const auto waiting = indexWaiters.load()) indexWaiters.wait(waiting);
            lock.lock();
            if (store->ValidationRevision() != revision || tasks->packages.Repairing()) return false;
        }
    }
    if (!remaining) {
        exhaustedRevision = revision;
        return false;
    }
    std::unique_lock gate(store->EditGate(), std::try_to_lock);
    if (!gate) {
        lock.unlock();
        std::lock(lock, gate);
        if (store->ValidationRevision() != revision || tasks->packages.Repairing()) return false;
    }
    const size_t retryBefore = end - 1;
    validationEnd = SIZE_MAX;
    const auto& row = *order[retryBefore];
    const auto id = row.id;
    const auto missing = HasMissingDependencies(index, row);
    const auto faulty = HasFaultyDependencies(index, row);
    if (!missing || !faulty) return false;
    uint8_t next = (row.flags[5] & ~0x22) | 0x44 | (*missing ? 2 : 0) | (*faulty ? 0x20 : 0);
    const auto prior = row.flags[5];
    if (!(prior & 0x80)) {
        // 459521: a missing dependency suppresses the package check, not the dependency bits.
        next = (next & ~0x18) | 0x80;
        if (!*missing) {
            std::string package, path;
            if (!PackageTasks::ValidationPath(*store, row, package, path, true)) {
                validationEnd = retryBefore;
                return false;
            }
            const auto generation = store->PackageGeneration();
            uint8_t flags = 0;
            Jet::DynamicBuffer result;
            gate.unlock();
            lock.unlock();
            const auto passed = CheckPackage(0, package, path, result, flags);
            if (passed) std::lock(lock, gate);
            else lock.lock(); // A cancelled check only updates the scan cursor.
            if (tasks->packages.Repairing() || store->PackageGeneration() != generation) return false;
            if (!passed) {
                validationEnd = retryBefore;
                return false;
            }
            next |= (*passed ? 0 : 8) | (flags & 0x10);
        }
    }
    const auto* current = index.Find(id);
    if (!current || current->flags[5] != prior || !IsLocal(index, *current)) return false;
    auto& db = store->MutableIndex();
    auto& updated = db.records[current - db.records.data()];
    const bool changed = ((prior ^ next) & 0x18) != 0;
    // 4597CF -> 455556 refreshes a stale child first. Our parent may have run before it.
    const bool confirmedFault = !(prior & 0x80) && (next & 8);
    if ((changed || confirmedFault) && !InvalidateDependents(db, id, !changed)) return false;
    updated.flags[5] = next;
    return changed || confirmedFault ? store->MarkDirty(2) : store->MarkRowDirty(updated, 2);
}

// A queued edit waiting for capture must not monopolize the sole RPC worker.
// Only bypass it for independent reads, never overtake a request on the same connection.
bool RpcServer::ServeIndependentRead(const Session& editor)
{
    std::unique_lock lock(mutex);
    if (stop || editor.disconnected) return false;
    std::unordered_set<const Session*> blocked;
    auto it = std::find_if(pending.begin(), pending.end(), [&](const Pending& p) {
        return p.session.get() != &editor && blocked.insert(p.session.get()).second &&
               SnapshotReader(p.request.command);
    });
    if (it == pending.end()) return false;
    Pending read = std::move(*it);
    pending.erase(it);
    pendingBytes -= read.request.payload.size();
    lock.unlock();
    Process(read);
    return true;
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
    bool retireHost = false;
    const auto process = [&] {
        if (tx.command == 38 || (tx.command == 37 && store)) return Validate(job, tx.output);
        if (tx.command == 140) {
            if (!body.empty()) return false;
            std::lock_guard lock(mutex);
            session.host = true;
            hostReply.notify_all();
            return true;
        }
        if (tx.command == 141) {
            // 45AA40 transfers opaque bytes. The waiting opcode owns their format.
            std::lock_guard lock(mutex);
            if (session.waiting && !session.result) {
                session.result.emplace(std::move(body));
                // 45A928–45A937: count completed handoffs, not registrations or idle replies.
                if (++session.completed > 100) session.retired = retireHost = true;
                hostReply.notify_all();
            }
            return true;
        }
        if (tx.command == 220) {
            if (body.size() != 1) return false;
            std::lock_guard queue(mutex);
            hostMinimized = body[0] != 0;
            // 45A354 drains the idle pool, not hosts checked out by a caller.
            for (auto& peer : sessions) if (peer->host && !peer->waiting) {
                peer->retired = true;
                peer->socket.Shutdown();
            }
            return true;
        }
        if (tx.command == 270) {
            if (body.size() != 1) return false;
            // 4622C2: finish the broadcast inside the handler, before the transaction reply.
            if (body[0]) Broadcast(0x200);
            return true;
        }
        if (!store) return Dispatch(index, nullptr, tx);
        if (tx.command == 102) {
            std::lock_guard settings(store->SettingsMutex());
            return Dispatch(index, store, tx);
        }
        std::unique_lock lock(store->Mutex(), std::try_to_lock);
        if (!lock) {
            ++indexWaiters;
            lock.lock();
            --indexWaiters;
            indexWaiters.notify_one();
        }
        if (!SnapshotReader(tx.command)) {
            std::unique_lock gate(store->EditGate(), std::defer_lock);
            while (!gate.try_lock()) {
                lock.unlock();
                while (!gate.try_lock()) {
                    if (session.disconnected) return false;
                    if (tx.queued && ServeIndependentRead(session)) continue;
                    if (gate.try_lock_for(std::chrono::milliseconds(1))) break;
                }
                gate.unlock();
                lock.lock();
            }
            // Capture starts under the index lock. No gate needed during callbacks or host RPC.
        }
        if (tx.command == 22) store->Touch();  // 4B6DD0 -> 44E6F0; unrelated reads do not defer saving.
        return !session.disconnected && tasks->Run(*store, tx);
    };
    if (store) std::fprintf(stderr, "rpc peer=%u id=%u cmd=%u bytes=%zu\n", tx.connection, tx.id, tx.command, body.size());
    if (!process()) {
        std::fprintf(stderr, "TADServerTransaction::Process> clientTransactionID=%u failed (commandID=%u)\n",
                     tx.id, tx.command);
        session.socket.Shutdown();
        return;
    }
    if (tx.command == 6 || tx.command == 7) {
        const bool ok = tx.output.data[0] != 0;
        const auto key = tx.command == 6 ? (ok ? "$tadtask_keyw_backedup" : "$tadtask_keyw_save_err")
                                        : (ok ? "$tadtask_keyw_restored" : "$tadtask_keyw_nobackup");
        Jet::DynamicBuffer log;
        TBuffer report(log);
        report.Write32(tx.id);
        report.Write32(0);
        report.Write32(1);
        report.Write32(ok ? 4 : 3);
        report.WriteString(key);
        report.Write32(0);
        std::lock_guard writer(session.writes);
        if (report.Failed() || !session.socket.SendNotice(3, {log.data, log.size})) {
            session.socket.Shutdown();
            return;
        }
    }
    if (tx.id) {
        std::lock_guard lock(session.writes);
        if (!session.socket.SendReply(tx.id, {tx.output.data, tx.output.size})) session.socket.Shutdown();
    }
    if (retireHost) session.socket.Shutdown();
    if (tx.command == 270) {
        // Publish after the send so the main loop cannot close the requester mid-reply.
        std::lock_guard lock(mutex);
        if (body[0]) draining = true;
        else {
            stop = true;
            work.notify_all();
        }
        hostReply.notify_all();
    }
}

void RpcServer::Ready()
{
    std::lock_guard lock(mutex);
    ready = true;
    hostReply.notify_all();
}

size_t RpcServer::Serve(Connection socket)
{
    bool late;
    auto session = std::make_shared<Session>(std::move(socket));
    {
        std::lock_guard lock(mutex);
        if (stop) return 0;
        session->id = ++nextConnection;
        late = drainAnnounced;
        sessions.push_back(session);
        if (session->socket.SessionFlag()) ++counted; // 47272F / 47286B
    }
    if (late) {
        // 4729A7: this session missed the broadcast snapshot. Notify before dispatch.
        const uint32_t mask = 0x200;
        std::lock_guard writer(session->writes);
        if (!session->socket.SendNotice(0, {reinterpret_cast<const uint8_t*>(&mask), sizeof(mask)}))
            session->socket.Shutdown();
    }
    Frame request;
    unsigned long started;
    bool needsCleanup = false;
    while (session->socket.ReadRequest(request, &started)) {
        Pending job{session, std::move(request), started};
        if (job.request.command != 102 && launchHost) {
            std::unique_lock lock(mutex);
            hostReply.wait(lock, [&] { return ready || stop; });
            if (stop) break;
        }
        // Language-only compiler clients can finish while Open still owns the profile.
        if (job.request.command != 102) needsCleanup = true;
        if (!session->socket.SessionFlag() || job.request.command == 140 || job.request.command == 141 ||
            (launchHost && job.request.command == 102)) {
            Process(job);
            continue;
        }
        {
            std::lock_guard lock(mutex);
            if (stop) break;
            // Bound queued memory even when many individually valid frames arrive before a worker.
            if (pending.size() >= 4096 || job.request.payload.size() > 64 * 1024 * 1024 - pendingBytes) break;
            pendingBytes += job.request.payload.size();
            pending.push_back(std::move(job));
        }
        work.notify_one();
    }
    // 4732F0 cancels only work not already claimed. Keep the socket object alive for in-flight workers.
    session->socket.Shutdown();
    std::unique_lock lock(mutex);
    session->disconnected = true;
    std::erase(sessions, session);
    if (session->socket.SessionFlag()) --counted;
    hostReply.notify_all();
    const auto cancelled = std::erase_if(pending, [&](const Pending& job) {
        if (job.session != session) return false;
        pendingBytes -= job.request.payload.size();
        return true;
    });
    lock.unlock();
    if (store && needsCleanup) {
        std::lock_guard profile(store->Mutex());
        tasks->downloads.Disconnect(session->id);
        tasks->packages.Disconnect(session->id);
        tasks->archives.Disconnect(session->id);
    }
    return cancelled;
}

bool RpcServer::HasClients()
{
    std::lock_guard lock(mutex);
    return counted != 0;
}

bool RpcServer::Stopping()
{
    std::lock_guard lock(mutex);
    return stop || (draining && counted == 1);  // 465D6B: zero follows the normal idle timeout.
}

void RpcServer::Shutdown()
{
    std::lock_guard lock(mutex);
    stop = true;
    hostReply.notify_all();
    work.notify_all();
    for (auto& session : sessions) {
        session->disconnected = true;
        session->socket.Shutdown();
    }
}

bool RpcServer::Tick(float now, bool busy)
{
    {
        std::lock_guard lock(mutex);
        for (auto& peer : sessions) {
            if (!peer->host || peer->waiting || peer->retired) continue;
            // 45A545: disconnect an idle host, never one serving a request.
            if (peer->idleSince < 0) peer->idleSince = now;
            if (now - peer->idleSince >= 30) {
                peer->retired = true;
                peer->socket.Shutdown();
            }
        }
    }
    if (!store) return false;
    std::vector<DownloadQueue::Notice> notices;
    if (std::unique_lock lock(store->Mutex(), std::try_to_lock); lock) {
        if (std::unique_lock gate(store->EditGate(), std::try_to_lock); gate) {
            gate.unlock();
            tasks->packages.Tick(*store);
            notices = tasks->downloads.Tick(*store);
        }
    }
    for (const auto& notice : notices) Notify(notice.owner, 4, notice.body);
    const bool started = store->Tick(now, busy);
    // 46ABC0: one main-loop sender, coalescing changes for five seconds between notices.
    if (now < lastNotice + 5.0) return started;
    const unsigned changes = store->TakeChanges();
    if (!changes) return started;
    lastNotice = now;
    Broadcast(changes);
    return started;
}

bool RpcServer::Notify(unsigned owner, unsigned event, std::span<const uint8_t> body)
{
    std::shared_ptr<Session> peer;
    {
        std::lock_guard lock(mutex);
        auto it = std::find_if(sessions.begin(), sessions.end(), [&](const auto& s) { return s->id == owner; });
        if (it == sessions.end()) return false;
        peer = *it;
    }
    std::lock_guard writer(peer->writes);
    if (peer->socket.SendNotice(event, body)) return true;
    peer->socket.Shutdown();
    return false;
}

void RpcServer::Broadcast(uint32_t changes)
{
    std::vector<std::shared_ptr<Session>> recipients;
    {
        std::lock_guard lock(mutex);
        if (changes == 0x200) drainAnnounced = true;
        recipients = sessions;
    }
    // 446FF0 -> 46AAC0. No index or queue lock while a client can block.
    for (auto& peer : recipients) {
        std::lock_guard lock(peer->writes);
        if (!peer->socket.SendNotice(0, {reinterpret_cast<const uint8_t*>(&changes), sizeof(changes)}))
            peer->socket.Shutdown();
    }
}

void RpcServer::RunWorker(std::stop_token token)
{
    for (;;) {
        std::unique_lock lock(mutex);
        work.wait(lock, token, [&] { return stop || !pending.empty(); });
        if (stop || token.stop_requested()) return;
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
    if (stop) return false;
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
