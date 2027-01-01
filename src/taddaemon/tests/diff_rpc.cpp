// Optional live comparison: supply the isolated daemon's exact assets.tdx spelling and verified port.
#undef NDEBUG
#include "RpcLab.h"
#include "../Acs.h"
#include "../AssetStore.h"
#include "../DependencyDatabase.h"
#include "RpcClient.h"
#include "Stream.h"

#include <windows.h>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <utility>

namespace {
using namespace Trainz;
using namespace std::chrono_literals;
using Bytes = std::vector<uint8_t>;

Bytes Encode(auto write)
{
    Jet::DynamicBuffer buffer;
    TBuffer stream(buffer);
    write(stream);
    return {buffer.data, buffer.data + buffer.size};
}

Bytes Packed(KUID id)
{
    return Encode([&](TBuffer& out) { assert(out.WriteKUID(id) == 4); });
}

Bytes Text(std::string_view text)
{
    return Encode([&](TBuffer& out) { assert(out.WriteString(text)); });
}

Frame Setting(const char* section, const char* key)
{
    return {102, 0, Encode([&](TBuffer& out) { assert(out.WriteString(section) && out.WriteString(key)); })};
}

constexpr KUID invalid{-1, -1, 127}, query{12, 405, 1}, linked{7, 42, 0}, target{-2, 43, 3};
const Bytes missing(8, 0xff);

void Validation(Lab& lab, RpcServer& server)
{
    auto [caller, first] = lab.Pair(0);
    auto [host, second] = lab.Pair(1);
    auto [other, third] = lab.Pair(1);
    auto serve = [&](Connection peer) {
        return std::async(std::launch::async, [&server, socket = std::move(peer)]() mutable {
            return server.Serve(std::move(socket));
        });
    };
    auto a = serve(std::move(first)), b = serve(std::move(second));
    const auto request = Encode([](TStream& s) { s.WriteString("local"); s.WriteString("hash-00\\kuid 1 2"); });
    Bytes notification(4, 0);
    notification.insert(notification.end(), request.begin(), request.end());
    Frame reply;
    assert(caller.SendRequest({38, 1, request}) && caller.ReadReply(reply) && reply.payload == Bytes{0});
    const auto registerHost = [&](Connection& connection) {
        assert(connection.SendRequest({140, 2, {}}) && connection.ReadReply(reply));
        assert(reply.id == 2 && reply.payload.empty());
    };
    registerHost(host);
    assert(caller.SendRequest({38, 3, request}) && host.ReadReply(reply));
    assert(reply.command == NoticeType && reply.id == 1 && reply.payload == notification);
    auto c = serve(std::move(third));
    registerHost(other);
    // A reply from a different registered host must not complete the first call.
    const Bytes failed(9, 0);
    assert(other.SendRequest({141, 4, failed}) && other.ReadReply(reply) && reply.id == 4);
    assert(host.Disconnect() && other.ReadReply(reply) && reply.payload == notification);
    const auto result = Encode([](TStream& s) {
        s.Write32(0); s.Write32(2); s.Write32(2); s.WriteString("warning");
        s.Write32(1); s.WriteString("key"); s.WriteString("value");
        s.Write32(2); s.WriteString("asset"); s.Write32(8);
        s.WriteString("dependency"); s.WriteString("7:42"); s.Write("\1", 1);
    });
    assert(other.SendRequest({141, 5, result}) && other.ReadReply(reply));
    const auto diagnostic = Encode([](TStream& s) {
        s.Write32(3); s.Write32(0); s.Write32(2);
        s.Write32(2); s.WriteString("warning"); s.Write32(0);
        s.Write32(2); s.WriteString("asset"); s.Write32(8);
        s.WriteString("dependency"); s.WriteString("<kuid:7:42>");
    });
    assert(caller.ReadReply(reply) && reply.command == NoticeType && reply.id == 3 && reply.payload == diagnostic);
    assert(caller.ReadReply(reply) && reply.id == 3 && reply.payload == Bytes{1});
    assert(caller.SendRequest({38, 6, request}) && other.ReadReply(reply));
    server.Tick(1);
    server.Tick(32); // A long-running request is not idle.
    assert(other.SendRequest({141, 7, failed}) && other.ReadReply(reply));
    assert(caller.ReadReply(reply) && reply.command == NoticeType && reply.id == 3);
    assert(reply.payload == Bytes({6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}));
    assert(caller.ReadReply(reply) && reply.id == 6 && reply.payload == Bytes{0});
    assert(caller.SendRequest({38, 9, request}) && other.ReadReply(reply) && reply.id == 1);
    assert(other.SendRequest({141, 10, {1}}) && other.ReadReply(reply) && reply.id == 10);
    assert(caller.ReadReply(reply) && reply.id == 9 && reply.payload == Bytes{0});
    server.Tick(33);
    server.Tick(62);
    assert(other.SendRequest({141, 8, failed}) && other.ReadReply(reply) && reply.id == 8);
    server.Tick(63);
    assert(!other.ReadReply(reply) && caller.Disconnect());
    assert(!a.get() && !b.get() && !c.get());
}

void HostLifetime(Lab& lab)
{
    AssetIndex index;
    RpcServer server(index);
    std::jthread one([&](std::stop_token stop) { server.RunWorker(stop); });
    std::jthread two([&](std::stop_token stop) { server.RunWorker(stop); });
    auto connect = [&](unsigned flag = 1) {
        auto [client, peer] = lab.Pair(flag);
        return std::pair{std::move(client), std::async(std::launch::async, &RpcServer::Serve, &server, std::move(peer))};
    };
    auto [first, a] = connect();
    auto [second, b] = connect();
    auto [host, c] = connect();
    Frame frame;
    auto ack = [&](Connection& peer, Frame tx) {
        assert(peer.SendRequest(tx) && peer.ReadReply(frame));
        assert(frame.command == ReplyType && frame.id == tx.id && frame.payload.empty());
    };
    auto validate = [&](Connection& caller, unsigned id) {
        assert(caller.SendRequest({38, id, Encode([&](TStream& s) {
            s.WriteString("local"); s.WriteString(std::to_string(id));
        })}));
    };
    auto assigned = [&](Connection& peer, unsigned id) {
        assert(peer.ReadReply(frame) && frame.command == NoticeType && frame.id == 1);
        assert(frame.payload == Encode([&](TStream& s) {
            s.Write32(0); s.WriteString("local"); s.WriteString(std::to_string(id));
        }));
    };
    auto finish = [&](Connection& peer, Connection& caller, unsigned id) {
        Bytes result(9, 0);
        result.back() = uint8_t(id & 1);
        ack(peer, {141, id, result});
        assert(caller.ReadReply(frame) && frame.command == NoticeType && frame.id == 3);
        assert(frame.payload == Encode([&](TStream& s) { s.Write32(id); s.Write32(0); s.Write32(0); }));
        assert(caller.ReadReply(frame) && frame.command == ReplyType && frame.id == id);
        assert(frame.payload == Bytes{result.back()});
    };
    ack(host, {140, 1, {}});
    ack(host, {141, 2, {}});  // No pending call: must not count.
    for (unsigned id = 1; id <= 101; ++id) {
        validate(first, id);
        assigned(host, id);
        if (id == 100) ack(host, {140, 100, {}}); // Re-registration cannot reset the counter.
        finish(host, first, id);
    }
    assert(c.wait_for(2s) == std::future_status::ready && !c.get());
    assert(!host.ReadReply(frame));

    auto [busy, d] = connect();
    ack(busy, {140, 3, {}});
    validate(first, 102);
    assigned(busy, 102);
    validate(second, 103);
    // Reader-side 141 fences admission of the second job without using a worker.
    ack(second, {141, 4, {}});
    auto [replacement, e] = connect();
    assert(replacement.SendRequest({140, 0, {}})); // Notice 1 may race a registration acknowledgement.
    assigned(replacement, 103);
    assert(first.Disconnect() && !a.get());
    assert(d.wait_for(2s) == std::future_status::ready && !d.get());
    // The abandoned slot is retired. Its late response cannot satisfy the surviving client.
    assert(!busy.ReadReply(frame));
    // 45A310 drains only the idle set. A checked-out host may finish and return to it.
    auto [control, f] = connect(0);
    ack(control, {220, 1, {1}});
    finish(replacement, second, 103);
    validate(second, 104);
    assigned(replacement, 104);
    finish(replacement, second, 104);
    ack(control, {220, 2, {1}});  // Even the same mode closes an idle host.
    assert(e.wait_for(2s) == std::future_status::ready && !e.get() && !replacement.ReadReply(frame));
    assert(second.Disconnect() && control.Disconnect() && !b.get() && !f.get());
}

// Read-only stock requests, captured with both session flags on the same closed-copy baseline.
Bytes Reference(Connection socket)
{
    assert(socket && socket.SetTimeout(5000));
    Frame reply;
    const auto exchange = [&](Frame request, unsigned id) {
        request.id = id;
        assert(socket.SendRequest(request) && socket.ReadReply(reply));
        assert(reply.command == ReplyType && reply.id == id);
    };
    exchange(Setting("internet", "language"), 1);
    Bytes language = std::move(reply.payload);
    exchange({22, 0, Bytes(8)}, 2);
    assert(reply.payload == missing);
    exchange(Setting("trainz12-u3", "absent"), 3);
    assert(reply.payload == Bytes({1, 0, 0, 0, 0}));
    exchange({22, 0, missing}, 4);
    assert(reply.payload == missing);
    assert(socket.Disconnect());
    return language;
}

void Cancellation(Lab& lab, RpcServer& server)
{
    // Queue before starting any worker. Only command 0 may pass the main-thread mask.
    auto [first, a] = lab.Pair();
    auto [second, b] = lab.Pair();
    auto runA = std::async(std::launch::async, [&] { return server.Serve(std::move(a)); });
    auto runB = std::async(std::launch::async, [&] { return server.Serve(std::move(b)); });
    assert(first.SendRequest({22, 1, missing}) && first.SendRequest({0, 2, {}}));
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (!server.PumpMain()) {
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::yield();
    }
    Frame ack;
    assert(first.ReadReply(ack) && ack.id == 2 && ack.payload.empty());
    assert(second.SendRequest({22, 1, Packed(query)}));
    assert(first.Disconnect() && runA.get() == 1);
    std::jthread worker([&](std::stop_token stop) { server.RunWorker(stop); });
    assert(second.ReadReply(ack) && ack.id == 1 && ack.payload == Packed(target));
    assert(second.Disconnect() && !runB.get());
}

void Transactions(Lab& lab, RpcServer& server)
{
    std::jthread one([&](std::stop_token stop) { server.RunWorker(stop); });
    std::jthread two([&](std::stop_token stop) { server.RunWorker(stop); });
    for (unsigned flag : {0, 1}) {
        auto [client, peer] = lab.Pair(flag);
        std::jthread serving([&] { server.Serve(std::move(peer)); });
        assert(Reference(std::move(client)) == Bytes({3, 0, 0, 0, 'U', 'S', 0}));
    }
    auto [first, a] = lab.Pair();
    auto [second, b] = lab.Pair();
    std::jthread readerA([&] { server.Serve(std::move(a)); });
    std::jthread readerB([&] { server.Serve(std::move(b)); });
    RpcClient clientA(std::move(first)), clientB(std::move(second));
    auto exercise = [](RpcClient& client) {
        Frame resolve{22, 0, Packed(query)};
        assert(client.SendOneWay(resolve) && resolve.id == 0);
        auto value = Setting("internet", "language");
        assert(client.Call(value) && value.payload == Text("US"));
        assert(client.Call(resolve) && resolve.id != value.id && resolve.payload == Packed(target));
        Frame unmapped{22, 0, Packed(linked)};
        assert(client.Call(unmapped) && unmapped.payload == Packed(query));
        Frame edges{42, 0, Encode([](TBuffer& out) { out.Write32(1); out.WriteKUID(query); })};
        assert(client.Call(edges) && edges.payload == Encode([](TBuffer& out) {
            out.Write32(1); out.WriteKUID(linked);
        }));
    };
    std::jthread concurrent(exercise, std::ref(clientA));
    exercise(clientB);
    exercise(clientA);
}

void Archives(Lab& lab, RpcServer& server)
{
    auto [socket, peer] = lab.Pair(0);
    std::jthread serving([&] { server.Serve(std::move(peer)); });
    RpcClient client(std::move(socket));
    const auto check = [&](unsigned command, Bytes input, const Bytes& expected) {
        Frame request{command, 0, std::move(input)};
        assert(client.Call(request) && request.payload == expected);
    };
    const Bytes handle{23, 0, 0, 0};
    check(190, {}, {1, 0, 0, 0, 23, 0, 0, 0});
    check(190, {0xff}, {1, 0, 0, 0, 23, 0, 0, 0});
    check(191, Text("dir/archive"), handle);
    check(198, handle, Text("label"));
    check(200, handle, Encode([](TBuffer& out) { out.Write32(18); out.WriteString("dir\\archive"); }));
    check(201, Encode([](TBuffer& out) { out.Write32(23); out.WriteKUID(query); }), {1});
    check(201, Encode([](TBuffer& out) { out.Write32(23); out.WriteKUID(linked); }), {0});
}

void Failures(Lab& lab, RpcServer& server)
{
    for (const auto& bad : {Frame{22, 7, Bytes(7)}, Frame{22, 7, Bytes(9)}, Frame{102, 7, Text("only one")},
                            Frame{270, 7, {}}, Frame{270, 7, {1, 0}}}) {
        auto [client, peer] = lab.Pair(0);
        std::jthread serving([&] { server.Serve(std::move(peer)); });
        Frame reply;
        assert(client.SendRequest({1, 4, {}}));  // unknown ID: no response, session remains usable
        assert(client.SendRequest({0, 5, {}}) && client.ReadReply(reply) && reply.id == 5);
        assert(client.SendRequest(bad) && !client.ReadReply(reply));
    }
    assert(!server.Stopping());
}

void ShutdownBeforeReady(Lab& lab)
{
    AssetStore store(lab.directory);
    RpcServer server(store, [](const std::filesystem::path&, bool) -> bool { std::abort(); });
    std::lock_guard opening(store.Mutex());
    auto [client, peer] = lab.Pair();
    auto serving = std::async(std::launch::async, &RpcServer::Serve, &server, std::move(peer));
    Frame reply;
    assert(client.SendRequest({102, 1, Bytes(8)}) && client.ReadReply(reply));
    assert(reply.id == 1 && reply.payload == Text("") && server.HasClients());
    assert(client.SendRequest({140, 2, {}}));
    server.Shutdown();  // Failed open: no Ready and no profile lock available for cleanup.
    assert(serving.wait_for(2s) == std::future_status::ready && !serving.get());
    assert(!client.ReadReply(reply) && !server.HasClients());
}

void ShutdownRequest(Lab& lab)
{
    AssetIndex index;
    RpcServer server(index);
    std::jthread worker([&](std::stop_token stop) { server.RunWorker(stop); });
    auto [caller, a] = lab.Pair();
    auto [other, b] = lab.Pair();
    auto [helper, c] = lab.Pair(0);
    auto first = std::async(std::launch::async, &RpcServer::Serve, &server, std::move(a));
    auto second = std::async(std::launch::async, &RpcServer::Serve, &server, std::move(b));
    auto third = std::async(std::launch::async, &RpcServer::Serve, &server, std::move(c));
    Frame frame;
    auto ack = [&](Connection& client, unsigned id) {
        assert(client.ReadReply(frame) && frame.command == ReplyType && frame.id == id && frame.payload.empty());
    };
    for (auto* peer : {&other, &helper}) {
        assert(peer->SendRequest({0, 1, {}}));
        ack(*peer, 1);
    }
    assert(caller.SendRequest({270, 2, {0xff}}));
    auto notice = [&](Connection& peer) {
        assert(peer.ReadReply(frame) && frame.command == NoticeType && !frame.id);
        assert(frame.payload == Bytes({0, 2, 0, 0}));
    };
    for (auto* peer : {&caller, &other, &helper}) notice(*peer);
    ack(caller, 2);
    // Fence the queued handler on the same worker before checking its stop condition.
    assert(caller.SendRequest({0, 3, {}}));
    ack(caller, 3);
    assert(!server.Stopping());
    // 4729A7–472A4C: a late peer also gets the drain notice, locally just after login.
    for (unsigned flag : {0, 1}) {
        auto [late, peer] = lab.Pair(flag);
        auto serving = std::async(std::launch::async, &RpcServer::Serve, &server, std::move(peer));
        assert(late.SendRequest({0, 5, {}}));
        notice(late);
        ack(late, 5);
        assert(late.Disconnect() && !serving.get());
    }
    other.Shutdown();
    assert(!second.get() && server.Stopping());
    assert(caller.Disconnect() && !first.get() && !server.Stopping());
    assert(helper.SendRequest({270, 4, {0}}));
    ack(helper, 4);
    assert(helper.Disconnect() && !third.get() && server.Stopping());
}

void StalledReply(Lab& lab)
{
    AssetIndex index;
    auto& section = index.tables.sections["large"];
    assert(Acs::SetTag(section, {"data", std::string(16 * 1024 * 1024, 'x'), 4}));
    RpcServer server(index);
    std::jthread one([&](std::stop_token stop) { server.RunWorker(stop); });
    std::jthread two([&](std::stop_token stop) { server.RunWorker(stop); });
    auto connect = [&] {
        // Unlike Lab::Pair, leave the accepted socket's production timeouts untouched.
        auto accept = std::async(std::launch::async, [&] { return lab.listener.Accept(5000); });
        auto client = Connect(lab.path.c_str());
        auto peer = accept.get();
        assert(client && peer && client.SetTimeout(9000));
        return std::pair{std::move(client), std::async(std::launch::async, &RpcServer::Serve, &server, std::move(peer))};
    };
    auto [slow, stalled] = connect();
    Frame reply;
    assert(slow.SendRequest({0, 1, {}}) && slow.ReadReply(reply) && reply.id == 1);
    auto [other, serving] = connect();
    assert(other.SendRequest({0, 2, {}}) && other.ReadReply(reply) && reply.id == 2);

    const Frame large{100, 3, Text("large")};
    assert(slow.SendRequest(large) && slow.ReadReplyHeader(reply.command, reply.id));
    assert(reply.command == ReplyType && reply.id == large.id);
    // Leave the body unread. The other worker must broadcast through the same writer.
    assert(slow.SendRequest({270, 0, {1}}));
    assert(stalled.wait_for(8s) == std::future_status::ready && !stalled.get());
    assert(other.ReadReply(reply) && reply.command == NoticeType && reply.payload == Bytes({0, 2, 0, 0}));
    assert(other.SendRequest(large) && other.ReadReply(reply) && reply.id == large.id);
    assert(reply.payload.size() == 16 + section.size() && !std::memcmp(reply.payload.data() + 16, section.data(), section.size()));
    server.Shutdown();
    assert(serving.wait_for(2s) == std::future_status::ready && !serving.get());
}

void InterruptedCallback(Lab& lab)
{
    auto [socket, peer] = lab.Pair();
    std::promise<bool> sent;
    auto result = sent.get_future();
    std::promise<RpcClient*> sender;
    auto client = std::make_unique<RpcClient>(std::move(socket), [&](Frame) {
        Frame frame{ReplyType, 0, Bytes(16 * 1024 * 1024)};
        sent.set_value(sender.get_future().get()->SendOneWay(frame));
    });
    sender.set_value(client.get());
    assert(peer.SendNotice(1, {}));
    uint32_t type, id;
    assert(peer.ReadReplyHeader(type, id) && type == ReplyType && !id);
    assert(result.wait_for(0s) == std::future_status::timeout);
    auto closing = std::async(std::launch::async, [&] { client.reset(); });
    assert(closing.wait_for(2s) == std::future_status::ready);
    closing.get();
    assert(!result.get());
}

void ReplyGate(Lab& lab)
{
    auto [socket, peer] = lab.Pair();
    std::promise<Frame> notice;
    RpcClient client(std::move(socket), [&](Frame frame) { notice.set_value(std::move(frame)); });
    auto call = [&](uint8_t marker, bool success) {
        Frame tx{22, 0, {marker}};
        assert(client.Call(tx) == success);
        if (success) assert(tx.payload == Bytes({static_cast<uint8_t>(marker + 10)}));
    };
    for (bool success : {true, false}) {
        std::jthread a(call, uint8_t{1}, success), b(call, uint8_t{2}, success);
        Frame x, y;
        assert(peer.ReadRequest(x) && peer.ReadRequest(y) && x.id != y.id && x.id && y.id);
        if (success) {
            assert(peer.SendNotice(90, x.payload));
            auto n = notice.get_future().get();
            assert(n.id == 90 && n.payload == x.payload);
            y.payload.front() += 10;
            x.payload.front() += 10;
            assert(peer.SendReply(y.id, y.payload) && peer.SendReply(x.id, x.payload));
        } else {
            peer.Shutdown();  // both outstanding transactions must wake
        }
    }
}
}  // namespace

int main(int argc, char** argv)
{
    if (argc != 1 && argc != 3) return 2;
    if (argc == 3) {
        char* end;
        const unsigned port = std::strtoul(argv[2], &end, 10);
        const auto found = Discover(argv[1]);
        if (!port || *end || found != port) {
            std::fprintf(stderr, "Expected stock IPC port %u, found %hu; no connection made\n", port, found);
            return 2;
        }
        auto sync = Reference(Connect(argv[1], nullptr, 0));
        Jet::DynamicBuffer input(sync.data(), static_cast<unsigned long>(sync.size()), true);
        TBuffer stream(input);
        auto language = stream.ReadString();
        assert(!stream.Failed() && stream.AtEnd() && sync == Text(language));
        assert(sync == Reference(Connect(argv[1], nullptr, 1)));
        std::puts("Stock 61388: both session modes matched for commands 22 and 102");
    }
    Lab lab;
    DependencyDatabase db;
    const KUID edge[]{linked};
    assert(db.Open(":memory:") && db.Replace(query, edge));
    AssetIndex index;
    index.dependencies = &db;
    index.tables.archives.push_back({1, 18, "dir\\archive", "label", 23, {query}});
    index.records = {{query, linked}, {linked, query}};
    index.mappings = {{linked, target}, {query, invalid}};
    index.settings.emplace(std::pair{"internet", "language"}, "US");
    index.Rebuild();
    RpcServer server(index);
    Cancellation(lab, server);
    Transactions(lab, server);
    Archives(lab, server);
    Validation(lab, server);
    HostLifetime(lab);
    Failures(lab, server);
    ShutdownBeforeReady(lab);
    ShutdownRequest(lab);
    ReplyGate(lab);
    InterruptedCallback(lab);
    StalledReply(lab);
    std::puts("RPC replay, interleaved clients, cancellation and pending replies passed");
}
