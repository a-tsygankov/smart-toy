#include "toy/front/playout.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace toy::front {

Playout::Playout(uint32_t sampleRate, uint32_t prebufferMs, uint32_t capacityMs)
    : rate_(sampleRate),
      prebuffer_(static_cast<size_t>(sampleRate) * prebufferMs / 1000),
      ring_(static_cast<size_t>(sampleRate) * capacityMs / 1000) {}

void Playout::start() {
    std::lock_guard<std::mutex> lock(mu_);
    head_ = count_ = 0;
    active_ = true;
    playing_ = false;
    lastSeen_ = false;
    pulledSamples_ = 0;
    underruns_ = 0;
    dropped_ = 0;
}

void Playout::flush() {
    std::lock_guard<std::mutex> lock(mu_);
    head_ = count_ = 0;
    active_ = false;
    playing_ = false;
    lastSeen_ = false;
    level_ = 0.0f;
}

size_t Playout::push(const int16_t* pcm, size_t n, bool last) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!active_) {
        // Audio without a "speaker start": open a stream anyway.
        head_ = count_ = 0;
        active_ = true;
        playing_ = false;
        pulledSamples_ = 0;
        underruns_ = 0;
        dropped_ = 0;
    }
    const size_t room = ring_.size() - count_;
    const size_t take = std::min(room, n);
    for (size_t i = 0; i < take; ++i) ring_[(head_ + count_ + i) % ring_.size()] = pcm[i];
    count_ += take;
    dropped_ += static_cast<uint32_t>(n - take);
    if (last) lastSeen_ = true;
    // Short replies never reach the prebuffer: the last frame starts them.
    if (!playing_ && (count_ >= prebuffer_ || lastSeen_)) playing_ = count_ > 0;
    return take;
}

size_t Playout::pull(int16_t* out, size_t n) {
    std::lock_guard<std::mutex> lock(mu_);
    size_t real = 0;
    if (playing_) {
        real = std::min(n, count_);
        for (size_t i = 0; i < real; ++i) out[i] = ring_[(head_ + i) % ring_.size()];
        head_ = (head_ + real) % ring_.size();
        count_ -= real;
        pulledSamples_ += real;
        if (count_ == 0) {
            playing_ = false;
            if (lastSeen_) {
                active_ = false;  // the stream ended normally
            } else {
                ++underruns_;  // dry before the end: wait for the prebuffer again
            }
        }
    }
    if (real < n) std::memset(out + real, 0, (n - real) * sizeof(int16_t));

    // Mouth drivers: RMS and zero crossings of what is heard now.
    double e = 0;
    size_t zc = 0;
    for (size_t i = 0; i < real; ++i) {
        e += static_cast<double>(out[i]) * out[i];
        if (i > 0 && ((out[i] >= 0) != (out[i - 1] >= 0))) ++zc;
    }
    const float rms = real ? static_cast<float>(std::sqrt(e / real)) / 32768.0f : 0.0f;
    level_ = std::min(1.0f, rms * 4.0f);
    bright_ = real > 1 ? std::min(1.0f, static_cast<float>(zc) / static_cast<float>(real) * 4.0f) : 0.0f;
    return real;
}

PlayoutStats Playout::stats() const {
    std::lock_guard<std::mutex> lock(mu_);
    PlayoutStats s;
    s.active = active_;
    s.playing = playing_;
    s.queuedMs = static_cast<uint32_t>(queuedLocked() * 1000 / rate_);
    s.playedFrames = static_cast<uint32_t>(pulledSamples_ / (rate_ / 50));
    s.underruns = underruns_;
    s.dropped = dropped_;
    return s;
}

float Playout::level() const {
    std::lock_guard<std::mutex> lock(mu_);
    return level_;
}

float Playout::brightness() const {
    std::lock_guard<std::mutex> lock(mu_);
    return bright_;
}

}  // namespace toy::front
