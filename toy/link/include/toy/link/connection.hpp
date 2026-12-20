// One open WebSocket on its own reader thread. Received messages queue up for
// poll(); sends are thread-safe and write straight to the socket.
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "toy/link/net.hpp"
#include "toy/link/websocket.hpp"

namespace toy::link {

class Connection {
public:
    // Takes ownership of the socket. isClient: frames are masked.
    Connection(SocketHandle s, bool isClient, std::vector<uint8_t> leftover, std::string peer);
    ~Connection();
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    bool open() const { return open_; }
    const std::string& peer() const { return peer_; }
    bool sendText(const std::string& text);
    bool sendBinary(const std::vector<uint8_t>& data);
    // Next text or binary message (ping/pong are handled inside).
    bool poll(ws::Message& out);
    // Sends a close frame and shuts the socket.
    void close();

    uint64_t bytesIn() const { return bytesIn_; }
    uint64_t bytesOut() const { return bytesOut_; }

private:
    void readLoop();
    bool sendFrame(ws::Opcode op, const uint8_t* data, size_t len);

    SocketHandle s_;
    bool client_;
    std::string peer_;
    std::atomic<bool> open_{true};
    std::atomic<bool> stop_{false};
    std::atomic<uint64_t> bytesIn_{0}, bytesOut_{0};
    ws::Reader reader_;
    std::mutex sendMu_, inMu_;
    std::deque<ws::Message> inbox_;
    std::thread thread_;
};

}  // namespace toy::link
