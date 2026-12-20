// The laptop end of the front-device link: listens for one device, answers
// discovery, checks hello and keeps the link alive with pings. Everything the
// caller sees happens in poll(), on the caller's thread.
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "toy/brain/json.hpp"
#include "toy/link/connection.hpp"
#include "toy/link/device_protocol.hpp"

namespace toy::link {

struct DeviceServerConfig {
    uint16_t port = kDefaultPort;          // 0: any free port (tests)
    uint16_t discoveryPort = kDiscoveryPort;
    bool discovery = true;                 // UDP beacon + probe answers
    bool loopbackOnly = false;             // tests
    std::string name;                      // shown by devices; default: host name
    std::string token;                     // if set, hello must carry it
    uint32_t pingIntervalMs = 2000;
    uint32_t silenceTimeoutMs = 10000;     // drop a device not heard from for this long (no pong);
                                           // 10 s rides out a few lost pongs on weak Wi-Fi
};

struct DeviceEvent {
    enum class Kind { Connected, Disconnected, Message, Audio, Log };
    Kind kind = Kind::Log;
    std::string type;          // Message: the JSON "type"
    std::string text;          // Message: the JSON; Log/Disconnected: why
    brain::json::Value json;   // Message: parsed
    AudioFrame audio;          // Audio
};

struct LinkStats {
    bool connected = false;
    std::string peer;            // device IP
    DeviceHello hello;
    uint64_t connectedAtMs = 0;  // steady clock
    int rttMs = -1;
    uint64_t bytesIn = 0, bytesOut = 0;
    uint64_t framesIn = 0, framesOut = 0;
    uint32_t connections = 0;    // since start
};

class DeviceServer {
public:
    DeviceServer();
    ~DeviceServer();

    bool start(const DeviceServerConfig& cfg, std::string& error);
    void stop();
    uint16_t port() const { return port_; }
    const std::string& name() const { return cfg_.name; }
    // "ws://192.168.1.20:8765/v1/device"
    std::string url() const;

    // Handles hellos, pings and timeouts and returns the next event.
    bool poll(DeviceEvent& out);
    bool connected() const { return current_ != nullptr; }
    bool sendText(const std::string& json);
    bool sendAudio(const AudioFrame& frame);
    LinkStats stats() const;
    // What the beacon says about this simulator; the server fills in device
    // (who is linked) itself. Thread-safe; the next beacon carries it.
    void setStatus(const SimStatus& status);

private:
    struct Pending {
        std::unique_ptr<Connection> conn;
        uint64_t sinceMs;
    };
    void acceptLoop();
    void housekeeping(uint64_t now);
    void dropCurrent(const std::string& why);
    void refuse(Connection& c, const char* code, const std::string& message);

    DeviceServerConfig cfg_;
    uint16_t port_ = 0;
    std::string host_;
    SocketHandle listener_ = kNoSocket;
    SocketHandle udp_ = kNoSocket;
    std::atomic<bool> running_{false};
    std::thread thread_;
    std::mutex pendingMu_;
    std::vector<Pending> pending_;
    std::vector<DeviceEvent> events_;  // produced in housekeeping, returned by poll
    std::unique_ptr<Connection> current_;
    LinkStats stats_;
    uint64_t lastHeardMs_ = 0;
    uint64_t lastPingMs_ = 0;
    uint32_t session_ = 0;
    std::mutex statusMu_;
    SimStatus status_;
    std::string linkedDevice_;  // guarded by statusMu_
};

uint64_t steadyMs();

}  // namespace toy::link
