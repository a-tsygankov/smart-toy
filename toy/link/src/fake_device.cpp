#include "toy/link/fake_device.hpp"

#include <chrono>
#include <thread>

#include "toy/link/device_server.hpp"  // steadyMs

namespace toy::link {

bool discover(Discovered& out, int timeoutMs, uint16_t discoveryPort, const std::string& probeHost) {
    std::string err;
    // An ephemeral port: the probe answer comes back to it. (Binding the
    // discovery port to hear beacons would clash with a toy-sim on this PC.)
    SocketHandle s = udpOpen(0, err);
    if (s == kNoSocket) return false;
    const std::string probe = probeJson();
    const uint64_t end = steadyMs() + static_cast<uint64_t>(timeoutMs);
    uint64_t lastProbe = 0;
    std::vector<bool> ready;
    bool found = false;
    while (!found && steadyMs() < end) {
        if (steadyMs() - lastProbe >= 500) {
            udpSendTo(s, "255.255.255.255", discoveryPort, probe);
            if (!probeHost.empty()) udpSendTo(s, probeHost, discoveryPort, probe);
            lastProbe = steadyMs();
        }
        if (!waitReadable({s}, 100, ready)) continue;
        std::string data, from;
        uint16_t fromPort = 0;
        if (!udpRecvFrom(s, data, from, fromPort)) continue;
        brain::json::Value v;
        if (!brain::json::parse(data, v) || v.getString("type") != "smarttoy.sim") continue;
        out.name = v.getString("name");
        // The address the beacon came from is the one that reaches us.
        out.host = from;
        out.port = static_cast<uint16_t>(v["port"].num());
        out.path = v.getString("path", kDevicePath);
        found = out.port != 0;
    }
    closeSocket(s);
    return found;
}

bool FakeDevice::connect(const std::string& host, uint16_t port, const DeviceHello& hello, std::string& error,
                         int timeoutMs) {
    close();
    SocketHandle s = tcpConnect(host, port, timeoutMs, error);
    if (s == kNoSocket) return false;
    std::vector<uint8_t> leftover;
    if (!ws::clientHandshake(s, host + ":" + std::to_string(port), kDevicePath, timeoutMs, error, leftover)) {
        closeSocket(s);
        return false;
    }
    conn_ = std::make_unique<Connection>(s, true, std::move(leftover), host);
    Json h;
    h.str("type", "hello")
        .integer("proto", hello.proto ? hello.proto : kProtocolVersion)
        .str("role", hello.role)
        .str("device", hello.device.empty() ? "fake-device" : hello.device)
        .str("fw", hello.fw.empty() ? "0.1.0" : hello.fw)
        .raw("display", Json().integer("w", hello.width).integer("h", hello.height).str("shape", hello.shape).done())
        .raw("audio", Json()
                          .integer("rate", hello.rate)
                          .str("format", "pcm16le")
                          .integer("frame_ms", 20)
                          .boolean("full_duplex", hello.fullDuplex)
                          .done())
        .raw("caps", quoteList(hello.caps));
    if (!hello.token.empty()) h.str("token", hello.token);
    conn_->sendText(h.done());

    const uint64_t end = steadyMs() + static_cast<uint64_t>(timeoutMs);
    while (steadyMs() < end) {
        ws::Message m;
        if (!conn_->poll(m)) {
            if (!conn_->open()) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        if (m.op != ws::Opcode::Text) continue;
        brain::json::Value v;
        if (!brain::json::parse(m.text(), v)) continue;
        const std::string type = v.getString("type");
        if (type == "welcome") {
            welcome_ = v;
            return true;
        }
        if (type == "error") {
            error = v.getString("code") + ": " + v.getString("message");
            conn_.reset();
            return false;
        }
    }
    error = "no welcome from " + host;
    conn_.reset();
    return false;
}

void FakeDevice::close() {
    if (conn_) conn_->close();
    conn_.reset();
    micOn_ = false;
}

bool FakeDevice::poll(Received& out) {
    if (!conn_) return false;
    ws::Message m;
    while (conn_->poll(m)) {
        if (m.op == ws::Opcode::Binary) {
            out = Received{};
            out.kind = Received::Kind::Audio;
            if (!decodeAudio(m.data.data(), m.data.size(), out.audio)) continue;
            return true;
        }
        out = Received{};
        out.text = m.text();
        if (!brain::json::parse(out.text, out.json)) continue;
        out.type = out.json.getString("type");
        if (out.type == "ping") {
            conn_->sendText(Json().str("type", "pong").integer("t", static_cast<long long>(out.json["t"].num())).done());
            continue;
        }
        if (out.type == "mic") micOn_ = out.json["on"].isBool() && out.json["on"].boolean();
        return true;
    }
    if (!conn_->open()) {
        out = Received{};
        out.kind = Received::Kind::Closed;
        conn_.reset();
        return true;
    }
    return false;
}

bool FakeDevice::sendText(const std::string& json) { return conn_ && conn_->sendText(json); }

bool FakeDevice::sendInput(const std::string& kind) {
    return sendText(Json().str("type", "input").str("kind", kind).done());
}

bool FakeDevice::sendStatus(int batteryPercent, bool charging, double tempC, int rssi) {
    return sendText(Json()
                        .str("type", "status")
                        .integer("battery", batteryPercent)
                        .boolean("charging", charging)
                        .num("temp_c", tempC)
                        .integer("rssi", rssi)
                        .done());
}

bool FakeDevice::sendSpeakerStatus(int queuedMs, uint64_t playedFrames, int underruns) {
    return sendText(Json()
                        .str("type", "speaker_status")
                        .integer("queued_ms", queuedMs)
                        .integer("played_frames", static_cast<long long>(playedFrames))
                        .integer("underruns", underruns)
                        .done());
}

bool FakeDevice::sendMic(const int16_t* pcm, size_t n, uint8_t flags) {
    if (!conn_) return false;
    AudioFrame f;
    f.flags = flags;
    f.seq = seq_++;
    f.pcm.assign(pcm, pcm + n);
    return conn_->sendBinary(encodeAudio(f));
}

}  // namespace toy::link
