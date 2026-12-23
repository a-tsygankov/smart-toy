// Hearing the child while the toy talks (ADR 0011).
//
// The toy knows exactly what it sent to its speaker. This takes that sound
// out of the microphone: it finds how late the speaker's sound comes back
// (generalised cross-correlation, phase transform), learns how the room and
// the toy's body change it (a partitioned-block frequency-domain Kalman
// filter, after Enzner and Vary 2006 and Kuech et al. 2014, which slows its
// own learning down while somebody else talks), and subtracts the result.
// What it could not remove it measures, so the voice detector can ask for a
// voice clearly louder than that.
//
// The microphone and the speaker are two streams of samples that start
// together; the delay between them may differ from line to line and is found
// again each time, while what was learned about the room is kept. Two clocks
// that drift apart (a board's microphone and a PC's speaker) defeat the
// filter: then nothing is subtracted, the measured echo stays high, and only
// a loud child or the toy's own pauses get through.
//
// Portable C++17, no platform calls. About 30 FFTs of 512 points per 16 ms.
#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace toy::core {

class DuplexEar {
public:
    static constexpr size_t kBlock = 256;  // samples per cleaned block

    explicit DuplexEar(uint32_t sampleRate = 16000);

    // The speaker and the microphone start now. Keeps what is known of the room.
    void begin();
    // Forget the room too.
    void reset();

    // Samples handed to the speaker, in order.
    void played(const int16_t* samples, size_t n);
    // The speaker was silenced: its last n samples were never heard.
    void unplayed(size_t n);
    // Samples from the microphone, in order.
    void heard(const int16_t* samples, size_t n);
    // The next cleaned block, kBlock samples; false when more is needed.
    // floorDb: how loud (dBFS) what is left of the toy's own sound may be in it.
    bool next(int16_t* clean, float& floorDb);
    // Somebody is talking: do not measure the echo on their voice.
    void setChildTalking(bool on) { child_ = on; }

    bool located() const { return located_; }      // the delay is known
    int delaySamples() const { return delay_; }    // microphone minus speaker, may be negative
    bool measured() const { return measured_; }
    float leftDb() const { return leftDb_; }       // what is left of the toy's sound, against what was played
    float removedDb() const { return removedDb_; }  // how much quieter the filter made it

private:
    using Cx = std::complex<float>;
    static constexpr size_t kFft = 2 * kBlock;
    static constexpr size_t kBins = kBlock + 1;
    static constexpr size_t kParts = 10;       // 160 ms of room
    static constexpr int kHeadroom = 64;       // the direct sound sits this far into the filter

    float refAt(int64_t i) const;
    void locate();
    void cancel(const float* mic, float* out);
    float playedDb(int64_t micPos) const;
    static float usual(std::deque<float>& diffs, float diff);

    uint32_t rate_;
    int minLag_;
    std::vector<float> ref_;     // everything played since begin()
    std::vector<float> mic_;     // since begin()
    size_t done_ = 0;            // microphone samples already cleaned
    size_t nextLocate_ = 0;
    bool located_ = false;
    bool aligned_ = false;       // located since begin(): until then the last line's delay is tried
    int delay_ = 0;
    int candidate_ = 0;
    int agreed_ = 0;
    std::vector<std::vector<Cx>> x_, w_;      // per partition
    std::vector<std::vector<float>> p_;       // Kalman uncertainty
    std::vector<float> noise_;                // everything that is not echo, per bin
    size_t head_ = 0;            // newest partition of x_
    float micPower_ = 0.0f, outPower_ = 0.0f;
    bool child_ = false;
    std::deque<float> diffs_;    // cleaned minus played, dB, latest last
    std::deque<float> rawDiffs_;  // microphone minus played
    bool measured_ = false;
    float rawDb_ = 6.0f;
    float leftDb_ = 6.0f;
    float removedDb_ = 0.0f;
};

}  // namespace toy::core
