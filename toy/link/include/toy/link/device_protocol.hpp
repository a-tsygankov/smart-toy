// The front-device link: a toy front end (the ESP32 round-display "minion
// eye") streams its microphone to toy-sim on a laptop, and toy-sim sends back
// speech audio, eye state, scenes and servo moves. The toy core, brain, STT
// and TTS all stay on the laptop.
//
// Wire format: front link v1, docs/protocols/front-link-v1.md (ADR 0005).
//  - The laptop is the server: WebSocket ws://<laptop>:8765/v1/device.
//  - Discovery: UDP port 47800. The laptop broadcasts a beacon every 1 s and
//    answers a probe ({"type":"smarttoy.probe"}) with the same beacon.
//  - Text frames: JSON objects with a "type". Binary frames: a 4-byte header
//    [kind u8, flags u8, seq u16 LE] then the payload. kind 1 = PCM16LE mono
//    16 kHz, 20 ms per frame (640 bytes); kind 2 is reserved for Opus.
//    flags bit0 = first frame of a stream, bit1 = last frame.
//  - Device -> laptop: hello, input, status, speaker_status, pong; binary mic
//    audio while the laptop has said mic {on:true} (the device may start at
//    squeeze_down as pre-roll).
//  - Laptop -> device: welcome, error, mic, speaker, eye, scene, caption,
//    motor, sysinfo, ping; binary speaker audio paced about 300 ms ahead.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace toy::link {

constexpr int kProtocolVersion = 1;
constexpr uint16_t kDefaultPort = 8765;
constexpr uint16_t kDiscoveryPort = 47800;
constexpr const char* kDevicePath = "/v1/device";

constexpr uint8_t kAudioPcm16 = 1;
constexpr uint8_t kAudioOpus = 2;  // reserved
constexpr uint8_t kFlagFirst = 0x01;
constexpr uint8_t kFlagLast = 0x02;
constexpr uint32_t kSampleRate = 16000;
constexpr size_t kFrameSamples = kSampleRate / 50;  // 20 ms

struct AudioFrame {
    uint8_t kind = kAudioPcm16;
    uint8_t flags = 0;
    uint16_t seq = 0;
    std::vector<int16_t> pcm;
};

std::vector<uint8_t> encodeAudio(const AudioFrame& f);
bool decodeAudio(const uint8_t* data, size_t len, AudioFrame& out);

// Builds one flat-ish JSON object: Json().str("type","eye").num("x",1).done().
class Json {
public:
    Json& str(const char* key, const std::string& v);
    Json& num(const char* key, double v);
    Json& integer(const char* key, long long v);
    Json& boolean(const char* key, bool v);
    Json& raw(const char* key, const std::string& json);  // an already-encoded value
    std::string done() const { return body_ + "}"; }

private:
    void key(const char* k);
    std::string body_ = "{";
};

std::string quote(const std::string& s);
std::string quoteList(const std::vector<std::string>& items);  // ["a","b"]

// What the device said about itself in hello.
struct DeviceHello {
    int proto = 0;
    std::string device;  // "minion-eye"
    std::string fw;
    std::string role = "front";
    std::string token;
    int width = 240, height = 240;
    std::string shape = "round";
    int rate = 16000;
    bool fullDuplex = false;
    std::vector<std::string> caps;
    bool has(const std::string& cap) const;
};

// Parses a hello message (text already known to be JSON).
bool parseHello(const std::string& text, DeviceHello& out, std::string& error);
// The "type" of a JSON message, or "" if it is not JSON.
std::string messageType(const std::string& text);

// What a simulator tells devices about itself in its beacon, so a device can
// list the simulators on the network and let a person pick one (spec §3).
struct SimStatus {
    std::string os;       // "windows", "macos", "linux"
    std::string state;    // the toy's mode: "idle", "listening", "speaking", ...
    std::string device;   // the device linked now ("" if none)
    std::string toy;      // the toy's own name, if it has one yet
    std::string lang;     // "ru", "en"
    uint32_t uptimeS = 0;
};
// This build's operating system, for SimStatus::os.
const char* hostOs();

// Discovery beacon and probe. With a status, the beacon also carries os,
// state, busy (a device is linked), device, toy, lang and uptime_s.
std::string beaconJson(const std::string& name, const std::string& host, uint16_t port,
                       const SimStatus* status = nullptr);
std::string probeJson();

}  // namespace toy::link
