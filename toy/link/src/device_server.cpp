#include "toy/link/device_server.hpp"

#include <chrono>

namespace toy::link {

uint64_t steadyMs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::steady_clock::now().time_since_epoch())
                                     .count());
}

DeviceServer::DeviceServer() = default;

DeviceServer::~DeviceServer() { stop(); }

bool DeviceServer::start(const DeviceServerConfig& cfg, std::string& error) {
    stop();
    cfg_ = cfg;
    if (cfg_.name.empty()) cfg_.name = hostName();
    host_ = cfg_.loopbackOnly ? "127.0.0.1" : primaryIPv4();
    listener_ = tcpListen(cfg_.port, cfg_.loopbackOnly, port_, error);
    if (listener_ == kNoSocket) return false;
    if (cfg_.discovery) {
        std::string udpError;
        udp_ = udpOpen(cfg_.discoveryPort, udpError);
        if (udp_ == kNoSocket) {
            // Another program holds the port: still send beacons (from any
            // port), only probes go unanswered. Devices hear us within a second.
            std::string err2;
            udp_ = udpOpen(0, err2);
            events_.push_back({DeviceEvent::Kind::Log, "",
                               udp_ == kNoSocket ? "discovery off: " + udpError
                                                 : "beacons only (" + udpError + ")",
                               {}, {}});
        }
    }
    running_ = true;
    thread_ = std::thread([this] { acceptLoop(); });
    return true;
}

void DeviceServer::stop() {
    running_ = false;
    if (thread_.joinable()) thread_.join();
    if (current_) current_->close();
    current_.reset();
    {
        std::lock_guard<std::mutex> lock(pendingMu_);
        pending_.clear();
    }
    closeSocket(listener_);
    closeSocket(udp_);
    listener_ = udp_ = kNoSocket;
    stats_ = {};
}

std::string DeviceServer::url() const {
    return "ws://" + host_ + ":" + std::to_string(port_) + kDevicePath;
}

void DeviceServer::acceptLoop() {
    std::vector<bool> ready;
    uint64_t lastBeacon = 0;
    const uint64_t startedMs = steadyMs();
    std::string beacon;
    while (running_) {
        const uint64_t now = steadyMs();
        {
            std::lock_guard<std::mutex> lock(statusMu_);
            SimStatus st = status_;
            st.device = linkedDevice_;
            st.uptimeS = static_cast<uint32_t>((now - startedMs) / 1000);
            beacon = beaconJson(cfg_.name, host_, port_, &st);
        }
        if (udp_ != kNoSocket && now - lastBeacon >= 1000) {
            udpSendTo(udp_, "255.255.255.255", cfg_.discoveryPort, beacon);
            lastBeacon = now;
        }
        if (!waitReadable({listener_, udp_}, 100, ready)) continue;
        if (ready[1]) {
            std::string data, from;
            uint16_t fromPort = 0;
            if (udpRecvFrom(udp_, data, from, fromPort) && messageType(data) == "smarttoy.probe")
                udpSendTo(udp_, from, fromPort, beacon);
        }
        if (ready[0]) {
            std::string peer;
            SocketHandle s = tcpAccept(listener_, peer);
            if (s == kNoSocket) continue;
            std::string err;
            std::vector<uint8_t> leftover;
            if (!ws::serverHandshake(s, kDevicePath, 3000, err, leftover)) {
                closeSocket(s);
                continue;
            }
            auto conn = std::make_unique<Connection>(s, false, std::move(leftover), peer);
            std::lock_guard<std::mutex> lock(pendingMu_);
            pending_.push_back({std::move(conn), steadyMs()});
        }
    }
}

void DeviceServer::setStatus(const SimStatus& status) {
    std::lock_guard<std::mutex> lock(statusMu_);
    status_ = status;
}

void DeviceServer::refuse(Connection& c, const char* code, const std::string& message) {
    c.sendText(Json().str("type", "error").str("code", code).str("message", message).done());
    c.close();
}

void DeviceServer::dropCurrent(const std::string& why) {
    if (!current_) return;
    current_->close();
    current_.reset();
    stats_.connected = false;
    {
        std::lock_guard<std::mutex> lock(statusMu_);
        linkedDevice_.clear();
    }
    events_.push_back({DeviceEvent::Kind::Disconnected, "", why, {}, {}});
}

void DeviceServer::housekeeping(uint64_t now) {
    // New connections: wait for their hello.
    std::vector<Pending> pending;
    {
        std::lock_guard<std::mutex> lock(pendingMu_);
        pending.swap(pending_);
    }
    std::vector<Pending> keep;
    for (auto& p : pending) {
        ws::Message m;
        bool decided = false;
        while (!decided && p.conn->poll(m)) {
            if (m.op != ws::Opcode::Text) continue;
            DeviceHello hello;
            std::string err;
            decided = true;
            if (!parseHello(m.text(), hello, err)) {
                refuse(*p.conn, "bad_hello", err);
            } else if (hello.proto != kProtocolVersion) {
                refuse(*p.conn, "upgrade_required",
                       "this toy-sim speaks protocol " + std::to_string(kProtocolVersion));
            } else if (!cfg_.token.empty() && hello.token != cfg_.token) {
                refuse(*p.conn, "bad_token", "wrong pairing token");
            } else if (hello.rate != static_cast<int>(kSampleRate)) {
                refuse(*p.conn, "bad_hello", "audio rate must be 16000");
            } else if (current_ && current_->open() && now - lastHeardMs_ < 3000 &&
                       current_->peer() != p.conn->peer()) {
                refuse(*p.conn, "busy", "another device is connected");
            } else {
                // A device that reconnects (reboot, Wi-Fi drop) replaces its old link.
                if (current_) dropCurrent("replaced by a new connection");
                current_ = std::move(p.conn);
                ++session_;
                stats_ = LinkStats{};
                stats_.connections = session_;
                stats_.connected = true;
                stats_.peer = current_->peer();
                stats_.hello = hello;
                stats_.connectedAtMs = now;
                {
                    std::lock_guard<std::mutex> lock(statusMu_);
                    linkedDevice_ = hello.device;
                }
                lastHeardMs_ = now;
                lastPingMs_ = now;
                current_->sendText(Json()
                                       .str("type", "welcome")
                                       .integer("proto", kProtocolVersion)
                                       .str("session", std::to_string(session_))
                                       .str("name", cfg_.name)
                                       .integer("rate", kSampleRate)
                                       .integer("frame_ms", 20)
                                       .done());
                DeviceEvent ev;
                ev.kind = DeviceEvent::Kind::Connected;
                ev.text = hello.device + " " + hello.fw + " from " + stats_.peer;
                events_.push_back(std::move(ev));
            }
        }
        if (!decided && p.conn->open() && now - p.sinceMs < 5000) keep.push_back(std::move(p));
    }
    if (!keep.empty()) {
        std::lock_guard<std::mutex> lock(pendingMu_);
        for (auto& k : keep) pending_.push_back(std::move(k));
    }

    if (!current_) return;
    if (!current_->open()) {
        dropCurrent("device closed the link");
        return;
    }
    if (now - lastHeardMs_ > cfg_.silenceTimeoutMs) {
        dropCurrent("no word from the device for " + std::to_string(cfg_.silenceTimeoutMs / 1000) + " s");
        return;
    }
    if (now - lastPingMs_ >= cfg_.pingIntervalMs) {
        lastPingMs_ = now;
        current_->sendText(Json().str("type", "ping").integer("t", static_cast<long long>(now)).done());
    }
}

bool DeviceServer::poll(DeviceEvent& out) {
    const uint64_t now = steadyMs();
    if (events_.empty()) housekeeping(now);
    while (events_.empty() && current_) {
        ws::Message m;
        if (!current_->poll(m)) break;
        lastHeardMs_ = now;
        stats_.bytesIn = current_->bytesIn();
        if (m.op == ws::Opcode::Binary) {
            DeviceEvent ev;
            ev.kind = DeviceEvent::Kind::Audio;
            if (!decodeAudio(m.data.data(), m.data.size(), ev.audio)) continue;
            ++stats_.framesIn;
            out = std::move(ev);
            return true;
        }
        DeviceEvent ev;
        ev.kind = DeviceEvent::Kind::Message;
        ev.text = m.text();
        if (!brain::json::parse(ev.text, ev.json) || !ev.json.isObject()) continue;
        ev.type = ev.json.getString("type");
        if (ev.type == "pong") {
            const double t = ev.json["t"].num();
            if (t > 0 && now >= static_cast<uint64_t>(t)) stats_.rttMs = static_cast<int>(now - static_cast<uint64_t>(t));
            continue;
        }
        out = std::move(ev);
        return true;
    }
    if (events_.empty()) return false;
    out = std::move(events_.front());
    events_.erase(events_.begin());
    return true;
}

bool DeviceServer::sendText(const std::string& json) {
    if (!current_ || !current_->sendText(json)) return false;
    stats_.bytesOut = current_->bytesOut();
    return true;
}

bool DeviceServer::sendAudio(const AudioFrame& frame) {
    if (!current_ || !current_->sendBinary(encodeAudio(frame))) return false;
    ++stats_.framesOut;
    stats_.bytesOut = current_->bytesOut();
    return true;
}

LinkStats DeviceServer::stats() const { return stats_; }

}  // namespace toy::link
