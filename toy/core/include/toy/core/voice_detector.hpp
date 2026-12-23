// Is the child singing? A yes/no from the microphone for the song games
// (ADR 0009, step 1). The toy keeps the song's clock and never judges the
// words, so all it needs to know is whether a voice started, whether it has
// gone quiet again, and whether it sounded sung (held notes) or spoken.
//
// Per 20 ms frame: loudness against a running noise floor, and the pitch by
// YIN (de Cheveigné and Kawahara, 2002). A frame is voice when it is loud
// enough and periodic. Singing holds notes: runs of frames whose pitch stays
// within a small interval. Speech glides. Portable C++17, no allocation after
// construction, a few hundred thousand multiply-adds per second at 16 kHz.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace toy::core {

enum class VoiceKind : uint8_t { Silent, Sang, Spoke };

const char* toString(VoiceKind k);

struct VoiceDetectorConfig {
    float minLevelDb = -48.0f;     // a frame quieter than this (dBFS, RMS) is never voice
    float overNoiseDb = 9.0f;      // and it must be this far above the noise floor
    float maxAperiodicity = 0.35f; // YIN threshold: lower is more periodic
    float minHz = 90.0f;           // children's singing sits around 200..800 Hz
    float maxHz = 1100.0f;
    uint32_t ignoreFirstMs = 120;  // the room still rings with the toy's last note
    uint32_t startMs = 100;        // voice this long in a row: the child started
    uint32_t noteMs = 140;         // a held note: pitch within noteSemitones this long
    float noteSemitones = 0.7f;
    uint32_t singMs = 280;         // held notes adding up to this: sung, not spoken
};

class VoiceDetector {
public:
    explicit VoiceDetector(uint32_t sampleRate = 16000, VoiceDetectorConfig cfg = {});

    void reset();
    // Forget the voice heard so far, but not the room's noise.
    void restart();
    void feed(const int16_t* samples, size_t n);
    // While the toy plays: frames must also be this loud (dBFS) to be voice,
    // the predicted echo of the toy's own sound plus a margin (ADR 0009).
    // Very low (the default) turns it off.
    void setEchoFloorDb(float db) { echoFloorDb_ = db; }
    uint32_t runMs() const { return run_ * kFrameMs; }  // voice frames in a row now

    bool started() const { return started_; }
    // Since the last voice frame (or since reset when none came).
    uint32_t quietMs() const { return quietFrames_ * kFrameMs; }
    uint32_t heardMs() const { return voiceFrames_ * kFrameMs; }  // all voice frames
    uint32_t heldMs() const { return heldFrames_ * kFrameMs; }    // voice frames in held notes
    uint32_t elapsedMs() const { return frames_ * kFrameMs; }
    float lastHz() const { return lastHz_; }
    VoiceKind kind() const;

    static constexpr uint32_t kFrameMs = 20;

private:
    void frame();
    float yin(float& aperiodicity) const;

    static constexpr size_t kMaxWindow = 2048;  // power of two, holds window + max lag
    VoiceDetectorConfig cfg_;
    uint32_t rate_;
    size_t frameLen_;  // samples per 20 ms
    size_t window_;    // YIN integration window
    size_t minLag_;
    size_t maxLag_;
    std::array<float, kMaxWindow> ring_{};
    size_t ringPos_ = 0;
    size_t filled_ = 0;
    size_t pending_ = 0;  // samples since the last frame
    double frameEnergy_ = 0.0;
    float noiseDb_ = -70.0f;
    uint32_t frames_ = 0;
    uint32_t run_ = 0;          // voice frames in a row
    uint32_t quietFrames_ = 0;
    uint32_t voiceFrames_ = 0;
    uint32_t heldFrames_ = 0;
    // The note being held: its first pitch (as a semitone number) and length.
    float noteSemis_ = 0.0f;
    uint32_t noteFrames_ = 0;
    bool started_ = false;
    float lastHz_ = 0.0f;
    float echoFloorDb_ = -200.0f;
};

}  // namespace toy::core
