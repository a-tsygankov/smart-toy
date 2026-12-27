#include "sim_board.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

namespace toy::sim {

uint64_t SimClock::nowMs() {
    if (virtual_) return virtualNow_;
    auto d = std::chrono::steady_clock::now() - start_;
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(d).count());
}

// ---------------------------------------------------------------- storage
std::filesystem::path SimStorage::pathFor(const std::string& key) const {
    std::string safe;
    for (char ch : key) safe += (std::isalnum(static_cast<unsigned char>(ch)) || ch == '.' || ch == '-' || ch == '_') ? ch : '_';
    return dir_ / (safe + ".bin");
}

bool SimStorage::put(const std::string& key, const std::vector<uint8_t>& value) {
    if (dir_.empty()) {
        mem_[key] = value;
        return true;
    }
    std::error_code ec;
    std::filesystem::create_directories(dir_, ec);
    const auto final = pathFor(key);
    auto tmp = final;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(reinterpret_cast<const char*>(value.data()), static_cast<std::streamsize>(value.size()));
        if (!f) return false;
    }
    std::filesystem::rename(tmp, final, ec);  // replaces atomically
    return !ec;
}

bool SimStorage::get(const std::string& key, std::vector<uint8_t>& out) {
    if (dir_.empty()) {
        auto it = mem_.find(key);
        if (it == mem_.end()) return false;
        out = it->second;
        return true;
    }
    std::ifstream f(pathFor(key), std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

bool SimStorage::remove(const std::string& key) {
    if (dir_.empty()) return mem_.erase(key) > 0;
    std::error_code ec;
    return std::filesystem::remove(pathFor(key), ec);
}

// -------------------------------------------------------------------- mic
bool SimMic::start() {
    buf_.clear();
    started_ = true;
    ++startCount_;
    return true;
}

void SimMic::stop() {
    started_ = false;
    buf_.clear();
}

size_t SimMic::read(int16_t* out, size_t maxSamples) {
    const size_t n = std::min(maxSamples, buf_.size());
    std::copy_n(buf_.begin(), n, out);
    buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(n));
    return n;
}

void SimMic::feed(const int16_t* samples, size_t n) {
    if (!started_) return;
    buf_.insert(buf_.end(), samples, samples + n);
    // A real I2S DMA ring overwrites old data; keep at most 2 s.
    const size_t cap = fmt_.sampleRate * 2;
    if (buf_.size() > cap) buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(buf_.size() - cap));
}

// ---------------------------------------------------------------- speaker
bool SimSpeaker::start() {
    started_ = true;
    return true;
}

void SimSpeaker::stop() {
    started_ = false;
    buf_.clear();
    devicePending_ = 0;
    ++stopCount_;
}

size_t SimSpeaker::write(const int16_t* samples, size_t count) {
    if (!started_) return 0;
    const size_t n = std::min(count, cap_ - std::min(cap_, buf_.size()));
    buf_.insert(buf_.end(), samples, samples + n);
    return n;
}

size_t SimSpeaker::drain(int16_t* out, size_t n, bool applyVolume) {
    n = std::min(n, buf_.size());
    const int32_t vol = applyVolume ? volume_ : 100;
    for (size_t i = 0; i < n; ++i) out[i] = static_cast<int16_t>(static_cast<int32_t>(buf_[i]) * vol / 100);
    buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(n));
    played_ += n;
    return n;
}

// ------------------------------------------------------------------- eyes
bool SimEyes::present(const uint16_t* rgb565, size_t pixelCount) {
    if (pixelCount != static_cast<size_t>(info_.width) * info_.height) return false;
    frame_.assign(rgb565, rgb565 + pixelCount);
    frameW_ = info_.width;
    frameH_ = info_.height;
    ++frames_;
    return true;
}

// ----------------------------------------------------------------- inputs
bool SimInputs::poll(hal::InputEvent& ev) {
    if (q_.empty()) return false;
    ev = q_.front();
    q_.pop_front();
    return true;
}

void SimMotor::setPosition(float degrees) {
    deg_ = std::clamp(degrees, 0.0f, 180.0f);
    enabled_ = true;
}

hal::CaptureResult SimCamera::captureJpeg(std::vector<uint8_t>& out) {
    if (shutterClosed_) return hal::CaptureResult::ShutterClosed;
    if (jpeg_.empty()) return hal::CaptureResult::NotAvailable;
    out = jpeg_;
    return hal::CaptureResult::Ok;
}

// ------------------------------------------------------------------ board
SimBoard::SimBoard(const SimConfig& cfg)
    : clock(cfg.virtualTime),
      storage(cfg.storageDir),
      mic(cfg.sampleRate),
      speaker(cfg.sampleRate, cfg.sampleRate / 2),
      eyes(cfg.display),
      board_{clock, storage, transport, mic, speaker, eyes, inputs, motor, camera, power} {}

void SimBoard::press(hal::InputKind kind) {
    switch (kind) {
        case hal::InputKind::MuteOn: muteSwitch = true; break;
        case hal::InputKind::MuteOff: muteSwitch = false; break;
        case hal::InputKind::ShutterClosed: shutterSwitch = true; camera.setShutterClosed(true); break;
        case hal::InputKind::ShutterOpen: shutterSwitch = false; camera.setShutterClosed(false); break;
        default: break;
    }
    inputs.push(kind, clock.nowMs());
}

}  // namespace toy::sim
