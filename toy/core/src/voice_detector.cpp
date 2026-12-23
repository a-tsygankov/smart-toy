#include "toy/core/voice_detector.hpp"

#include <algorithm>
#include <cmath>

namespace toy::core {

const char* toString(VoiceKind k) {
    switch (k) {
        case VoiceKind::Silent: return "silent";
        case VoiceKind::Sang: return "sang";
        case VoiceKind::Spoke: return "spoke";
    }
    return "?";
}

VoiceDetector::VoiceDetector(uint32_t sampleRate, VoiceDetectorConfig cfg) : cfg_(cfg), rate_(sampleRate ? sampleRate : 16000) {
    frameLen_ = std::max<size_t>(1, rate_ * kFrameMs / 1000);
    minLag_ = std::max<size_t>(2, static_cast<size_t>(rate_ / cfg_.maxHz));
    maxLag_ = std::max(minLag_ + 2, static_cast<size_t>(rate_ / cfg_.minHz));
    window_ = std::min(frameLen_, kMaxWindow - maxLag_ - 1);
    reset();
}

void VoiceDetector::reset() {
    ring_.fill(0.0f);
    ringPos_ = filled_ = pending_ = 0;
    frameEnergy_ = 0.0;
    noiseDb_ = cfg_.minLevelDb - cfg_.overNoiseDb;
    frames_ = run_ = quietFrames_ = voiceFrames_ = heldFrames_ = noteFrames_ = 0;
    noteSemis_ = 0.0f;
    started_ = false;
    lastHz_ = 0.0f;
}

void VoiceDetector::restart() {
    run_ = quietFrames_ = voiceFrames_ = heldFrames_ = noteFrames_ = 0;
    started_ = false;
}

void VoiceDetector::feed(const int16_t* samples, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        const float x = samples[i] / 32768.0f;
        ring_[ringPos_] = x;
        ringPos_ = (ringPos_ + 1) & (kMaxWindow - 1);
        filled_ = std::min(filled_ + 1, kMaxWindow);
        frameEnergy_ += static_cast<double>(x) * x;
        if (++pending_ >= frameLen_) frame();
    }
}

// Pitch of the newest window + maxLag samples, by YIN. Returns 0 when nothing
// periodic is found; aperiodicity is the normalised difference at the lag.
float VoiceDetector::yin(float& aperiodicity) const {
    aperiodicity = 1.0f;
    const size_t span = window_ + maxLag_;
    if (filled_ < span) return 0.0f;
    const size_t start = (ringPos_ + kMaxWindow - span) & (kMaxWindow - 1);
    auto at = [&](size_t i) { return ring_[(start + i) & (kMaxWindow - 1)]; };
    float running = 0.0f;
    float bestD = 2.0f;
    size_t bestLag = 0;
    for (size_t lag = 1; lag <= maxLag_; ++lag) {
        float d = 0.0f;
        for (size_t j = 0; j < window_; ++j) {
            const float e = at(j) - at(j + lag);
            d += e * e;
        }
        running += d;
        if (lag < minLag_) continue;
        const float cmnd = running > 0.0f ? d * static_cast<float>(lag) / running : 1.0f;
        // The first dip under the threshold, followed down to its bottom.
        if (!bestLag) {
            if (cmnd < cfg_.maxAperiodicity) {
                bestD = cmnd;
                bestLag = lag;
            }
        } else if (cmnd < bestD) {
            bestD = cmnd;
            bestLag = lag;
        } else {
            break;
        }
    }
    if (!bestLag) return 0.0f;
    aperiodicity = bestD;
    return static_cast<float>(rate_) / static_cast<float>(bestLag);
}

void VoiceDetector::frame() {
    const double meanSq = frameEnergy_ / static_cast<double>(pending_);
    frameEnergy_ = 0.0;
    pending_ = 0;
    ++frames_;
    const float db = 10.0f * static_cast<float>(std::log10(meanSq + 1e-12));
    if (frames_ * kFrameMs <= cfg_.ignoreFirstMs) {
        ++quietFrames_;
        return;
    }
    bool voice = false;
    float hz = 0.0f;
    const bool overEcho = db >= echoFloorDb_;
    if (db >= cfg_.minLevelDb && db >= noiseDb_ + cfg_.overNoiseDb && overEcho) {
        float ap = 1.0f;
        hz = yin(ap);
        voice = hz >= cfg_.minHz && hz <= cfg_.maxHz && ap <= cfg_.maxAperiodicity;
    }
    // The floor follows quiet frames down at once and noise up slowly; voice never moves it.
    if (db < noiseDb_) noiseDb_ = db;
    else if (!voice && overEcho) noiseDb_ = std::min(db, noiseDb_ + 0.5f);  // the toy's echo is not room noise

    if (!voice) {
        run_ = 0;
        noteFrames_ = 0;
        ++quietFrames_;
        return;
    }
    lastHz_ = hz;
    quietFrames_ = 0;
    ++voiceFrames_;
    if (++run_ * kFrameMs >= cfg_.startMs) started_ = true;

    const float semis = 12.0f * std::log2(hz / 440.0f);
    const uint32_t need = std::max<uint32_t>(1, cfg_.noteMs / kFrameMs);
    if (noteFrames_ > 0 && std::fabs(semis - noteSemis_) <= cfg_.noteSemitones) {
        ++noteFrames_;
        if (noteFrames_ == need) heldFrames_ += need;
        else if (noteFrames_ > need) ++heldFrames_;
    } else {
        noteSemis_ = semis;
        noteFrames_ = 1;
    }
}

VoiceKind VoiceDetector::kind() const {
    if (!started_) return VoiceKind::Silent;
    return heldMs() >= cfg_.singMs ? VoiceKind::Sang : VoiceKind::Spoke;
}

}  // namespace toy::core
