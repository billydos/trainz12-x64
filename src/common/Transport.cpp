#include "Transport.h"

#include <winsock2.h>
#include <windows.h>
#include <jet/KernelStandard.h>

#include <bit>
#include <cstring>
#include <utility>

namespace Trainz {
namespace {

static_assert(std::endian::native == std::endian::little);
constexpr uint32_t ClientSignature = 0x54414443, ServerSignature = 0x54414444;
constexpr uint32_t Build = 61388;
constexpr uint32_t MaxPayload = 64 * 1024 * 1024;  // local allocation limit, not a wire field
constexpr DWORD LoginTimeout = 5000;

struct Winsock {
    bool ready;
    Winsock()
    {
        WSADATA data;
        ready = WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }
    ~Winsock() { if (ready) WSACleanup(); }
};

SOCKET NewSocket()
{
    static const Winsock winsock;
    return winsock.ready ? socket(AF_INET, SOCK_STREAM, IPPROTO_TCP) : INVALID_SOCKET;
}

sockaddr_in Loopback(uint16_t port)
{
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);
    return address;
}

bool SetSocketTimeout(SOCKET s, int option, DWORD milliseconds)
{
    return setsockopt(s, SOL_SOCKET, option, reinterpret_cast<const char*>(&milliseconds), sizeof(milliseconds)) == 0;
}

bool Receive(SOCKET s, void* data, size_t size)
{
    auto* p = static_cast<char*>(data);
    while (size) {
        const int n = recv(s, p, static_cast<int>(size), 0);
        if (n <= 0) return false;
        p += n;
        size -= n;
    }
    return true;
}

bool Send(SOCKET s, const void* data, size_t size)
{
    auto* p = static_cast<const char*>(data);
    while (size) {
        const int n = send(s, p, static_cast<int>(size), 0);
        if (n <= 0) return false;
        p += n;
        size -= n;
    }
    return true;
}

// 570220 initializes this mapping; 570310 claims the database, not the mutex.
constexpr uint32_t Nobody = UINT32_MAX;
struct SharedState {
    uint32_t coordinator, owner, requester, changes, version;
    uint8_t participants;
    uint32_t exclusive;
    uint8_t allowJoin;
    uint32_t port;
};
static_assert(sizeof(SharedState) == 0x24 && offsetof(SharedState, port) == 0x20);

struct MutexLock {
    HANDLE handle;
    explicit MutexLock(HANDLE mutex, bool alreadyOwned = false) : handle(mutex)
    {
        if (alreadyOwned) return;
        const DWORD result = WaitForSingleObject(handle, LoginTimeout);
        if (result != WAIT_OBJECT_0 && result != WAIT_ABANDONED) handle = nullptr;
    }
    ~MutexLock() { if (handle) ReleaseMutex(handle); }
};

bool Alive(uint32_t pid)
{
    return pid && pid != Nobody && Jet::Thread::IsProcessAlive(pid);
}

}  // namespace

class TrainzIPC {
public:
    ~TrainzIPC()
    {
        if (published_) {
            MutexLock lock(mutex_);
            auto& state = *static_cast<SharedState*>(mapping_.Data());
            if (lock.handle && state.owner == Jet::Thread::GetProcessId() && state.port == published_) {
                state.port = 0;
                state.owner = Nobody;
                if (coordinator_ && state.coordinator == Jet::Thread::GetProcessId()) state.coordinator = Nobody;
                if (state.participants) --state.participants;
            }
        }
        if (mutex_) CloseHandle(mutex_);
    }

    // 570650: slash-normalize the mutex name first, then append a *component*
    // for the mapping. A lookup must not claim ownership or increment counts.
    uint16_t Open(const char* assetsPath, uint16_t publishPort = 0)
    {
        Jet::File::Path directory(assetsPath);
        if (std::strcmp(directory.GetFileName(), "assets.tdx") != 0) return 0;
        directory.DelName(true);
        const DWORD attributes = GetFileAttributesA(directory.text);
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) return 0;

        name_.AddPath(directory.text);
        if (!name_.text[0]) return 0;
        name_.ReplaceBackSlashes();
        mutex_ = publishPort ? CreateMutexA(nullptr, TRUE, name_.text)
                             : OpenMutexA(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, name_.text);
        if (!mutex_) return 0;
        MutexLock lock(mutex_, publishPort && GetLastError() != ERROR_ALREADY_EXISTS);
        if (!lock.handle) return 0;
        name_.AddPath("-ipc2");
        if (!name_.text[0] || !mapping_.ProcessAttach() || !mapping_.Data()) return 0;
        auto& state = *static_cast<SharedState*>(mapping_.Data());
        if (!publishPort) {
            const uint32_t port = state.port;
            return port && port <= UINT16_MAX && Alive(state.owner) ? static_cast<uint16_t>(port) : 0;
        }

        const uint32_t pid = Jet::Thread::GetProcessId();
        if (state.exclusive || Alive(state.owner) || (state.requester != pid && Alive(state.requester))) return 0;
        if (!state.version && !state.coordinator) state = {Nobody, Nobody, Nobody, 0, 3, 0, 0, 0, 0};
        coordinator_ = !Alive(state.coordinator);
        if (coordinator_) state.coordinator = pid;
        ++state.participants;
        state.requester = Nobody;
        state.owner = pid;
        state.port = published_ = publishPort;
        return publishPort;
    }

    // 5702C0: a requester is pending only while this process owns the database.
    float PendingSeconds(float now)
    {
        MutexLock lock(mutex_);
        const auto& state = *static_cast<const SharedState*>(mapping_.Data());
        if (!lock.handle || state.owner != Jet::Thread::GetProcessId() || state.requester == Nobody) {
            pendingSince = 0;
            return 0;
        }
        if (!(pendingSince > 0)) pendingSince = now;
        return now - pendingSince;
    }

    bool Published()
    {
        MutexLock lock(mutex_);
        auto& state = *static_cast<SharedState*>(mapping_.Data());
        if (!lock.handle || state.owner != Jet::Thread::GetProcessId() || state.port != published_) return false;
        ++state.changes;  // 570180, only after the rename
        return true;
    }

private:
    float pendingSince = 0;
    Jet::File::Path name_{"09731AC6-B611-4e2a-B181-578073F64F24"};
    Jet::SharedMemory mapping_{name_.text, sizeof(SharedState)};
    HANDLE mutex_ = nullptr;
    uint16_t published_ = 0;
    bool coordinator_ = false;
};

uint16_t Discover(const char* assetsPath)
{
    return TrainzIPC{}.Open(assetsPath);
}

Listener::Listener() = default;
Listener::~Listener() = default;

float Listener::PendingSeconds(float now) { return ipc_ ? ipc_->PendingSeconds(now) : 0; }
bool Listener::Published() { return ipc_ && ipc_->Published(); }

bool Listener::Start(const char* assetsPath, const char* root)
{
    if (!root) root = assetsPath;
    const size_t length = root ? std::strlen(root) : 0;
    if (socket_ || !length || length >= sizeof(root_)) return false;
    Connection listener(NewSocket());
    if (!listener) return false;
    auto address = Loopback(0);
    auto* addr = reinterpret_cast<sockaddr*>(&address);
    int size = sizeof(address);
    const BOOL exclusive = TRUE;
    if (setsockopt(listener.socket_, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                   reinterpret_cast<const char*>(&exclusive), sizeof(exclusive)) ||
        bind(listener.socket_, addr, size) || listen(listener.socket_, 10) ||
        getsockname(listener.socket_, addr, &size)) return false;
    auto ipc = std::make_unique<TrainzIPC>();
    port_ = ipc->Open(assetsPath, ntohs(address.sin_port));
    if (!port_) return false;
    std::memcpy(root_, root, length + 1);
    socket_ = std::move(listener);
    ipc_ = std::move(ipc);
    return true;
}

Connection Listener::Accept(int timeoutMs)
{
    if (!socket_) return {};
    if (timeoutMs >= 0) {
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(socket_.socket_, &readable);
        const timeval timeout{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        if (select(0, &readable, nullptr, nullptr, &timeout) != 1) return {};
    }
    Connection peer(accept(socket_.socket_, nullptr, nullptr));
    if (!peer || !peer.SetTimeout(LoginTimeout)) return {};

    // 472588..47272F consumes the protocol word but only checks signature and build.
    const SOCKET s = peer.socket_;
    uint32_t signature, protocolAndBuild[2], flagAndSize[2];
    char path[0x104];
    if (!Receive(s, &signature, sizeof(signature)) || signature != ClientSignature ||
        !Receive(s, protocolAndBuild, sizeof(protocolAndBuild)) || protocolAndBuild[1] != Build ||
        !Receive(s, flagAndSize, sizeof(flagAndSize))) return {};
    peer.flag_ = flagAndSize[0];
    const auto length = flagAndSize[1];
    if (length >= sizeof(path) || !Receive(s, path, length)) return {};
    path[length] = 0;
    // Clients may idle indefinitely, but a stalled reply must release the session writer.
    if (!Jet::File::Path::IsEqual(root_, path) || !Send(s, &ServerSignature, sizeof(ServerSignature)) ||
        !SetSocketTimeout(s, SO_RCVTIMEO, 0)) return {};
    return peer;
}

Connection Connect(const char* assetsPath, const char* root, uint32_t flag)
{
    if (!root) root = assetsPath;
    const size_t length = root ? std::strlen(root) : 0;
    if (!length || length >= 0x104) return {};
    const uint16_t port = Discover(assetsPath);
    if (!port) return {};
    Connection peer(NewSocket());
    if (!peer) return {};
    const SOCKET s = peer.socket_;
    const auto address = Loopback(port);
    if (connect(s, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) || !peer.SetTimeout(LoginTimeout)) return {};

    // G:831EAA..831F8E: unlike a PString, the path excludes the terminator.
    const uint32_t header[]{ClientSignature, 0x172, Build, flag, static_cast<uint32_t>(length)};
    uint32_t reply;
    if (!Send(s, header, sizeof(header)) || !Send(s, root, length) ||
        !Receive(s, &reply, sizeof(reply)) || reply != ServerSignature || !peer.SetTimeout(0)) return {};
    peer.flag_ = flag;
    return peer;
}

Connection::Connection(Connection&& other) noexcept
    : socket_(std::exchange(other.socket_, UINTPTR_MAX)), flag_(other.flag_), shutdown_(other.shutdown_.load()) {}

Connection& Connection::operator=(Connection&& other) noexcept
{
    if (this != &other) {
        if (*this) closesocket(socket_);
        socket_ = std::exchange(other.socket_, UINTPTR_MAX);
        flag_ = other.flag_;
        shutdown_ = other.shutdown_.load();
    }
    return *this;
}

Connection::~Connection()
{
    if (*this) closesocket(socket_);
}

bool Connection::SetTimeout(uint32_t milliseconds)
{
    return SetSocketTimeout(socket_, SO_RCVTIMEO, milliseconds) && SetSocketTimeout(socket_, SO_SNDTIMEO, milliseconds);
}

void Connection::Shutdown()
{
    if (!*this || shutdown_.exchange(true)) return;
    shutdown(socket_, SD_BOTH);
    // shutdown alone does not wake a recv already blocked on another Win32 thread.
    CancelIoEx(reinterpret_cast<HANDLE>(socket_), nullptr);
}

bool Connection::Fail()
{
    Shutdown();  // after a partial frame the stream cannot be resynchronized
    return false;
}

bool Connection::Disconnect()
{
    const uint32_t end = 1;
    const bool sent = Send(socket_, &end, sizeof(end));
    Shutdown();
    return sent;
}

bool Connection::ReadPayload(std::vector<uint8_t>& payload, unsigned long* started)
{
    uint32_t length;
    payload.clear();
    if (!Receive(socket_, &length, sizeof(length)) || length > MaxPayload) return Fail();
    try {
        payload.resize(length);
    } catch (const std::bad_alloc&) {
        return Fail();
    }
    // 473008: the transaction clock includes the body transfer, not the idle wait for a header.
    if (started) *started = Jet::Time::Ms();
    if (Receive(socket_, payload.data(), length)) return true;
    payload.clear();
    return Fail();
}

bool Connection::ReadRequest(Frame& request, unsigned long* started)
{
    uint32_t header[2];
    if (!Receive(socket_, header, sizeof(header))) return Fail();
    request.command = header[0];
    request.id = header[1];
    return ReadPayload(request.payload, started);
}

bool Connection::ReadReplyHeader(uint32_t& type, uint32_t& id)
{
    if (!Receive(socket_, &type, sizeof(type)) || (type != ReplyType && type != NoticeType) ||
        !Receive(socket_, &id, sizeof(id))) return Fail();
    return true;
}

bool Connection::ReadReply(Frame& reply)
{
    return ReadReplyHeader(reply.command, reply.id) && ReadPayload(reply.payload);
}

bool Connection::SendFrame(uint32_t command, uint32_t id, std::span<const uint8_t> body)
{
    if (shutdown_ || body.size() > MaxPayload) return false;
    // One blocking send gives the entire frame one SO_SNDTIMEO budget, even on partial progress.
    uint32_t header[]{command, id, static_cast<uint32_t>(body.size())};
    WSABUF parts[]{
        {sizeof(header), reinterpret_cast<char*>(header)},
        {header[2], reinterpret_cast<char*>(const_cast<uint8_t*>(body.data()))}
    };
    DWORD sent;
    if (WSASend(socket_, parts, body.empty() ? 1 : 2, &sent, 0, nullptr, nullptr) ||
        sent != sizeof(header) + body.size()) return Fail();
    // Winsock can complete a pending send normally during shutdown. Cancellation wins locally.
    return !shutdown_;
}

bool Connection::SendRequest(const Frame& request)
{
    return SendFrame(request.command, request.id, request.payload);
}

bool Connection::SendReply(uint32_t id, std::span<const uint8_t> body)
{
    return SendFrame(ReplyType, id, body);
}

bool Connection::SendNotice(uint32_t id, std::span<const uint8_t> body)
{
    return SendFrame(NoticeType, id, body);
}

}  // namespace Trainz
