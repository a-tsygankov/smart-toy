#include "sim_device.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace toy::sim {

using link::Json;
using link::kFrameSamples;
using link::kSampleRate;
using link::steadyMs;

namespace {

std::string hexRgb(uint32_t rgb) {
    char buf[8];
    std::snprintf(buf, sizeof buf, "#%06x", static_cast<unsigned>(rgb & 0xFFFFFF));
    return buf;
}

// Gaze for the eye message, rounded so small changes do not resend it every frame.
std::string num2(float v) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%.1f", static_cast<double>(v));
    return std::string(buf) == "-0.0" ? "0.0" : buf;
}

constexpr uint64_t samplesPerMs = kSampleRate / 1000;
constexpr uint32_t kPrebufferMs = 60;  // the device starts playing after this much

}  // namespace

DevicePump::DevicePump(SimBoard& sim, core::ToyCore& core, Log log) : sim_(sim), core_(core), log_(std::move(log)) {}

bool DevicePump::start(const DevicePumpConfig& cfg, std::string& error) {
    cfg_ = cfg;
    wantLaptop_ = cfg.laptopSpeaker;
    cfg_.link.sampleRate = kSampleRate;
    cfg_.link.prebufferMs = kPrebufferMs;
    linkSim_ = LinkSim(cfg_.link);
    laptopDisplay_ = sim_.eyes.info();
    lastStopCount_ = sim_.speaker.stopCount();
    return server_.start(cfg_.server, error);
}

std::string DevicePump::summary() const {
    const auto st = server_.stats();
    char buf[200];
    if (!st.connected) {
        std::snprintf(buf, sizeof buf, "device: waiting on %s%s", server_.url().c_str(),
                      cfg_.server.discovery ? " (UDP 47800)" : "");
        return buf;
    }
    std::snprintf(buf, sizeof buf, "device: %s %s rtt %s rssi %d up %llu down %llu frames", st.hello.device.c_str(),
                  st.peer.c_str(), st.rttMs < 0 ? "?" : (std::to_string(st.rttMs) + " ms").c_str(), rssi_,
                  static_cast<unsigned long long>(st.framesIn), static_cast<unsigned long long>(st.framesOut));
    std::string s = buf;
    if (simulatedLink()) {
        const auto& ls = linkSim_.stats();
        std::snprintf(buf, sizeof buf, "; sim link %u+%u ms, %u replies, %u underruns, %u stalls",
                      cfg_.link.latencyMs, cfg_.link.jitterMs, ls.streams, ls.underruns, ls.stalls);
        s += buf;
    }
    return s;
}

size_t DevicePump::playLaptop(int16_t* out, size_t n) {
    const size_t got = linkSim_.read(steadyMs(), out, n);
    const std::string report = linkSim_.takeReport();
    if (!report.empty()) log_("sim link: " + report);
    return got;
}

void DevicePump::showSysinfo(const std::string& title, const std::vector<std::string>& lines, uint32_t ms) {
    server_.sendText(Json()
                         .str("type", "sysinfo")
                         .str("title", title)
                         .raw("lines", link::quoteList(lines))
                         .integer("ms", ms)
                         .done());
}

void DevicePump::tick() {
    link::DeviceEvent ev;
    // Bounded, so a flood of frames cannot starve the window.
    for (int i = 0; i < 64 && server_.poll(ev); ++i) {
        switch (ev.kind) {
            case link::DeviceEvent::Kind::Connected:
                log_("connected: " + ev.text);
                onConnected();
                break;
            case link::DeviceEvent::Kind::Disconnected: onDisconnected(ev.text); break;
            case link::DeviceEvent::Kind::Message: onMessage(ev); break;
            case link::DeviceEvent::Kind::Audio: onAudio(ev.audio); break;
            case link::DeviceEvent::Kind::Log: log_(ev.text); break;
        }
    }
    {
        // What the beacon tells devices about this simulator (spec §3).
        const uint64_t t = steadyMs();
        if (t - statusAtMs_ >= 1000 || !statusAtMs_) {
            statusAtMs_ = t;
            link::SimStatus st;
            st.os = link::hostOs();
            st.state = core::toString(core_.status().mode);
            if (cfg_.status) cfg_.status(st);
            server_.setStatus(st);
        }
    }
    if (!server_.connected()) {
        // A menu switch waits for the toy to be quiet, so a line keeps its path.
        if (cfg_.laptopSpeaker != wantLaptop_ && !streaming_ && !draining_ && sim_.speaker.pending() == 0)
            applyLaptopSpeaker();
        // --laptop-speaker with no device linked: the voice crosses the link model.
        if (simulatedLink()) pumpSpeaker(steadyMs());
        return;
    }
    const uint64_t now = steadyMs();
    pumpMic();
    pumpSpeaker(now);
    pumpFace(now);
}

void DevicePump::onConnected() {
    const auto st = server_.stats();
    if (cfg_.followDisplay && st.hello.width >= 16 && st.hello.height >= 16) {
        hal::DisplayInfo info;
        info.width = static_cast<uint16_t>(std::min(st.hello.width, 2048));
        info.height = static_cast<uint16_t>(std::min(st.hello.height, 2048));
        info.shape = st.hello.shape == "rect" || st.hello.shape == "rectangle" ? hal::DisplayShape::Rectangle
                                                                               : hal::DisplayShape::Round;
        sim_.eyes.setInfo(info);
    }
    micOn_ = false;
    squeezed_ = false;
    streaming_ = false;
    draining_ = false;
    echo_.clear();
    echoGiven_ = speakerSent_;
    linkSim_ = LinkSim(cfg_.link);  // the real device's clock takes over from the model
    applyLaptopSpeaker();  // a menu switch still waiting for the end of a line
    lastEye_.clear();
    lastScene_.clear();
    lastCaption_.clear();
    lastMotorDeg_ = -1000.0f;
    lastVolume_ = 255;
    lastStopCount_ = sim_.speaker.stopCount();
    // A turn that was already playing goes to the device from here on.
    sim_.speaker.setDevicePending(0);
    std::vector<std::string> lines = {server_.name() + "  " + server_.url()};
    lines.insert(lines.end(), cfg_.sysinfo.begin(), cfg_.sysinfo.end());
    showSysinfo("Laptop link", lines, 4000);
    pumpFace(steadyMs());
}

void DevicePump::onDisconnected(const std::string& why) {
    log_("disconnected: " + why);
    // A squeeze that never ends would keep the toy listening.
    if (squeezed_) sim_.press(hal::InputKind::SqueezeUp);
    squeezed_ = false;
    micOn_ = false;
    streaming_ = false;
    echo_.clear();
    echoGiven_ = speakerSent_;
    draining_ = false;
    linkSim_ = LinkSim(cfg_.link);  // with --laptop-speaker the link model takes over
    sim_.speaker.setDevicePending(0);
    if (cfg_.followDisplay) sim_.eyes.setInfo(laptopDisplay_);
}

void DevicePump::onMessage(const link::DeviceEvent& ev) {
    const auto& j = ev.json;
    if (ev.type == "input") {
        const std::string kind = j.getString("kind");
        if (kind == "squeeze_down") {
            squeezed_ = true;
            sim_.press(hal::InputKind::SqueezeDown);
        } else if (kind == "squeeze_up") {
            squeezed_ = false;
            sim_.press(hal::InputKind::SqueezeUp);
        } else if (kind == "stop") {
            // The device has flushed its own speaker already; drop what is left here.
            sim_.press(hal::InputKind::StopPressed);
        } else if (kind == "mute_on") {
            sim_.press(hal::InputKind::MuteOn);
        } else if (kind == "mute_off") {
            sim_.press(hal::InputKind::MuteOff);
        } else if (kind == "tap") {
            sim_.press(hal::InputKind::Tap);
        } else if (kind == "long_press") {
            sim_.press(hal::InputKind::LongPress);
        } else if (kind == "shake") {
            sim_.press(hal::InputKind::Shake);
        } else if (kind == "pickup") {
            sim_.press(hal::InputKind::PickedUp);
        } else {
            log_("input " + kind + " (not used by the core yet)");
        }
    } else if (ev.type == "status") {
        auto& p = sim_.power.state();
        if (j["battery"].isNumber()) p.batteryPercent = static_cast<uint8_t>(std::clamp(j["battery"].num(), 0.0, 100.0));
        if (j["charging"].isBool()) p.charging = j["charging"].boolean();
        if (j["temp_c"].isNumber()) p.temperatureC = static_cast<float>(j["temp_c"].num());
        if (j["rssi"].isNumber()) rssi_ = static_cast<int>(j["rssi"].num());
    } else if (ev.type == "speaker_status") {
        if (!streaming_) return;
        reportValid_ = true;
        reportAtMs_ = steadyMs();
        reportPlayed_ = static_cast<uint64_t>(std::max(0.0, j["played_frames"].num())) * kFrameSamples;
        reportQueued_ = static_cast<uint64_t>(std::max(0.0, j["queued_ms"].num())) * samplesPerMs;
        reportSentAt_ = streamSent_;
    } else if (ev.type == "error") {
        log_("device error: " + j.getString("code") + " " + j.getString("message"));
    }
}

void DevicePump::onAudio(const link::AudioFrame& f) {
    if (f.kind != link::kAudioPcm16) return;  // Opus is v1.1
    if (!sim_.mic.started()) return;          // late frames after mic off
    if (!expectFirst_) {
        // Fill a gap with silence so the recogniser keeps real time.
        const uint16_t gap = static_cast<uint16_t>(f.seq - nextSeqIn_);
        if (gap > 0 && gap <= 25) {
            const std::vector<int16_t> silence(kFrameSamples * gap, 0);
            sim_.mic.feed(silence.data(), silence.size());
            micSamples_ += silence.size();
        }
    }
    expectFirst_ = false;
    nextSeqIn_ = static_cast<uint16_t>(f.seq + 1);
    sim_.mic.feed(f.pcm.data(), f.pcm.size());
    micSamples_ += f.pcm.size();
}

void DevicePump::pumpMic() {
    const bool on = sim_.mic.started();
    if (on == micOn_) return;
    micOn_ = on;
    expectFirst_ = true;
    server_.sendText(Json().str("type", "mic").boolean("on", on).done());
}

void DevicePump::sinkStart(uint64_t now) {
    if (simulatedLink()) linkSim_.start(now);
    else server_.sendText(Json().str("type", "speaker").str("op", "start").done());
}

void DevicePump::sinkFrame(uint64_t now, link::AudioFrame& f) {
    if (simulatedLink()) linkSim_.send(now, f.pcm.data(), f.pcm.size());
    else server_.sendAudio(f);
}

void DevicePump::sinkLast(uint64_t now) {
    if (simulatedLink()) {
        linkSim_.finish(now);
        return;
    }
    link::AudioFrame last;
    last.flags = link::kFlagLast;
    last.seq = seqOut_++;
    server_.sendAudio(last);
}

void DevicePump::sinkStop(uint64_t now) {
    if (simulatedLink()) linkSim_.stop(now);
    else server_.sendText(Json().str("type", "speaker").str("op", "stop").done());
}

size_t DevicePump::devicePending(uint64_t now) {
    if (simulatedLink()) return linkSim_.pending(now);  // the simulation knows exactly
    if (!streaming_ && !draining_) return 0;
    uint64_t played;
    if (reportValid_) {
        // What the device still held at its last report, minus what it has played since.
        const uint64_t heldThen = reportQueued_ + (streamSent_ - reportSentAt_);
        const uint64_t since = (now - reportAtMs_) * samplesPerMs;
        const uint64_t held = heldThen > since ? heldThen - since : 0;
        played = streamSent_ > held ? streamSent_ - held : 0;
        played = std::max(played, reportPlayed_);
    } else {
        const uint64_t elapsed = now - streamStartMs_;
        played = elapsed > kPrebufferMs ? (elapsed - kPrebufferMs) * samplesPerMs : 0;
    }
    return static_cast<size_t>(streamSent_ > played ? streamSent_ - played : 0);
}

void DevicePump::setLaptopSpeaker(bool on) {
    wantLaptop_ = on;
    if (server_.connected()) applyLaptopSpeaker();  // else in tick(), between lines
}

void DevicePump::applyLaptopSpeaker() {
    if (cfg_.laptopSpeaker == wantLaptop_) return;
    cfg_.laptopSpeaker = wantLaptop_;
    // From now on: nothing queued for the PC from before.
    echo_.clear();
    echoGiven_ = speakerSent_;
    laptopQueued_ = 0;
    linkSim_ = LinkSim(cfg_.link);
    log_(std::string("laptop speaker: ") + (wantLaptop_ ? "on" : "off"));
}

size_t DevicePump::takeLaptopAudio(int16_t* out, size_t max) {
    if (!cfg_.laptopSpeaker) return 0;
    const uint64_t played = speakerSent_ - std::min<uint64_t>(speakerSent_, devicePending(steadyMs()));
    if (played <= echoGiven_) return 0;
    const size_t n = static_cast<size_t>(std::min<uint64_t>({played - echoGiven_, max, echo_.size()}));
    std::copy(echo_.begin(), echo_.begin() + static_cast<std::ptrdiff_t>(n), out);
    echo_.erase(echo_.begin(), echo_.begin() + static_cast<std::ptrdiff_t>(n));
    echoGiven_ += n;
    laptopTaken_ += n;
    return n;
}

void DevicePump::endStream(bool flush) {
    const uint64_t now = steadyMs();
    if (flush) {
        echo_.clear();  // a stop silences the PC too
        echoGiven_ = speakerSent_;
        if (streaming_ || draining_) sinkStop(now);
        streaming_ = draining_ = false;
        return;
    }
    if (!streaming_) return;
    sinkLast(now);
    streaming_ = false;
    draining_ = true;
}

void DevicePump::pumpSpeaker(uint64_t now) {
    // Through the simulated link the SimSpeaker has applied the volume already.
    if (!simulatedLink() && sim_.speaker.volume() != lastVolume_) {
        lastVolume_ = sim_.speaker.volume();
        server_.sendText(Json().str("type", "volume").integer("percent", lastVolume_).done());
    }
    if (sim_.speaker.stopCount() != lastStopCount_) {
        lastStopCount_ = sim_.speaker.stopCount();
        endStream(true);
    }
    const auto& st = core_.status();
    if (sim_.speaker.queued() > 0 && !streaming_) {
        // A new stream (also right after the previous one's last frame).
        sinkStart(now);
        streaming_ = true;
        draining_ = false;
        streamStartMs_ = now;
        streamSent_ = 0;
        reportValid_ = false;
        emptySinceMs_ = 0;
    }
    if (streaming_) {
        int16_t buf[kFrameSamples];
        const uint64_t ahead = static_cast<uint64_t>(cfg_.leadMs + kPrebufferMs) * samplesPerMs;
        while (devicePending(now) < ahead) {
            const size_t avail = sim_.speaker.queued();
            // Whole frames only, unless the toy has finished talking or the
            // tail has waited a while (the core stays Speaking until its
            // speaker is empty, so a short tail must not wait for more).
            if (avail == 0) break;
            if (avail < kFrameSamples && st.mode == core::Mode::Speaking) {
                if (!partialSinceMs_) partialSinceMs_ = now;
                if (now - partialSinceMs_ < 60) break;
            }
            partialSinceMs_ = 0;
            // A real board applies the volume itself (the "volume" message);
            // through the simulated link the SimSpeaker applies it here.
            const size_t n = sim_.speaker.drain(buf, std::min<size_t>(kFrameSamples, avail), simulatedLink());
            if (n == 0) break;
            link::AudioFrame f;
            f.flags = streamSent_ == 0 ? link::kFlagFirst : 0;
            f.seq = seqOut_++;
            f.pcm.assign(buf, buf + n);
            sinkFrame(now, f);
            if (cfg_.laptopSpeaker && pcPlayer_ && !simulatedLink()) {
                const int32_t vol = sim_.speaker.volume();  // the PC plays it at the toy's volume
                for (size_t i = 0; i < n; ++i) echo_.push_back(static_cast<int16_t>(static_cast<int32_t>(buf[i]) * vol / 100));
            }
            streamSent_ += n;
            if (!simulatedLink()) speakerSent_ += n;  // samples that went to the device
        }
        // The toy stopped writing: close the stream so the device can drain.
        if (sim_.speaker.queued() == 0) {
            if (!emptySinceMs_) emptySinceMs_ = now;
            if (st.mode != core::Mode::Speaking || now - emptySinceMs_ > 200) endStream(false);
        } else {
            emptySinceMs_ = 0;
        }
    }
    const size_t left = devicePending(now);
    if (draining_ && left == 0) draining_ = false;
    // --laptop-speaker: the PC plays each part after the device has, so the
    // line is over only when the PC's own queue is empty too. Otherwise the
    // core's end-of-line stop would flush the PC's last words and reopen the
    // mic while the PC is still talking.
    const size_t pcLeft = cfg_.laptopSpeaker && pcPlayer_ && server_.connected() ? echo_.size() + laptopQueued_ : 0;
    sim_.speaker.setDevicePending(std::max(left, pcLeft));
}

void DevicePump::pumpFace(uint64_t now) {
    const auto& st = core_.status();
    Json eye;
    eye.str("type", "eye")
        .str("style", cfg_.style)
        .str("expression", core::toString(st.expression))
        .str("mood", core::toString(st.faceMood))
        .num("mood_level", std::round(st.faceMoodLevel * 10.0f) / 10.0)
        .raw("look", st.hasLook ? "{\"x\":" + num2(st.lookX) + ",\"y\":" + num2(st.lookY) + "}" : "null")
        .raw("accent", st.hasAccent ? link::quote(hexRgb(st.accentRgb)) : "null")
        .boolean("dim", st.dimmed)
        .boolean("muted", st.muted)
        .integer("brightness", sim_.eyes.brightness());
    const std::string eyeJson = eye.done();
    if (eyeJson != lastEye_ && now - lastEyeMs_ >= 50) {
        server_.sendText(eyeJson);
        lastEye_ = eyeJson;
        lastEyeMs_ = now;
    }

    Json scene;
    scene.str("type", "scene").str("kind", core::toString(st.scene.kind)).str("text", st.scene.text);
    if (st.scene.kind == core::SceneKind::Number) scene.integer("number", st.scene.number);
    if (st.scene.kind == core::SceneKind::Colour) scene.str("rgb", hexRgb(st.scene.rgb));
    const std::string sceneJson = scene.done();
    if (sceneJson != lastScene_) {
        server_.sendText(sceneJson);
        lastScene_ = sceneJson;
    }
    if (st.caption != lastCaption_) {
        server_.sendText(Json().str("type", "caption").str("text", st.caption).done());
        lastCaption_ = st.caption;
    }

    const bool motorOn = sim_.motor.enabled();
    const float deg = sim_.motor.degrees();
    if (now - lastMotorMs_ >= 100 && (motorOn != lastMotorOn_ || (motorOn && std::fabs(deg - lastMotorDeg_) >= 2.0f))) {
        if (motorOn)
            server_.sendText(
                Json().str("type", "motor").str("id", "ear").integer("deg", std::lround(deg)).integer("ms", 100).done());
        else
            server_.sendText(Json().str("type", "motor").str("id", "ear").boolean("off", true).done());
        lastMotorOn_ = motorOn;
        lastMotorDeg_ = deg;
        lastMotorMs_ = now;
    }
}

}  // namespace toy::sim
