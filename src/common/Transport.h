#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace Trainz {

inline constexpr uint32_t ReplyType = 0x7265706c;
inline constexpr uint32_t NoticeType = 0x6e6f7465;

struct Frame {
    uint32_t command = 0;  // ReplyType or NoticeType on the return path
    uint32_t id = 0;
    std::vector<uint8_t> payload;
};

// One reader at a time; the caller serializes writes independently. Shutdown can
// interrupt either side. Move/destroy only after both sides have stopped.
class Connection {
public:
    Connection() = default;
    Connection(Connection&& other) noexcept;
    Connection& operator=(Connection&& other) noexcept;
    ~Connection();
    explicit operator bool() const { return socket_ != UINTPTR_MAX; }
    uint32_t SessionFlag() const { return flag_; }
    bool SetTimeout(uint32_t milliseconds);  // per send/receive, 0 to disable

    bool ReadRequest(Frame& request, unsigned long* started = nullptr);
    bool SendReply(uint32_t id, std::span<const uint8_t> body);
    bool SendNotice(uint32_t id, std::span<const uint8_t> body);
    bool SendRequest(const Frame& request);
    bool ReadReply(Frame& reply);

    // G:831C50 reads only the first two words. The waiting caller reads the
    // length and body before releasing the receive gate (G:832609..8327AD).
    bool ReadReplyHeader(uint32_t& type, uint32_t& id);
    bool ReadPayload(std::vector<uint8_t>& payload, unsigned long* started = nullptr);
    bool Disconnect();  // client: send the single final word before shutdown
    void Shutdown();

private:
    friend class Listener;
    friend Connection Connect(const char*, const char*, uint32_t);
    explicit Connection(uintptr_t socket) : socket_(socket) {}
    bool SendFrame(uint32_t command, uint32_t id, std::span<const uint8_t> body);
    bool Fail();

    uintptr_t socket_ = UINTPTR_MAX;
    uint32_t flag_ = 0;
    std::atomic<bool> shutdown_{false};
};

// The original uses the same full path to UserData/assets.tdx for both IPC
// discovery and the session. Preserve its spelling (including case).
uint16_t Discover(const char* assetsPath);
Connection Connect(const char* assetsPath, const char* root = nullptr, uint32_t flag = 1);

class TrainzIPC;

class Listener {
public:
    Listener();
    ~Listener();
    bool Start(const char* assetsPath, const char* root = nullptr);
    uint16_t Port() const { return port_; }
    Connection Accept(int timeoutMs = -1);  // wait for a peer, then perform a bounded login
    float PendingSeconds(float now);
    bool Published();

private:
    Connection socket_;
    std::unique_ptr<TrainzIPC> ipc_;
    char root_[0x104];
    uint16_t port_ = 0;
};

}  // namespace Trainz
