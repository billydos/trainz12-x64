// Optional live comparison: supply the isolated daemon's exact assets.tdx spelling and verified port.
#undef NDEBUG
#include "../RpcServer.h"
#include "RpcClient.h"
#include "Stream.h"

#include <windows.h>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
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

struct Lab {
    std::string directory, path;
    Listener listener;

    Lab()
    {
        char temp[MAX_PATH];
        const auto n = GetTempPathA(MAX_PATH, temp);
        assert(n && n < MAX_PATH);
        directory = std::string(temp) + "Trainz-rpc-" + std::to_string(GetCurrentProcessId());
        path = directory + "/assets.tdx";
        assert(CreateDirectoryA(directory.c_str(), nullptr) && listener.Start(path.c_str()));
    }
    ~Lab() { assert(RemoveDirectoryA(directory.c_str())); }

    std::pair<Connection, Connection> Pair(unsigned flag = 1)
    {
        auto accept = std::async(std::launch::async, [&] { return listener.Accept(5000); });
        auto client = Connect(path.c_str(), nullptr, flag);
        auto peer = accept.get();
        assert(client && peer && client.SetTimeout(5000) && peer.SetTimeout(5000));
        return {std::move(client), std::move(peer)};
    }
};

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
    };
    std::jthread concurrent(exercise, std::ref(clientA));
    exercise(clientB);
    exercise(clientA);
}

void Failures(Lab& lab, RpcServer& server)
{
    for (const auto& bad : {Frame{22, 7, Bytes(7)}, Frame{22, 7, Bytes(9)}, Frame{102, 7, Text("only one")}}) {
        auto [client, peer] = lab.Pair(0);
        std::jthread serving([&] { server.Serve(std::move(peer)); });
        Frame reply;
        assert(client.SendRequest({1, 4, {}}));  // unknown ID: no response, session remains usable
        assert(client.SendRequest({0, 5, {}}) && client.ReadReply(reply) && reply.id == 5);
        assert(client.SendRequest(bad) && !client.ReadReply(reply));
    }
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
    AssetIndex index;
    index.links = {{query, linked}, {linked, query}};
    index.mappings = {{linked, target}, {query, invalid}};
    index.settings.emplace(std::pair{"internet", "language"}, "US");
    RpcServer server(index);
    Cancellation(lab, server);
    Transactions(lab, server);
    Failures(lab, server);
    ReplyGate(lab);
    std::puts("RPC replay, interleaved clients, cancellation and pending replies passed");
}
