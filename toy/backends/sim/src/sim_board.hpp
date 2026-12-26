// The simulator's HAL backend. Plain C++ with no SDL, so the same board runs
// behind the SDL window, in headless mode and in unit tests. A front end feeds
// it (mic samples, input events, power changes) and drains it (speaker
// samples, framebuffer).
#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <deque>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "toy/hal/hal.hpp"

namespace toy::sim {

class SimClock : public hal::Clock {
public:
    explicit SimClock(bool virtualTime) : virtual_(virtualTime), start_(std::chrono::steady_clock::now()) {}
    uint64_t nowMs() override;
    void advance(uint64_t ms) { virtualNow_ += ms; }
    bool isVirtual() const { return virtual_; }

private:
    bool virtual_;
    uint64_t virtualNow_ = 0;
    std::chrono::steady_clock::time_point start_;
};

// Blobs as files in a directory (atomic via write-then-rename), or in memory
// when the directory is empty.
class SimStorage : public hal::Storage {
public:
    explicit SimStorage(std::filesystem::path dir) : dir_(std::move(dir)) {}
    bool put(const std::string& key, const std::vector<uint8_t>& value) override;
    bool get(const std::string& key, std::vector<uint8_t>& out) override;
    bool remove(const std::string& key) override;

private:
    std::filesystem::path pathFor(const std::string& key) const;
    std::filesystem::path dir_;
    std::map<std::string, std::vector<uint8_t>> mem_;
};

// No brain yet: always offline. The P01 WebSocket transport replaces this.
class SimTransport : public hal::Transport {
public:
    hal::LinkState state() override { return hal::LinkState::Disconnected; }
    bool sendText(const std::string&) override { return false; }
    bool sendBinary(const uint8_t*, size_t) override { return false; }
    bool receive(std::string&, std::vector<uint8_t>&, bool&) override { return false; }
};

class SimMic : public hal::Mic {
public:
    explicit SimMic(uint32_t rate) { fmt_.sampleRate = rate; }
    hal::AudioFormat format() override { return fmt_; }
    bool start() override;
    void stop() override;
    size_t read(int16_t* out, size_t maxSamples) override;

    // Front end side.
    bool started() const { return started_; }
    uint64_t startCount() const { return startCount_; }
    void feed(const int16_t* samples, size_t n);

private:
    hal::AudioFormat fmt_;
    bool started_ = false;
    uint64_t startCount_ = 0;
    std::deque<int16_t> buf_;
};

class SimSpeaker : public hal::Speaker {
public:
    // capacity models the amplifier's DMA buffer.
    SimSpeaker(uint32_t rate, size_t capacitySamples) : cap_(capacitySamples) { fmt_.sampleRate = rate; }
    hal::AudioFormat format() override { return fmt_; }
    bool start() override;
    void stop() override;
    size_t write(const int16_t* samples, size_t count) override;
    size_t pending() override { return buf_.size() + devicePending_; }
    void setVolume(uint8_t percent) override { volume_ = percent > 100 ? 100 : percent; }

    // Front end side.
    bool started() const { return started_; }
    uint8_t volume() const { return volume_; }
    // Bumped by every stop(); the front end flushes its device when it changes.
    uint64_t stopCount() const { return stopCount_; }
    // Removes up to n samples, volume applied. applyVolume false gives the
    // samples as written, for a linked board, which sets its own codec to
    // volume() (scaling here too would apply it twice).
    size_t drain(int16_t* out, size_t n, bool applyVolume = true);
    // Samples written by the core and not drained yet.
    size_t queued() const { return buf_.size(); }
    void setDevicePending(size_t samples) { devicePending_ = samples; }
    uint64_t samplesPlayed() const { return played_; }

private:
    hal::AudioFormat fmt_;
    size_t cap_;
    bool started_ = false;
    uint8_t volume_ = 70;
    uint64_t stopCount_ = 0;
    uint64_t played_ = 0;
    size_t devicePending_ = 0;
    std::deque<int16_t> buf_;
};

class SimEyes : public hal::Eyes {
public:
    explicit SimEyes(hal::DisplayInfo info) : info_(info) {}
    hal::DisplayInfo info() override { return info_; }
    bool present(const uint16_t* rgb565, size_t pixelCount) override;
    void setBrightness(uint8_t percent) override { brightness_ = percent > 100 ? 100 : percent; }

    void setInfo(hal::DisplayInfo info) { info_ = info; }
    const std::vector<uint16_t>& frame() const { return frame_; }
    uint16_t frameWidth() const { return frameW_; }
    uint16_t frameHeight() const { return frameH_; }
    uint8_t brightness() const { return brightness_; }
    uint64_t frames() const { return frames_; }

private:
    hal::DisplayInfo info_;
    std::vector<uint16_t> frame_;
    uint16_t frameW_ = 0, frameH_ = 0;
    uint8_t brightness_ = 100;
    uint64_t frames_ = 0;
};

class SimInputs : public hal::Inputs {
public:
    bool poll(hal::InputEvent& ev) override;
    void push(hal::InputKind kind, uint64_t atMs) { q_.push_back({kind, atMs}); }

private:
    std::deque<hal::InputEvent> q_;
};

class SimMotor : public hal::Motor {
public:
    void setPosition(float degrees) override;
    void disable() override { enabled_ = false; }
    float degrees() const { return deg_; }
    bool enabled() const { return enabled_; }

private:
    float deg_ = 90.0f;
    bool enabled_ = false;
};

class SimCamera : public hal::Camera {
public:
    hal::CaptureResult captureJpeg(std::vector<uint8_t>& out) override;
    void setShutterClosed(bool closed) { shutterClosed_ = closed; }
    void setImage(std::vector<uint8_t> jpeg) { jpeg_ = std::move(jpeg); }

private:
    bool shutterClosed_ = false;
    std::vector<uint8_t> jpeg_;
};

class SimPower : public hal::Power {
public:
    hal::PowerStatus status() override { return s_; }
    hal::PowerStatus& state() { return s_; }

private:
    hal::PowerStatus s_;
};

struct SimConfig {
    hal::DisplayInfo display;
    uint32_t sampleRate = 16000;
    bool virtualTime = false;
    std::filesystem::path storageDir;  // empty: in memory
};

// Owns every simulated device and the hal::Board that points at them.
class SimBoard {
public:
    explicit SimBoard(const SimConfig& cfg);
    hal::Board& board() { return board_; }

    // Front end helpers that keep physical state consistent.
    void press(hal::InputKind kind);

    SimClock clock;
    SimStorage storage;
    SimTransport transport;
    SimMic mic;
    SimSpeaker speaker;
    SimEyes eyes;
    SimInputs inputs;
    SimMotor motor;
    SimCamera camera;
    SimPower power;
    bool muteSwitch = false;
    bool shutterSwitch = false;
    // Simulated speech recognition: what the child "says" in the next turn
    // (typed in the window or a script's `child` line).
    std::deque<std::string> childSays;

private:
    hal::Board board_;
};

}  // namespace toy::sim
