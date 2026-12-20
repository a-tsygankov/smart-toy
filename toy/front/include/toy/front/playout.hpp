// Speaker playout buffer for audio streamed from the laptop.
//
// The network hands over 20 ms frames whenever they arrive; the speaker task
// pulls a fixed number of samples every period. In between sits this buffer:
// it waits until prebufferMs of audio has arrived before it starts playing
// (so a little network jitter does not click), counts underruns when it runs
// dry before the stream's last frame, and drops everything at once on stop.
//
// Portable C++17. push() and pull() may run on different threads.
#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace toy::front {

struct PlayoutStats {
    bool active = false;        // a stream is open (started, not finished or flushed)
    bool playing = false;       // samples are going to the speaker now
    uint32_t queuedMs = 0;      // buffered, not yet pulled
    uint32_t playedFrames = 0;  // 20 ms frames pulled since start()
    uint32_t underruns = 0;     // ran dry before the last frame, since start()
    uint32_t dropped = 0;       // samples refused because the buffer was full
};

class Playout {
public:
    explicit Playout(uint32_t sampleRate = 16000, uint32_t prebufferMs = 60, uint32_t capacityMs = 2000);

    // A new stream: clears the buffer and waits for the prebuffer to fill.
    void start();
    // Drops everything now (laptop "speaker stop" or the local stop key).
    void flush();
    // Queues samples. last: no more samples follow in this stream. Returns how
    // many were accepted. Samples arriving without start() open a stream.
    size_t push(const int16_t* pcm, size_t n, bool last);
    // Always fills n samples: audio when playing, silence otherwise.
    // Returns how many of them were real audio.
    size_t pull(int16_t* out, size_t n);

    PlayoutStats stats() const;
    // Loudness of the audio pulled most recently, 0..1 (drives the mouth).
    float level() const;
    // Zero-crossing rate of that audio, 0..1 (bright "ee" vs dark "oo").
    float brightness() const;

private:
    size_t queuedLocked() const { return count_; }

    mutable std::mutex mu_;
    uint32_t rate_;
    size_t prebuffer_;
    std::vector<int16_t> ring_;
    size_t head_ = 0;  // next sample to pull
    size_t count_ = 0;
    bool active_ = false;
    bool playing_ = false;
    bool lastSeen_ = false;
    uint64_t pulledSamples_ = 0;
    uint32_t underruns_ = 0;
    uint32_t dropped_ = 0;
    float level_ = 0.0f;
    float bright_ = 0.0f;
};

}  // namespace toy::front
