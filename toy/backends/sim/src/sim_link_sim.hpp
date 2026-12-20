// A stand-in for the Wi-Fi link and the device's speaker buffer, for
// toy-sim --device --laptop-speaker: the voice is framed and paced exactly as
// it would be for the board, then crosses a simulated network (one-way delay,
// jitter, now and then a TCP retransmit stall) into a device-like jitter
// buffer (prebuffer, underruns), and the PC's own output plays what comes out.
// So the laptop speaker sounds the way the board's speaker would: late by the
// link, with the gaps a bad link makes.
//
// Plain C++ and clock-free (every call takes "now" in ms) so tests drive it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace toy::sim {

struct LinkSimConfig {
    uint32_t sampleRate = 16000;
    uint32_t latencyMs = 40;      // one-way delay, laptop to device
    uint32_t jitterMs = 20;       // extra delay, uniform 0..jitterMs per frame
    uint32_t stallsPerMin = 2;    // TCP retransmit stalls (0: none)
    uint32_t stallMinMs = 120;    // a stall holds the link this long ...
    uint32_t stallMaxMs = 300;    // ... up to this
    uint32_t prebufferMs = 60;    // the device starts (and restarts) playing after this much
    uint32_t frameMs = 20;        // one audio frame
    uint32_t seed = 1;
};

struct LinkSimStats {
    uint32_t streams = 0;
    uint32_t underruns = 0;         // all streams
    uint32_t stalls = 0;
    int32_t lastFirstSoundMs = -1;  // stream start sent -> first sample played
    uint32_t lastUnderruns = 0;
    uint32_t lastMaxBufferMs = 0;
};

class LinkSim {
public:
    explicit LinkSim(const LinkSimConfig& cfg = {});
    const LinkSimConfig& config() const { return cfg_; }

    // Laptop side (what DevicePump would send to the board).
    void start(uint64_t now);
    void send(uint64_t now, const int16_t* pcm, size_t n);
    void finish(uint64_t now);  // the stream's last frame
    void stop(uint64_t now);    // flush (the toy was interrupted)

    // Device side: up to n samples the speaker plays now (0 while
    // prebuffering, after an underrun, or with nothing to play).
    size_t read(uint64_t now, int16_t* out, size_t n);

    // Samples sent and not played yet (in flight + buffered).
    size_t pending(uint64_t now);
    bool idle(uint64_t now);  // nothing in flight, nothing buffered
    size_t bufferedSamples() const { return buffer_.size(); }

    const LinkSimStats& stats() const { return stats_; }
    // One line per finished stream ("reply 3.2 s, first sound 132 ms, ..."); empty if none.
    std::string takeReport();

private:
    enum class Kind { Start, Audio, Last, Stop };
    struct Packet {
        uint64_t arriveMs;
        Kind kind;
        std::vector<int16_t> pcm;
    };
    void post(uint64_t now, Kind kind, std::vector<int16_t> pcm);
    void deliver(uint64_t now);
    void endStream(bool flushed);
    uint32_t rand(uint32_t below);
    size_t msToSamples(uint64_t ms) const { return static_cast<size_t>(ms * cfg_.sampleRate / 1000); }

    LinkSimConfig cfg_;
    uint32_t rng_;
    std::deque<Packet> inFlight_;
    uint64_t lastArriveMs_ = 0;
    uint64_t stallUntilMs_ = 0;
    uint64_t lastStallCheckMs_ = 0;
    size_t inFlightSamples_ = 0;

    // Device side
    std::deque<int16_t> buffer_;
    bool open_ = false;         // a stream is running on the device
    bool lastSeen_ = false;     // its last frame has arrived
    bool playing_ = false;      // past the prebuffer
    bool dry_ = false;          // ran out mid-reply; an underrun if more audio follows
    bool everPlayed_ = false;
    uint64_t startSentMs_ = 0;  // laptop clock: when start was sent
    uint64_t streamPlayed_ = 0;
    uint32_t streamUnderruns_ = 0;
    size_t streamMaxBuffer_ = 0;
    int32_t streamFirstSoundMs_ = -1;

    LinkSimStats stats_;
    std::string report_;
};

}  // namespace toy::sim
