// A small WebSocket (RFC 6455) codec and handshake, enough for the device
// link: text and binary messages, ping/pong and close, no extensions.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "toy/link/net.hpp"

namespace toy::link::ws {

enum class Opcode : uint8_t { Continuation = 0, Text = 1, Binary = 2, Close = 8, Ping = 9, Pong = 10 };

// SHA-1 digest (20 bytes) and base64, for Sec-WebSocket-Accept.
std::vector<uint8_t> sha1(const std::string& data);
std::string base64(const uint8_t* data, size_t len);
// The Sec-WebSocket-Accept value for a client's Sec-WebSocket-Key.
std::string acceptKey(const std::string& clientKey);

// One frame on the wire. Clients must mask; servers must not.
std::vector<uint8_t> encodeFrame(Opcode op, const uint8_t* payload, size_t len, bool mask);

struct Message {
    Opcode op = Opcode::Text;  // Text, Binary, Close, Ping or Pong
    std::vector<uint8_t> data;
    std::string text() const { return std::string(data.begin(), data.end()); }
};

// Reassembles frames (fragmented or not) from a byte stream.
class Reader {
public:
    explicit Reader(size_t maxMessage = 1 << 20) : max_(maxMessage) {}
    void feed(const uint8_t* data, size_t len) { buf_.insert(buf_.end(), data, data + len); }
    // Next complete message, if any. Sets error() on a protocol violation.
    bool next(Message& out);
    bool error() const { return error_; }

private:
    std::vector<uint8_t> buf_;
    std::vector<uint8_t> partial_;
    Opcode partialOp_ = Opcode::Text;
    bool inPartial_ = false;
    bool error_ = false;
    size_t max_;
};

// The pieces of a server's handshake, for a server that also answers plain
// HTTP requests. readHead reads up to the empty line after the headers (extra
// bytes go to leftover); header finds one by name, "" when absent.
bool readHead(SocketHandle s, int timeoutMs, std::string& head, std::vector<uint8_t>& leftover, std::string& error);
std::string header(const std::string& head, const std::string& name);
bool isUpgrade(const std::string& head);
bool acceptUpgrade(SocketHandle s, const std::string& head);

// Server side: reads the HTTP upgrade request (blocking, bounded by
// timeoutMs) and answers it. Returns false and sends 400/404 on a bad request.
// leftover receives any bytes read past the request.
bool serverHandshake(SocketHandle s, const std::string& path, int timeoutMs, std::string& error,
                     std::vector<uint8_t>& leftover);
// Client side: sends the upgrade request and checks the answer.
bool clientHandshake(SocketHandle s, const std::string& host, const std::string& path, int timeoutMs,
                     std::string& error, std::vector<uint8_t>& leftover);

}  // namespace toy::link::ws
