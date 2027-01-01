// Independent wire peers for the 61388 paths in notes/TADDaemon.md. No game,
// installed profile or fixed port is required.
#undef NDEBUG
#include "../Transport.h"

#include <winsock2.h>
#include <windows.h>
#include <jet/KernelStandard.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <future>
#include <initializer_list>
#include <string>
#include <utility>

namespace {
using namespace Trainz;
using namespace std::chrono_literals;

sockaddr_in Local(uint16_t port)
{
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);
    return address;
}

void Timeout(SOCKET socket)
{
    const DWORD ms = 5000;
    assert(!setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms)));
}

SOCKET Dial(uint16_t port)
{
    const SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    assert(s != INVALID_SOCKET);
    const auto address = Local(port);
    assert(!connect(s, reinterpret_cast<const sockaddr*>(&address), sizeof(address)));
    Timeout(s);
    return s;
}

void Write(SOCKET s, const void* bytes, int size)
{
    // These small fixed fixtures fit the send buffer. Deliberately split writes.
    const auto* p = static_cast<const char*>(bytes);
    assert(send(s, p, 1, 0) == 1);
    if (size > 1) assert(send(s, p + 1, size - 1, 0) == size - 1);
}

void Expect(SOCKET s, const void* bytes, int size)
{
    char received[260];
    assert(size <= static_cast<int>(sizeof(received)));
    assert(recv(s, received, size, MSG_WAITALL) == size);
    assert(!std::memcmp(received, bytes, size));
}

void TestServer(Listener& listener, std::string path)
{
    std::replace(path.begin(), path.end(), '\\', '/');
    assert(Discover(path.c_str()) == listener.Port());
    const uint32_t length = static_cast<uint32_t>(path.size());
    const uint32_t login[]{0x54414443, 0x172, 61388, 0x78563412, length};
    const uint32_t ack = 0x54414444;
    const uint32_t request[]{22, 0x10203040, 8, 0x04030201, 0x08070605};
    const std::vector<uint8_t> body{1, 2, 3, 4, 5, 6, 7, 8};
    const uint32_t responses[]{0x6e6f7465, 37, 0, 0x7265706c, 0x10203040, 8, 0x04030201, 0x08070605};

    const SOCKET s = Dial(listener.Port());
    Write(s, login, sizeof(login));
    Write(s, path.data(), length);
    Connection peer = listener.Accept(5000);
    assert(peer && peer.SessionFlag() == 0x78563412 && peer.SetTimeout(5000));
    Expect(s, &ack, sizeof(ack));
    Write(s, request, sizeof(request));
    Frame frame;
    assert(peer.ReadRequest(frame));
    assert(frame.command == 22 && frame.id == 0x10203040 && frame.payload == body);
    assert(peer.SendNotice(37, {}) && peer.SendReply(frame.id, body));
    Expect(s, responses, sizeof(responses));
    Write(s, request, sizeof(request) - 1);
    assert(!shutdown(s, SD_SEND));
    assert(!peer.ReadRequest(frame) && frame.payload.empty());
    assert(!peer.SendReply(frame.id, body));
    closesocket(s);

    auto reject = [&](std::initializer_list<uint32_t> words) {
        const SOCKET bad = Dial(listener.Port());
        Write(bad, words.begin(), static_cast<int>(words.size() * 4));
        assert(!shutdown(bad, SD_SEND));
        assert(!listener.Accept(5000));
        char byte;
        assert(recv(bad, &byte, 1, 0) <= 0);
        closesocket(bad);
    };
    reject({0x54414444});
    reject({0x54414443, 0x172, 61387});
    reject({0x54414443, 0x172, 61388, 1, 260});
    reject({0x54414443, 0x172, 61388, 1, 7, 0x64636261});
    reject({0x54414443, 0x172, 61388, 1, 4, 0x64636261});

    const SOCKET huge = Dial(listener.Port());
    const uint32_t alternate[]{0x54414443, 0x173, 61388, 0, length};
    Write(huge, alternate, sizeof(alternate));
    Write(huge, path.data(), length);
    peer = listener.Accept(5000);  // the daemon skips the protocol value
    assert(peer && !peer.SessionFlag() && peer.SetTimeout(5000));
    Expect(huge, &ack, sizeof(ack));
    const uint32_t invalid[]{22, 1, UINT32_MAX};
    Write(huge, invalid, sizeof(invalid));
    assert(!peer.ReadRequest(frame));
    closesocket(huge);
}

// Read the actual client bytes, and withhold the payload until the client has
// passed the two-word gate. This catches accidental eager reads of the length.
void TestClient(const std::string& path, DWORD* state)
{
    const SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    assert(server != INVALID_SOCKET);
    auto address = Local(0);
    auto* addr = reinterpret_cast<sockaddr*>(&address);
    int size = sizeof(address);
    assert(!bind(server, addr, size) && !listen(server, 1) && !getsockname(server, addr, &size));
    state[1] = GetCurrentProcessId();
    state[8] = ntohs(address.sin_port);
    const uint32_t login[]{0x54414443, 0x172, 61388, 0, static_cast<uint32_t>(path.size())};
    const uint32_t ack = 0x54414444;
    auto start = [&](uint32_t answer) {
        auto client = std::async(std::launch::async, [&] { return Connect(path.c_str(), nullptr, 0); });
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(server, &readable);
        const timeval timeout{5, 0};
        assert(select(0, &readable, nullptr, nullptr, &timeout) == 1);
        const SOCKET s = accept(server, nullptr, nullptr);
        assert(s != INVALID_SOCKET);
        Timeout(s);
        Expect(s, login, sizeof(login));
        Expect(s, path.data(), static_cast<int>(path.size()));
        Write(s, &answer, sizeof(answer));
        return std::pair{s, client.get()};
    };
    auto [bad, failed] = start(0x54414443);
    assert(!failed);
    closesocket(bad);

    auto [s, peer] = start(ack);
    assert(peer && !peer.SessionFlag() && peer.SetTimeout(5000));
    const Frame request{22, 0x76543210, {1, 2, 3, 4, 5, 6, 7, 8}};
    const uint32_t wire[]{22, 0x76543210, 8, 0x04030201, 0x08070605};
    assert(peer.SendRequest(request));
    Expect(s, wire, sizeof(wire));
    const uint32_t headers[]{0x6e6f7465, 7, 4, 0x01020304, 0x7265706c, 0x76543210};
    Write(s, headers, sizeof(headers));
    Frame frame;
    assert(peer.ReadReply(frame));
    assert(frame.command == NoticeType && frame.id == 7 && frame.payload == std::vector<uint8_t>({4, 3, 2, 1}));
    assert(peer.ReadReplyHeader(frame.command, frame.id));
    assert(frame.command == ReplyType && frame.id == request.id);
    Write(s, wire + 2, 12);
    assert(peer.ReadPayload(frame.payload) && frame.payload == request.payload);
    const uint32_t final[]{0, 0, 0, 1};
    assert(peer.SendRequest({0, 0, {}}) && peer.Disconnect());
    Expect(s, final, sizeof(final));
    char byte;
    assert(recv(s, &byte, 1, 0) == 0);
    closesocket(s);

    auto [unknown, reader] = start(ack);
    assert(reader && reader.SetTimeout(5000));
    Write(unknown, &ack, sizeof(ack));
    assert(!reader.ReadReply(frame));
    assert(!reader.SendRequest(request));
    closesocket(unknown);
    closesocket(server);
    state[8] = 0;
    state[1] = UINT32_MAX;
}

void TestShutdown(Listener& listener, const char* path)
{
    auto client = std::async(std::launch::async, [path] { return Connect(path); });
    auto peer = listener.Accept(5000);
    auto source = client.get();
    assert(peer && source && peer.SessionFlag() == 1 && source.SetTimeout(5000));
    std::promise<void> reading;
    auto blocked = std::async(std::launch::async, [&] {
        Frame frame;
        reading.set_value();
        return peer.ReadRequest(frame);
    });
    reading.get_future().wait();
    // Seeing the header proves the writer is inside the send. Leave the body unread.
    auto writing = std::async(std::launch::async, [&] {
        return peer.SendReply(17, std::vector<uint8_t>(16 * 1024 * 1024));
    });
    uint32_t type, id;
    assert(source.ReadReplyHeader(type, id) && type == ReplyType && id == 17);
    assert(writing.wait_for(0s) == std::future_status::timeout);
    peer.Shutdown();
    assert(blocked.wait_for(2s) == std::future_status::ready && !blocked.get());
    assert(writing.wait_for(2s) == std::future_status::ready && !writing.get());
}

}  // namespace

int main()
{
    char temp[MAX_PATH];
    const auto n = GetTempPathA(MAX_PATH, temp);
    assert(n && n < MAX_PATH);
    const auto directory = std::string(temp) + "Trainz-transport-" + std::to_string(GetCurrentProcessId());
    const auto path = directory + "\\assets.tdx";
    const char* assets = path.c_str();
    assert(CreateDirectoryA(directory.c_str(), nullptr));
    assert(!Discover(assets));
    {
        Listener first;
        assert(!first.Start((directory + "\\other.tdx").c_str()));
        assert(first.Start(assets));
        assert(first.Port() && Discover(assets) == first.Port());
        assert(!first.Accept(0));
        Listener duplicate;
        assert(!duplicate.Start(assets) && Discover(assets) == first.Port());
        TestServer(first, path);
        TestShutdown(first, assets);
    }
    assert(!Discover(assets));

    // Simulate the client arriving before the daemon with its own live mapping.
    auto name = "09731AC6-B611-4e2a-B181-578073F64F24/" + directory;
    std::replace(name.begin(), name.end(), '\\', '/');
    const HANDLE mutex = CreateMutexA(nullptr, FALSE, name.c_str());
    assert(mutex && GetLastError() != ERROR_ALREADY_EXISTS);
    name += "/-ipc2";
    Jet::SharedMemory mapping(name.c_str(), 0x24);
    assert(mapping.ProcessAttach());
    auto* state = static_cast<DWORD*>(mapping.Data());
    state[0] = GetCurrentProcessId();
    state[1] = state[2] = UINT32_MAX;
    state[3] = 47;
    state[4] = 3;
    state[5] = 1;
    state[6] = 1;
    {
        Listener next;
        assert(!next.Start(assets));
        state[6] = 0;
        assert(next.Start(assets));
        assert(state[1] == GetCurrentProcessId() && state[8] == next.Port() && state[3] == 47);
        assert(next.PendingSeconds(10) == 0);
        state[2] = 123;
        assert(next.PendingSeconds(11) == 0 && next.PendingSeconds(16.25f) == 5.25f);
        state[2] = UINT32_MAX;
        assert(next.PendingSeconds(17) == 0);
        assert(next.Published() && state[3] == 48);
    }
    assert(state[0] == GetCurrentProcessId() && state[1] == UINT32_MAX && !state[8] && !Discover(assets));
    TestClient(path, state);
    CloseHandle(mutex);
    assert(RemoveDirectoryA(directory.c_str()));
    std::puts("TAD transport: discovery, login, frames, disconnect and failure paths passed");
}
