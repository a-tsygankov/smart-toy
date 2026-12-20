#include "toy/front/front_session.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "toy/brain/json.hpp"

namespace toy::front {

namespace json = toy::brain::json;

void writeHeader(const AudioHeader& h, uint8_t out[4]) {
    out[0] = h.kind;
    out[1] = h.flags;
    out[2] = static_cast<uint8_t>(h.seq & 0xFF);
    out[3] = static_cast<uint8_t>(h.seq >> 8);
}

bool readHeader(const uint8_t* data, size_t len, AudioHeader& h) {
    if (len < 4) return false;
    h.kind = data[0];
    h.flags = data[1];
    h.seq = static_cast<uint16_t>(data[2] | (data[3] << 8));
    return true;
}

const char* toString(LocalState s) {
    switch (s) {
        case LocalState::NoWifi: return "no_wifi";
        case LocalState::JoiningWifi: return "joining_wifi";
        case LocalState::LookingForLaptop: return "looking_for_laptop";
        case LocalState::Connecting: return "connecting";
        case LocalState::Linked: return "linked";
    }
    return "?";
}

bool parseRgb(const std::string& s, uint32_t& out) {
    if (s.size() != 7 || s[0] != '#') return false;
    uint32_t v = 0;
    for (size_t i = 1; i < 7; ++i) {
        const char c = s[i];
        uint32_t d;
        if (c >= '0' && c <= '9') d = static_cast<uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') d = static_cast<uint32_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = static_cast<uint32_t>(c - 'A' + 10);
        else return false;
        v = (v << 4) | d;
    }
    out = v;
    return true;
}

namespace {

bool parseExpression(const std::string& s, core::Expression& out) {
    using core::Expression;
    for (Expression e : {Expression::Neutral, Expression::Listening, Expression::Talking, Expression::Muted,
                         Expression::Sleepy, Expression::Hot, Expression::Thinking}) {
        if (s == core::toString(e)) {
            out = e;
            return true;
        }
    }
    return false;
}

bool parseSceneKind(const std::string& s, core::SceneKind& out) {
    using core::SceneKind;
    static const struct { const char* name; SceneKind kind; } kinds[] = {
        {"eyes", SceneKind::Eyes}, {"caption", SceneKind::Caption}, {"number", SceneKind::Number},
        {"colour", SceneKind::Colour}, {"color", SceneKind::Colour}, {"celebrate", SceneKind::Celebrate}};
    for (const auto& k : kinds)
        if (s == k.name) {
            out = k.kind;
            return true;
        }
    return false;
}

float clampf(double v, float lo, float hi) { return std::min(hi, std::max(lo, static_cast<float>(v))); }

std::string num(double v) {
    char b[32];
    if (std::fabs(v - std::round(v)) < 1e-9 && std::fabs(v) < 1e15) {
        std::snprintf(b, sizeof b, "%lld", static_cast<long long>(std::llround(v)));
    } else {
        std::snprintf(b, sizeof b, "%.1f", v);
    }
    return b;
}

std::string strArray(const std::vector<std::string>& v) {
    std::string s = "[";
    for (size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + json::quote(v[i]);
    return s + "]";
}

}  // namespace

FrontSession::FrontSession(FrontConfig cfg, Playout& playout) : cfg_(std::move(cfg)), playout_(playout) {
    face_.style = cfg_.defaultStyle;
}

void FrontSession::send(std::string j) { out_.push_back(std::move(j)); }

void FrontSession::connected(uint64_t) {
    linked_ = true;
    welcomed_ = false;
    micOn_ = false;
    micSeq_ = 0;
    out_.clear();
    std::string h = "{\"type\":\"hello\",\"proto\":1,\"role\":\"front\",\"device\":" + json::quote(cfg_.device) +
                    ",\"fw\":" + json::quote(cfg_.fw);
    if (!cfg_.token.empty()) h += ",\"token\":" + json::quote(cfg_.token);
    h += ",\"board\":" + json::quote(cfg_.board);
    h += ",\"display\":{\"w\":" + num(cfg_.display.width) + ",\"h\":" + num(cfg_.display.height) +
         ",\"shape\":\"" + (cfg_.display.shape == hal::DisplayShape::Round ? "round" : "rect") +
         "\",\"styles\":" + strArray(cfg_.styles) + "}";
    h += ",\"audio\":{\"rate\":" + num(cfg_.sampleRate) + ",\"format\":\"pcm16le\",\"frame_ms\":20,\"full_duplex\":" +
         (cfg_.fullDuplex ? "true" : "false") + ",\"codecs\":[\"pcm16le\"]}";
    h += ",\"caps\":" + strArray(cfg_.caps) + "}";
    send(std::move(h));
    statusSent_ = false;  // the first tick after hello reports status
    setLocalState(LocalState::Linked);
}

void FrontSession::stopEverything() {
    playout_.flush();
    MotorCommand all;
    all.id = "*";
    all.off = true;
    motors_.push_back(all);
}

void FrontSession::disconnected(uint64_t) {
    const bool was = linked_;
    linked_ = false;
    welcomed_ = false;
    micOn_ = false;
    out_.clear();
    if (was) stopEverything();
    face_.pageShown = false;
    face_.caption.clear();
    face_.scene = core::DisplayScene{};
    if (local_ == LocalState::Linked) setLocalState(LocalState::LookingForLaptop);
}

void FrontSession::setLocalState(LocalState s, const std::string& line) {
    local_ = s;
    localLine_ = line;
}

void FrontSession::receiveText(const std::string& text, uint64_t now) {
    json::Value m;
    if (!json::parse(text, m) || !m.isObject() || !m["type"].isString()) {
        ++badMessages_;
        return;
    }
    const std::string type = m["type"].str();
    if (type == "welcome") {
        welcomed_ = true;
        lastError_.clear();
        laptopName_ = m.getString("name", laptopName_);
    } else if (type == "error") {
        lastError_ = m.getString("code", "error");
    } else if (type == "ping") {
        const json::Value& t = m["t"];
        send("{\"type\":\"pong\",\"t\":" + (t.isNumber() ? num(t.num()) : std::string("0")) +
             ",\"dt\":" + num(static_cast<double>(now)) + "}");
        if (m["rtt"].isNumber()) rttMs_ = static_cast<uint64_t>(std::max(0.0, m["rtt"].num()));
    } else if (type == "mic") {
        const bool on = m["on"].isBool() && m["on"].boolean();
        if (on && !micOn_) micFirst_ = true;
        micOn_ = on;
    } else if (type == "speaker") {
        const std::string op = m.getString("op");
        if (op == "start") playout_.start();
        else if (op == "stop") playout_.flush();
    } else if (type == "volume") {
        if (m["percent"].isNumber()) volume_ = static_cast<int>(clampf(m["percent"].num(), 0, cfg_.maxVolume));
    } else if (type == "eye") {
        FaceState& f = face_;
        if (m["style"].isString()) {
            std::string s = m["style"].str();
            if (s == "minion") s = "eye";  // alias from the first spec draft
            f.style = std::find(cfg_.styles.begin(), cfg_.styles.end(), s) != cfg_.styles.end() ? s : cfg_.defaultStyle;
        }
        if (m["expression"].isString()) parseExpression(m["expression"].str(), f.expression);
        if (m["mood"].isString()) core::parseMood(m["mood"].str(), f.mood);
        if (m["mood_level"].isNumber()) f.moodLevel = clampf(m["mood_level"].num(), 0, 1);
        const json::Value& look = m["look"];
        if (look.isObject()) {
            f.hasLook = true;
            f.lookX = clampf(look["x"].isNumber() ? look["x"].num() : 0, -1, 1);
            f.lookY = clampf(look["y"].isNumber() ? look["y"].num() : 0, -1, 1);
        } else if (m.fields().count("look")) {
            f.hasLook = false;  // "look": null gives the gaze back to the device
        }
        if (m["accent"].isString()) f.hasAccent = parseRgb(m["accent"].str(), f.accentRgb);
        else if (m.fields().count("accent")) f.hasAccent = false;
        if (m["dim"].isBool()) f.dim = m["dim"].boolean();
        if (m["muted"].isBool()) f.muted = m["muted"].boolean();
        if (m["brightness"].isNumber()) f.brightness = static_cast<int>(clampf(m["brightness"].num(), 0, 100));
        if (m["mode"].isString()) f.panelOff = m["mode"].str() == "off";
        if (f.pageShown && f.pageUntilMs == 0) f.pageShown = false;
    } else if (type == "scene") {
        core::DisplayScene sc;
        if (!parseSceneKind(m.getString("kind", "eyes"), sc.kind)) sc.kind = core::SceneKind::Eyes;
        sc.text = m.getString("text");
        if (m["number"].isNumber()) sc.number = static_cast<int>(m["number"].num());
        if (m["rgb"].isString()) parseRgb(m["rgb"].str(), sc.rgb);
        face_.scene = sc;
        if (face_.pageShown && face_.pageUntilMs == 0) face_.pageShown = false;
    } else if (type == "caption") {
        face_.caption = m.getString("text");
    } else if (type == "sysinfo") {
        std::vector<std::string> lines;
        for (const auto& l : m["lines"].items())
            if (l.isString() && lines.size() < 8) lines.push_back(l.str());
        const uint64_t ms = m["ms"].isNumber() ? static_cast<uint64_t>(std::max(0.0, m["ms"].num())) : 0;
        showPage(m.getString("title"), lines, ms ? now + ms : 0);
    } else if (type == "text") {
        // A big text page with no title (spec: text {text, ms}).
        const uint64_t ms = m["ms"].isNumber() ? static_cast<uint64_t>(std::max(0.0, m["ms"].num())) : 0;
        showPage("", {m.getString("text")}, ms ? now + ms : 0);
    } else if (type == "motor") {
        MotorCommand c;
        c.id = m.getString("id", "ear");
        c.off = m["off"].isBool() && m["off"].boolean();
        if (m["deg"].isNumber()) c.degrees = clampf(m["deg"].num(), 0, 180);
        else if (!c.off) return;  // nothing to do
        if (m["ms"].isNumber()) c.ms = static_cast<uint32_t>(clampf(m["ms"].num(), 0, 10000));
        motors_.push_back(c);
    } else if (type == "led") {
        LedCommand c;
        c.id = m.getString("id");
        if (m["rgb"].isString()) parseRgb(m["rgb"].str(), c.rgb);
        if (m["ms"].isNumber()) c.ms = static_cast<uint32_t>(clampf(m["ms"].num(), 0, 10000));
        leds_.push_back(c);
    }
    // Unknown types are ignored (forward compatible).
}

void FrontSession::receiveBinary(const uint8_t* data, size_t len, uint64_t) {
    AudioHeader h;
    if (!readHeader(data, len, h) || h.kind != kAudioKindPcm16) return;
    const size_t n = (len - 4) / 2;
    // Payload is little-endian PCM16; copy so alignment does not matter.
    std::vector<int16_t> pcm(n);
    for (size_t i = 0; i < n; ++i)
        pcm[i] = static_cast<int16_t>(data[4 + 2 * i] | (data[5 + 2 * i] << 8));
    if ((h.flags & kFlagFirst) && !playout_.stats().active) playout_.start();
    playout_.push(pcm.data(), n, (h.flags & kFlagLast) != 0);
}

void FrontSession::input(Input kind, uint64_t now) {
    if (kind == Input::Stop) stopEverything();  // the reflex comes first
    if (kind == Input::MuteOn) localMute_ = true;
    if (kind == Input::MuteOff) localMute_ = false;
    if (!linked_) return;
    send(std::string("{\"type\":\"input\",\"kind\":\"") + toString(kind) + "\",\"t\":" + num(static_cast<double>(now)) +
         "}");
}

void FrontSession::showPage(const std::string& title, const std::vector<std::string>& lines, uint64_t untilMs) {
    face_.pageTitle = title;
    face_.pageLines = lines;
    face_.pageShown = true;
    face_.pageUntilMs = untilMs;
}

void FrontSession::sendStatus(uint64_t now, const Readings& r) {
    std::string s = "{\"type\":\"status\"";
    if (r.battery >= 0) s += ",\"battery\":" + num(r.battery) + ",\"charging\":" + (r.charging ? "true" : "false");
    if (r.tempC > -273.0f) s += ",\"temp_c\":" + num(std::round(r.tempC * 10.0) / 10.0);
    if (r.rssi != 0) s += ",\"rssi\":" + num(r.rssi);
    if (r.heapKb >= 0) s += ",\"heap_kb\":" + num(r.heapKb);
    if (r.psramKb >= 0) s += ",\"psram_kb\":" + num(r.psramKb);
    send(s + "}");
    lastStatusMs_ = now;
    lastReadings_ = r;
    statusSent_ = true;
}

void FrontSession::tick(uint64_t now, const Readings& r) {
    if (face_.pageShown && face_.pageUntilMs && now >= face_.pageUntilMs) face_.pageShown = false;
    if (!linked_) return;

    // status: every statusEveryMs, and on a change that matters.
    const bool changed = r.charging != lastReadings_.charging || std::abs(r.battery - lastReadings_.battery) >= 5 ||
                         std::abs(r.rssi - lastReadings_.rssi) >= 8 || std::fabs(r.tempC - lastReadings_.tempC) >= 2.0f;
    if (!statusSent_ || changed || now - lastStatusMs_ >= cfg_.statusEveryMs) sendStatus(now, r);

    // speaker_status: every 100 ms while a stream is open, once when it drains.
    const PlayoutStats ps = playout_.stats();
    const bool due = now - lastSpeakerStatusMs_ >= cfg_.speakerStatusEveryMs;
    if ((ps.active && due) || (!ps.active && speakerWasActive_)) {
        send("{\"type\":\"speaker_status\",\"queued_ms\":" + num(ps.queuedMs) + ",\"played_frames\":" +
             num(ps.playedFrames) + ",\"underruns\":" + num(ps.underruns) + ",\"dropped\":" + num(ps.dropped) + "}");
        lastSpeakerStatusMs_ = now;
    }
    speakerWasActive_ = ps.active;
}

bool FrontSession::nextText(std::string& out) {
    if (out_.empty()) return false;
    out = std::move(out_.front());
    out_.pop_front();
    return true;
}

bool FrontSession::nextMotor(MotorCommand& out) {
    if (motors_.empty()) return false;
    out = motors_.front();
    motors_.pop_front();
    return true;
}

bool FrontSession::nextLed(LedCommand& out) {
    if (leds_.empty()) return false;
    out = leds_.front();
    leds_.pop_front();
    return true;
}

int FrontSession::takeVolume() {
    const int v = volume_;
    volume_ = -1;
    return v;
}

std::vector<uint8_t> FrontSession::micFrame(const int16_t* pcm, size_t n) {
    if (!micWanted() || n == 0) return {};
    n = std::min<size_t>(n, kAudioFrameSamples);
    std::vector<uint8_t> f(4 + 2 * n);
    AudioHeader h;
    h.flags = micFirst_ ? kFlagFirst : 0;
    h.seq = micSeq_++;
    micFirst_ = false;
    writeHeader(h, f.data());
    for (size_t i = 0; i < n; ++i) {
        const uint16_t v = static_cast<uint16_t>(pcm[i]);
        f[4 + 2 * i] = static_cast<uint8_t>(v & 0xFF);
        f[5 + 2 * i] = static_cast<uint8_t>(v >> 8);
    }
    ++micFrames_;
    return f;
}

uint32_t Backoff::next(uint32_t random) {
    static const uint32_t steps[] = {500, 1000, 2000, 4000, 8000};
    const uint32_t base = steps[std::min(step_, 4)];
    if (step_ < 4) ++step_;
    // +-20 %: base * (0.8 .. 1.2)
    return base * 8 / 10 + static_cast<uint32_t>((static_cast<uint64_t>(random % 1001) * base * 4) / 10000);
}

}  // namespace toy::front
