#include "toy/link/websocket.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <random>

namespace toy::link::ws {

namespace {

uint32_t rol(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

bool sendString(SocketHandle s, const std::string& text) {
    return sendAll(s, reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

}  // namespace

bool readHead(SocketHandle s, int timeoutMs, std::string& head, std::vector<uint8_t>& leftover, std::string& error) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    std::string buf;
    std::vector<bool> ready;
    while (true) {
        const size_t end = buf.find("\r\n\r\n");
        if (end != std::string::npos) {
            head = buf.substr(0, end + 4);
            leftover.assign(buf.begin() + static_cast<std::ptrdiff_t>(end + 4), buf.end());
            return true;
        }
        if (buf.size() > 8192) {
            error = "handshake too long";
            return false;
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if (left <= 0) {
            error = "handshake timed out";
            return false;
        }
        if (!waitReadable({s}, static_cast<int>(left), ready)) continue;
        uint8_t tmp[1024];
        const long n = recvSome(s, tmp, sizeof tmp);
        if (n <= 0) {
            error = "closed during handshake";
            return false;
        }
        buf.append(reinterpret_cast<char*>(tmp), static_cast<size_t>(n));
    }
}

std::string header(const std::string& head, const std::string& name) {
    const std::string want = lower(name) + ":";
    size_t at = head.find("\r\n");
    while (at != std::string::npos && at + 2 < head.size()) {
        const size_t next = head.find("\r\n", at + 2);
        const std::string line = head.substr(at + 2, next == std::string::npos ? std::string::npos : next - at - 2);
        if (lower(line).compare(0, want.size(), want) == 0) return trim(line.substr(want.size()));
        at = next;
    }
    return "";
}

std::vector<uint8_t> sha1(const std::string& data) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    std::vector<uint8_t> msg(data.begin(), data.end());
    const uint64_t bits = static_cast<uint64_t>(msg.size()) * 8;
    msg.push_back(0x80);
    while (msg.size() % 64 != 56) msg.push_back(0);
    for (int i = 7; i >= 0; --i) msg.push_back(static_cast<uint8_t>(bits >> (i * 8)));
    for (size_t off = 0; off < msg.size(); off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i)
            w[i] = (uint32_t(msg[off + i * 4]) << 24) | (uint32_t(msg[off + i * 4 + 1]) << 16) |
                   (uint32_t(msg[off + i * 4 + 2]) << 8) | uint32_t(msg[off + i * 4 + 3]);
        for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) f = (b & c) | (~b & d), k = 0x5A827999;
            else if (i < 40) f = b ^ c ^ d, k = 0x6ED9EBA1;
            else if (i < 60) f = (b & c) | (b & d) | (c & d), k = 0x8F1BBCDC;
            else f = b ^ c ^ d, k = 0xCA62C1D6;
            const uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rol(b, 30);
            b = a;
            a = t;
        }
        h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e;
    }
    std::vector<uint8_t> out(20);
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 4; ++j) out[i * 4 + j] = static_cast<uint8_t>(h[i] >> (24 - j * 8));
    return out;
}

std::string base64(const uint8_t* data, size_t len) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = uint32_t(data[i]) << 16;
        if (i + 1 < len) v |= uint32_t(data[i + 1]) << 8;
        if (i + 2 < len) v |= data[i + 2];
        out += t[(v >> 18) & 63];
        out += t[(v >> 12) & 63];
        out += i + 1 < len ? t[(v >> 6) & 63] : '=';
        out += i + 2 < len ? t[v & 63] : '=';
    }
    return out;
}

std::string acceptKey(const std::string& clientKey) {
    const auto d = sha1(clientKey + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    return base64(d.data(), d.size());
}

std::vector<uint8_t> encodeFrame(Opcode op, const uint8_t* payload, size_t len, bool mask) {
    std::vector<uint8_t> f;
    f.reserve(len + 14);
    f.push_back(static_cast<uint8_t>(0x80 | static_cast<uint8_t>(op)));
    const uint8_t m = mask ? 0x80 : 0;
    if (len < 126) {
        f.push_back(static_cast<uint8_t>(m | len));
    } else if (len < 65536) {
        f.push_back(m | 126);
        f.push_back(static_cast<uint8_t>(len >> 8));
        f.push_back(static_cast<uint8_t>(len));
    } else {
        f.push_back(m | 127);
        for (int i = 7; i >= 0; --i) f.push_back(static_cast<uint8_t>(static_cast<uint64_t>(len) >> (i * 8)));
    }
    uint8_t key[4] = {0, 0, 0, 0};
    if (mask) {
        static thread_local std::mt19937 rng(std::random_device{}());
        const uint32_t r = rng();
        for (int i = 0; i < 4; ++i) key[i] = static_cast<uint8_t>(r >> (i * 8));
        f.insert(f.end(), key, key + 4);
    }
    for (size_t i = 0; i < len; ++i) f.push_back(static_cast<uint8_t>(payload[i] ^ key[i & 3]));
    return f;
}

bool Reader::next(Message& out) {
    while (!error_) {
        if (buf_.size() < 2) return false;
        const bool fin = buf_[0] & 0x80;
        const auto op = static_cast<Opcode>(buf_[0] & 0x0F);
        const bool masked = buf_[1] & 0x80;
        uint64_t len = buf_[1] & 0x7F;
        size_t at = 2;
        if (len == 126) {
            if (buf_.size() < 4) return false;
            len = (uint64_t(buf_[2]) << 8) | buf_[3];
            at = 4;
        } else if (len == 127) {
            if (buf_.size() < 10) return false;
            len = 0;
            for (int i = 0; i < 8; ++i) len = (len << 8) | buf_[2 + i];
            at = 10;
        }
        if (len > max_) {
            error_ = true;
            return false;
        }
        uint8_t key[4] = {0, 0, 0, 0};
        if (masked) {
            if (buf_.size() < at + 4) return false;
            std::copy(buf_.begin() + static_cast<std::ptrdiff_t>(at), buf_.begin() + static_cast<std::ptrdiff_t>(at + 4), key);
            at += 4;
        }
        if (buf_.size() < at + len) return false;
        std::vector<uint8_t> payload(buf_.begin() + static_cast<std::ptrdiff_t>(at),
                                     buf_.begin() + static_cast<std::ptrdiff_t>(at + len));
        for (size_t i = 0; i < payload.size(); ++i) payload[i] ^= key[i & 3];
        buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(at + len));

        const uint8_t code = static_cast<uint8_t>(op);
        if (code >= 8) {  // control frames are never fragmented
            if (!fin || payload.size() > 125) {
                error_ = true;
                return false;
            }
            out.op = op;
            out.data = std::move(payload);
            return true;
        }
        if (op == Opcode::Continuation) {
            if (!inPartial_) {
                error_ = true;
                return false;
            }
            partial_.insert(partial_.end(), payload.begin(), payload.end());
        } else if (op == Opcode::Text || op == Opcode::Binary) {
            if (inPartial_) {
                error_ = true;
                return false;
            }
            partial_ = std::move(payload);
            partialOp_ = op;
            inPartial_ = true;
        } else {
            error_ = true;
            return false;
        }
        if (partial_.size() > max_) {
            error_ = true;
            return false;
        }
        if (fin) {
            out.op = partialOp_;
            out.data = std::move(partial_);
            partial_.clear();
            inPartial_ = false;
            return true;
        }
    }
    return false;
}

bool isUpgrade(const std::string& head) {
    return !header(head, "Sec-WebSocket-Key").empty() && lower(header(head, "Upgrade")) == "websocket";
}

bool acceptUpgrade(SocketHandle s, const std::string& head) {
    return sendString(s, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                         "Sec-WebSocket-Accept: " + acceptKey(header(head, "Sec-WebSocket-Key")) + "\r\n\r\n");
}

bool serverHandshake(SocketHandle s, const std::string& path, int timeoutMs, std::string& error,
                     std::vector<uint8_t>& leftover) {
    std::string head;
    if (!readHead(s, timeoutMs, head, leftover, error)) return false;
    const size_t sp1 = head.find(' ');
    const size_t sp2 = head.find(' ', sp1 + 1);
    const std::string method = head.substr(0, sp1);
    std::string target = sp1 == std::string::npos ? "" : head.substr(sp1 + 1, sp2 - sp1 - 1);
    const size_t q = target.find('?');
    if (q != std::string::npos) target.resize(q);
    if (method != "GET" || !isUpgrade(head)) {
        sendString(s, "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        error = "not a WebSocket request";
        return false;
    }
    if (target != path) {
        sendString(s, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        error = "unknown path " + target;
        return false;
    }
    return acceptUpgrade(s, head);
}

bool clientHandshake(SocketHandle s, const std::string& host, const std::string& path, int timeoutMs,
                     std::string& error, std::vector<uint8_t>& leftover) {
    std::mt19937 rng(std::random_device{}());
    uint8_t raw[16];
    for (auto& b : raw) b = static_cast<uint8_t>(rng());
    const std::string key = base64(raw, sizeof raw);
    if (!sendString(s, "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                       "Sec-WebSocket-Key: " + key + "\r\nSec-WebSocket-Version: 13\r\n\r\n")) {
        error = "send failed";
        return false;
    }
    std::string head;
    if (!readHead(s, timeoutMs, head, leftover, error)) return false;
    if (head.compare(0, 12, "HTTP/1.1 101") != 0) {
        error = "server refused: " + head.substr(0, head.find("\r\n"));
        return false;
    }
    if (header(head, "Sec-WebSocket-Accept") != acceptKey(key)) {
        error = "bad Sec-WebSocket-Accept";
        return false;
    }
    return true;
}

}  // namespace toy::link::ws
