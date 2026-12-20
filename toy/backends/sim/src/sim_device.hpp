// toy-sim's device mode: an ESP32 front end (round display, mic, speaker,
// touch, servo) connects over Wi-Fi and becomes the toy's face, ears and
// voice, while the core, the brain, speech recognition and the voice keep
// running here. Front link v1: docs/protocols/front-link-v1.md.
//
// The pump sits between the network and the simulated board, so the core and
// the brain do not know whether the toy is the window or a real device:
//   device mic frames   -> SimMic          (-> core turn -> STT)
//   device inputs       -> SimInputs       (squeeze, stop, mute)
//   device status       -> SimPower        (battery, charging, temperature)
//   SimSpeaker samples  -> device speaker  (paced ~300 ms ahead)
//   core status         -> eye / scene / caption messages (on change)
//   SimMotor            -> motor messages
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "sim_board.hpp"
#include "toy/core/toy_core.hpp"
#include "toy/link/device_server.hpp"

namespace toy::sim {

struct DevicePumpConfig {
    link::DeviceServerConfig server;
    std::string style = "eye";  // eye style asked of the device
    bool followDisplay = true;     // resize the simulated panel to the device's
    uint32_t leadMs = 300;         // speaker audio sent ahead of real time
    // The voice still streams to the device (same pacing, buffering and
    // latency), and the PC plays each sample when the device plays it: for a
    // device without a speaker of its own.
    bool laptopSpeaker = false;
    std::vector<std::string> sysinfo;  // lines shown on the device when it connects
};

class DevicePump {
public:
    using Log = std::function<void(const std::string&)>;
    DevicePump(SimBoard& sim, core::ToyCore& core, Log log);

    bool start(const DevicePumpConfig& cfg, std::string& error);
    // Call every loop iteration, after core.tick(). Uses the steady clock.
    void tick();

    // True while a device is attached: the front end must not drain the
    // speaker or feed the PC microphone then.
    bool active() const { return server_.connected(); }
    // True when the PC plays the toy's voice even while a device is attached.
    bool laptopSpeaker() const { return cfg_.laptopSpeaker; }
    // --laptop-speaker: the samples the device has played by now and the PC
    // has not yet taken (the device's playout clock, from its speaker_status).
    size_t takeLaptopAudio(int16_t* out, size_t max);
    uint64_t laptopSamples() const { return laptopTaken_; }
    link::LinkStats stats() const { return server_.stats(); }
    std::string url() const { return server_.url(); }
    uint16_t port() const { return server_.port(); }
    const std::string& token() const { return cfg_.server.token; }
    // One line for the window and --status: "device: front-3a9f 192.168.1.30 rtt 14 ms".
    std::string summary() const;
    int rssi() const { return rssi_; }
    uint64_t micSamples() const { return micSamples_; }
    uint64_t speakerSamples() const { return speakerSent_; }
    // Shows text on the device for ms (0: until the next eye/scene).
    void showSysinfo(const std::string& title, const std::vector<std::string>& lines, uint32_t ms);

private:
    void onConnected();
    void onDisconnected(const std::string& why);
    void onMessage(const link::DeviceEvent& ev);
    void onAudio(const link::AudioFrame& f);
    void pumpMic();
    void pumpSpeaker(uint64_t now);
    void pumpFace(uint64_t now);
    void endStream(bool flush);
    size_t devicePending(uint64_t now) const;

    SimBoard& sim_;
    core::ToyCore& core_;
    Log log_;
    DevicePumpConfig cfg_;
    link::DeviceServer server_;
    hal::DisplayInfo laptopDisplay_{};

    // Mic
    bool micOn_ = false;
    bool expectFirst_ = false;
    uint16_t nextSeqIn_ = 0;
    uint64_t micSamples_ = 0;
    bool squeezed_ = false;

    // Speaker
    uint64_t lastStopCount_ = 0;
    bool streaming_ = false;       // frames are going out
    bool draining_ = false;        // last frame sent, the device is still playing
    uint64_t streamStartMs_ = 0;
    uint64_t streamSent_ = 0;      // samples sent in this stream
    uint64_t speakerSent_ = 0;     // all samples sent
    uint64_t emptySinceMs_ = 0;
    uint16_t seqOut_ = 0;
    bool reportValid_ = false;     // speaker_status seen in this stream
    uint64_t reportPlayed_ = 0;    // samples the device said it played
    uint64_t reportAtMs_ = 0;
    uint64_t reportQueued_ = 0;    // samples the device said it still holds
    uint64_t reportSentAt_ = 0;    // streamSent_ when the report arrived
    // --laptop-speaker: a copy of what was sent, released as the device plays it.
    std::deque<int16_t> echo_;
    uint64_t echoGiven_ = 0;       // speakerSent_ index of echo_.front()
    uint64_t laptopTaken_ = 0;
    uint8_t lastVolume_ = 255;

    // Face
    std::string lastEye_, lastScene_, lastCaption_;
    uint64_t lastEyeMs_ = 0;
    float lastMotorDeg_ = -1000.0f;
    bool lastMotorOn_ = false;
    uint64_t lastMotorMs_ = 0;

    int rssi_ = 0;
};

}  // namespace toy::sim
