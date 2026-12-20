// A stand-in for the ESP32 front device, for tests and for trying toy-sim's
// device mode without hardware. It speaks the same wire protocol.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "toy/brain/json.hpp"
#include "toy/link/connection.hpp"
#include "toy/link/device_protocol.hpp"

namespace toy::link {

struct Discovered {
    std::string name;
    std::string host;
    uint16_t port = 0;
    std::string path;
};

// Sends a probe (broadcast and to probeHost, if given) and listens for
// beacons on discoveryPort for up to timeoutMs.
bool discover(Discovered& out, int timeoutMs, uint16_t discoveryPort = kDiscoveryPort,
              const std::string& probeHost = "");

class FakeDevice {
public:
    struct Received {
        enum class Kind { Message, Audio, Closed } kind = Kind::Message;
        std::string type;
        std::string text;
        brain::json::Value json;
        AudioFrame audio;
    };

    // Connects, sends hello and waits for welcome (or error).
    bool connect(const std::string& host, uint16_t port, const DeviceHello& hello, std::string& error,
                 int timeoutMs = 3000);
    void close();
    bool open() const { return conn_ && conn_->open(); }

    // Next message from the laptop. Pings are answered here.
    bool poll(Received& out);

    bool sendInput(const std::string& kind);
    bool sendStatus(int batteryPercent, bool charging, double tempC, int rssi);
    bool sendSpeakerStatus(int queuedMs, uint64_t playedFrames, int underruns);
    bool sendMic(const int16_t* pcm, size_t n, uint8_t flags = 0);  // one frame
    bool sendText(const std::string& json);

    const brain::json::Value& welcome() const { return welcome_; }
    bool micOn() const { return micOn_; }

private:
    std::unique_ptr<Connection> conn_;
    brain::json::Value welcome_;
    bool micOn_ = false;
    uint16_t seq_ = 0;
};

}  // namespace toy::link
