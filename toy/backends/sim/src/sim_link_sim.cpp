#include "sim_link_sim.hpp"

#include <algorithm>
#include <cstdio>

namespace toy::sim {

LinkSim::LinkSim(const LinkSimConfig& cfg) : cfg_(cfg), rng_(cfg.seed ? cfg.seed : 1) {
    if (cfg_.stallMaxMs < cfg_.stallMinMs) cfg_.stallMaxMs = cfg_.stallMinMs;
}

uint32_t LinkSim::rand(uint32_t below) {
    // xorshift32: deterministic for a seed, good enough for delays.
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return below ? rng_ % below : 0;
}

void LinkSim::post(uint64_t now, Kind kind, std::vector<int16_t> pcm) {
    // Now and then the link stalls (a lost TCP segment waits for its
    // retransmit); everything sent meanwhile arrives after it, in order.
    if (cfg_.stallsPerMin > 0 && now > lastStallCheckMs_) {
        const uint64_t dt = now - lastStallCheckMs_;
        lastStallCheckMs_ = now;
        // Chance of a stall in dt, in millionths.
        const uint64_t chance = static_cast<uint64_t>(cfg_.stallsPerMin) * dt * 1000000 / 60000;
        if (now >= stallUntilMs_ && rand(1000000) < chance) {
            stallUntilMs_ = now + cfg_.stallMinMs + rand(cfg_.stallMaxMs - cfg_.stallMinMs + 1);
            ++stats_.stalls;
        }
    } else if (now > lastStallCheckMs_) {
        lastStallCheckMs_ = now;
    }
    uint64_t at = now + cfg_.latencyMs + rand(cfg_.jitterMs + 1);
    if (stallUntilMs_ > now) at = std::max(at, stallUntilMs_ + cfg_.latencyMs);
    at = std::max(at, lastArriveMs_);  // TCP: in order
    lastArriveMs_ = at;
    inFlightSamples_ += pcm.size();
    inFlight_.push_back({at, kind, std::move(pcm)});
}

void LinkSim::start(uint64_t now) {
    startSentMs_ = now;
    post(now, Kind::Start, {});
}

void LinkSim::send(uint64_t now, const int16_t* pcm, size_t n) {
    if (n == 0) return;
    post(now, Kind::Audio, std::vector<int16_t>(pcm, pcm + n));
}

void LinkSim::finish(uint64_t now) { post(now, Kind::Last, {}); }

void LinkSim::stop(uint64_t now) { post(now, Kind::Stop, {}); }

void LinkSim::endStream(bool flushed) {
    if (!open_) return;
    open_ = false;
    playing_ = false;
    stats_.lastFirstSoundMs = streamFirstSoundMs_;
    stats_.lastUnderruns = streamUnderruns_;
    stats_.lastMaxBufferMs = static_cast<uint32_t>(streamMaxBuffer_ * 1000 / cfg_.sampleRate);
    char buf[200];
    std::snprintf(buf, sizeof buf, "reply %.1f s%s, first sound after %d ms, underruns %u, buffer max %u ms",
                  static_cast<double>(streamPlayed_) / cfg_.sampleRate, flushed ? " (stopped)" : "",
                  streamFirstSoundMs_, streamUnderruns_, stats_.lastMaxBufferMs);
    if (!report_.empty()) report_ += '\n';
    report_ += buf;
    buffer_.clear();
}

void LinkSim::deliver(uint64_t now) {
    while (!inFlight_.empty() && inFlight_.front().arriveMs <= now) {
        Packet p = std::move(inFlight_.front());
        inFlight_.pop_front();
        inFlightSamples_ -= p.pcm.size();
        switch (p.kind) {
            case Kind::Start:
                endStream(true);
                open_ = true;
                lastSeen_ = false;
                playing_ = false;
                dry_ = false;
                everPlayed_ = false;
                streamPlayed_ = 0;
                streamUnderruns_ = 0;
                streamMaxBuffer_ = 0;
                streamFirstSoundMs_ = -1;
                ++stats_.streams;
                break;
            case Kind::Audio:
                if (!open_) break;  // late frames of a stopped stream
                // The speaker ran dry and more of the reply came after: a real
                // gap. (Dry just before a stop or the end is the reply ending.)
                if (dry_) {
                    dry_ = false;
                    ++streamUnderruns_;
                    ++stats_.underruns;
                }
                buffer_.insert(buffer_.end(), p.pcm.begin(), p.pcm.end());
                streamMaxBuffer_ = std::max(streamMaxBuffer_, buffer_.size());
                break;
            case Kind::Last: lastSeen_ = true; break;
            case Kind::Stop: endStream(true); break;
        }
    }
}

size_t LinkSim::read(uint64_t now, int16_t* out, size_t n) {
    deliver(now);
    if (!open_) return 0;
    if (!playing_) {
        if (buffer_.size() >= msToSamples(cfg_.prebufferMs) || (lastSeen_ && !buffer_.empty())) {
            playing_ = true;
            if (!everPlayed_) {
                everPlayed_ = true;
                streamFirstSoundMs_ = static_cast<int32_t>(now - startSentMs_);
            }
        } else {
            if (lastSeen_ && buffer_.empty()) endStream(false);
            return 0;
        }
    }
    const size_t k = std::min(n, buffer_.size());
    std::copy_n(buffer_.begin(), k, out);
    buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(k));
    streamPlayed_ += k;
    if (buffer_.empty()) {
        if (lastSeen_) {
            endStream(false);
        } else if (k < n) {
            // Ran dry mid-reply: the device goes quiet and prebuffers again.
            // Counted when more audio arrives (deliver), not if a stop does.
            playing_ = false;
            dry_ = true;
        }
    }
    return k;
}

size_t LinkSim::pending(uint64_t now) {
    deliver(now);
    return inFlightSamples_ + buffer_.size();
}

bool LinkSim::idle(uint64_t now) {
    deliver(now);
    return inFlight_.empty() && !open_;
}

std::string LinkSim::takeReport() {
    std::string r;
    r.swap(report_);
    return r;
}

}  // namespace toy::sim
