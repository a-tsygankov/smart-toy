#include "toy/link/connection.hpp"

namespace toy::link {

Connection::Connection(SocketHandle s, bool isClient, std::vector<uint8_t> leftover, std::string peer)
    : s_(s), client_(isClient), peer_(std::move(peer)) {
    if (!leftover.empty()) reader_.feed(leftover.data(), leftover.size());
    thread_ = std::thread([this] { readLoop(); });
}

Connection::~Connection() {
    close();
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    closeSocket(s_);
}

void Connection::readLoop() {
    std::vector<bool> ready;
    uint8_t buf[4096];
    while (!stop_) {
        ws::Message m;
        while (reader_.next(m)) {
            if (m.op == ws::Opcode::Ping) {
                sendFrame(ws::Opcode::Pong, m.data.data(), m.data.size());
            } else if (m.op == ws::Opcode::Close) {
                sendFrame(ws::Opcode::Close, m.data.data(), m.data.size());
                open_ = false;
            } else if (m.op == ws::Opcode::Text || m.op == ws::Opcode::Binary) {
                std::lock_guard<std::mutex> lock(inMu_);
                inbox_.push_back(std::move(m));
            }
        }
        if (reader_.error()) open_ = false;
        if (!open_) return;
        if (!waitReadable({s_}, 20, ready)) continue;
        const long n = recvSome(s_, buf, sizeof buf);
        if (n <= 0) {
            open_ = false;
            return;
        }
        bytesIn_ += static_cast<uint64_t>(n);
        reader_.feed(buf, static_cast<size_t>(n));
    }
}

bool Connection::sendFrame(ws::Opcode op, const uint8_t* data, size_t len) {
    const auto frame = ws::encodeFrame(op, data, len, client_);
    std::lock_guard<std::mutex> lock(sendMu_);
    if (!sendAll(s_, frame.data(), frame.size())) {
        open_ = false;
        return false;
    }
    bytesOut_ += frame.size();
    return true;
}

bool Connection::sendText(const std::string& text) {
    if (!open_) return false;
    return sendFrame(ws::Opcode::Text, reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

bool Connection::sendBinary(const std::vector<uint8_t>& data) {
    if (!open_) return false;
    return sendFrame(ws::Opcode::Binary, data.data(), data.size());
}

bool Connection::poll(ws::Message& out) {
    std::lock_guard<std::mutex> lock(inMu_);
    if (inbox_.empty()) return false;
    out = std::move(inbox_.front());
    inbox_.pop_front();
    return true;
}

void Connection::close() {
    if (open_.exchange(false)) {
        const uint8_t code[2] = {0x03, 0xE8};  // 1000 normal closure
        const auto frame = ws::encodeFrame(ws::Opcode::Close, code, 2, client_);
        std::lock_guard<std::mutex> lock(sendMu_);
        sendAll(s_, frame.data(), frame.size());
    }
}

}  // namespace toy::link
