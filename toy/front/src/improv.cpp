#include "toy/front/improv.hpp"

namespace toy::front::improv {

namespace {
constexpr char kMagic[] = "IMPROV";
constexpr uint8_t kVersion = 1;

uint8_t sum(const std::vector<uint8_t>& v, size_t n) {
    uint32_t s = 0;
    for (size_t i = 0; i < n; ++i) s += v[i];
    return static_cast<uint8_t>(s & 0xFF);
}

std::vector<uint8_t> lengthPrefixed(Command c, const std::vector<std::string>& strings) {
    std::vector<uint8_t> d{static_cast<uint8_t>(c), 0};
    for (const auto& s : strings) {
        const size_t n = s.size() > 255 ? 255 : s.size();
        d.push_back(static_cast<uint8_t>(n));
        d.insert(d.end(), s.begin(), s.begin() + static_cast<long>(n));
    }
    d[1] = static_cast<uint8_t>(d.size() - 2);
    return d;
}
}  // namespace

Parser::Result Parser::feed(uint8_t byte, Request& req) {
    const size_t pos = buf_.size();
    if (pos < 6) {
        if (byte != static_cast<uint8_t>(kMagic[pos])) {
            buf_.clear();
            if (byte == 'I') buf_.push_back(byte);  // could start a new frame
            return Result::Pending;
        }
        buf_.push_back(byte);
        return Result::Pending;
    }
    if (pos == 6 && byte != kVersion) {
        buf_.clear();
        return Result::Pending;
    }
    buf_.push_back(byte);
    if (buf_.size() < 9) return Result::Pending;
    const size_t len = buf_[8];
    if (buf_.size() < 9 + len + 1) return Result::Pending;

    std::vector<uint8_t> f;
    f.swap(buf_);
    if (sum(f, f.size() - 1) != f.back()) return Result::BadFrame;
    if (f[7] != static_cast<uint8_t>(Type::Rpc)) return Result::Pending;  // not for us
    if (len < 2 || f[10] != len - 2) return Result::BadFrame;

    req = Request{};
    req.command = static_cast<Command>(f[9]);
    if (req.command == Command::WifiSettings) {
        const size_t end = 9 + len;
        size_t p = 11;
        if (p >= end) return Result::BadFrame;
        const size_t sl = f[p++];
        if (p + sl >= end) return Result::BadFrame;
        req.ssid.assign(f.begin() + static_cast<long>(p), f.begin() + static_cast<long>(p + sl));
        p += sl;
        const size_t pl = f[p++];
        if (p + pl > end) return Result::BadFrame;
        req.password.assign(f.begin() + static_cast<long>(p), f.begin() + static_cast<long>(p + pl));
    }
    return Result::Request;
}

std::vector<uint8_t> frame(Type type, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> f(kMagic, kMagic + 6);
    f.push_back(kVersion);
    f.push_back(static_cast<uint8_t>(type));
    f.push_back(static_cast<uint8_t>(data.size()));
    f.insert(f.end(), data.begin(), data.end());
    f.push_back(sum(f, f.size()));
    return f;
}

std::vector<uint8_t> stateFrame(State s) { return frame(Type::CurrentState, {static_cast<uint8_t>(s)}); }
std::vector<uint8_t> errorFrame(Error e) { return frame(Type::ErrorState, {static_cast<uint8_t>(e)}); }
std::vector<uint8_t> rpcResult(Command c, const std::vector<std::string>& strings) {
    return frame(Type::RpcResult, lengthPrefixed(c, strings));
}
std::vector<uint8_t> rpcRequest(Command c, const std::vector<std::string>& strings) {
    return frame(Type::Rpc, lengthPrefixed(c, strings));
}

}  // namespace toy::front::improv
