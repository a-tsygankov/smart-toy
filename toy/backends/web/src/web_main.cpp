// toy-web: the toy core and the local brain built to WebAssembly (ADR 0004).
//
// The page (web/public/app.js) owns the canvas, sound, buttons and speech
// recognition; this file owns the toy. It reuses the simulator's HAL board
// (sim_board.hpp, plain C++) with two web pieces:
//  - storage: an in-memory map the page fills from the reviewer's own blobs
//    in D1 before start, and every write goes back as an event, so each
//    reviewer has their own profile, memories and marks online;
//  - the LLM: the brain's HttpClient becomes a synchronous XMLHttpRequest to
//    the Worker's /api/llm proxy, which adds the keys. It runs on the brain's
//    std::async thread (a pthread, i.e. a Web Worker), so the page never blocks.
//
// The page polls events (what was said, storage writes, lines to speak) with
// toy_take_events() as one JSON array.
#include <emscripten/emscripten.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "sim_board.hpp"
#include "../../shared/trumbo_rig.hpp"
#include "toy/brain/feedback.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/llm.hpp"
#include "toy/brain/speech.hpp"
#include "toy/bridge/local_brain_link.hpp"
#include "toy/core/toy_core.hpp"

using namespace toy;

// ------------------------------------------------------------------ JS side
// Synchronous HTTP from a pthread (a Web Worker, where sync XHR is allowed).
// Every provider URL goes to the Worker's proxy; the Worker checks the host
// and adds the key. Returns the status (0 on a network error) and the body.
EM_JS(int, web_http_sync, (const char* method, const char* url, const char* body, int timeoutMs, char** outBody), {
    const target = UTF8ToString(url);
    const xhr = new XMLHttpRequest();
    let status = 0;
    let text = "";
    try {
        xhr.open(UTF8ToString(method), self.location.origin + "/api/llm?url=" + encodeURIComponent(target), false);
        if (timeoutMs > 0 && typeof window === "undefined") xhr.timeout = timeoutMs;
        xhr.setRequestHeader("Content-Type", "application/json");
        xhr.send(body ? UTF8ToString(body) : null);
        status = xhr.status;
        text = xhr.responseText || "";
    } catch (e) {
        status = 0;
        text = String(e);
    }
    HEAP32[outBody >> 2] = stringToNewUTF8(text);
    return status;
});

namespace {

std::mutex gEventsMutex;
std::string gEvents;  // JSON objects separated by commas

std::string jsonEscape(const std::string& s) {
    std::string o;
    o.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    o += buf;
                } else {
                    o += static_cast<char>(c);
                }
        }
    }
    return o;
}

void pushEvent(const std::string& json) {
    std::lock_guard<std::mutex> lock(gEventsMutex);
    if (!gEvents.empty()) gEvents += ",";
    gEvents += json;
}

void event(const char* type, const std::string& a, const std::string& b = "") {
    pushEvent(std::string("{\"type\":\"") + type + "\",\"a\":\"" + jsonEscape(a) + "\",\"b\":\"" + jsonEscape(b) + "\"}");
}

std::string base64(const std::vector<uint8_t>& v) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    size_t i = 0;
    for (; i + 2 < v.size(); i += 3) {
        const uint32_t n = (v[i] << 16) | (v[i + 1] << 8) | v[i + 2];
        o += t[n >> 18];
        o += t[(n >> 12) & 63];
        o += t[(n >> 6) & 63];
        o += t[n & 63];
    }
    if (i + 1 == v.size()) {
        const uint32_t n = v[i] << 16;
        o += t[n >> 18];
        o += t[(n >> 12) & 63];
        o += "==";
    } else if (i + 2 == v.size()) {
        const uint32_t n = (v[i] << 16) | (v[i + 1] << 8);
        o += t[n >> 18];
        o += t[(n >> 12) & 63];
        o += t[(n >> 6) & 63];
        o += "=";
    }
    return o;
}

// The reviewer's blobs: filled by the page before start, written back by events.
class WebStorage : public hal::Storage {
public:
    bool put(const std::string& key, const std::vector<uint8_t>& value) override {
        mem_[key] = value;
        // Only the brain's blobs go to the server; the core's turn counter stays here.
        if (key.rfind("brain.", 0) == 0) event("store", key, base64(value));
        return true;
    }
    bool get(const std::string& key, std::vector<uint8_t>& out) override {
        auto it = mem_.find(key);
        if (it == mem_.end()) return false;
        out = it->second;
        return true;
    }
    bool remove(const std::string& key) override {
        mem_.erase(key);
        if (key.rfind("brain.", 0) == 0) event("remove", key);
        return true;
    }
    void preload(const std::string& key, std::vector<uint8_t> value) { mem_[key] = std::move(value); }

private:
    std::map<std::string, std::vector<uint8_t>> mem_;
};

// The last few LLM exchanges, kept so a reviewer's comment can carry the exact
// request (prompt) and response behind a questionable line. No keys pass
// through here: the Worker adds them.
struct LlmExchange {
    std::string at;  // ISO time the request started
    std::string method, url, request, response, error;
    int status = 0;
    long ms = 0;
};

std::string isoNow() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    const long msPart = static_cast<long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
    std::tm tm{};
    gmtime_r(&t, &tm);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%S", &tm);
    char out[40];
    std::snprintf(out, sizeof out, "%s.%03ldZ", buf, msPart);
    return out;
}

std::string clip(const std::string& s, size_t max) {
    return s.size() <= max ? s : s.substr(0, max) + "…[" + std::to_string(s.size() - max) + " more bytes]";
}

class WebHttpClient : public brain::HttpClient {
public:
    static constexpr size_t kKeep = 8;
    static constexpr size_t kMaxBody = 12 * 1024;

    brain::HttpResponse request(const std::string& method, const std::string& url, const Headers&,
                                const std::string& body, int timeoutMs) override {
        LlmExchange x;
        x.at = isoNow();
        x.method = method;
        x.url = url;
        x.request = clip(body, kMaxBody);
        const auto t0 = std::chrono::steady_clock::now();
        char* out = nullptr;
        brain::HttpResponse r;
        r.status = web_http_sync(method.c_str(), url.c_str(), body.empty() ? nullptr : body.c_str(), timeoutMs, &out);
        if (out) {
            if (r.status == 0) r.error = out;
            else r.body = out;
            std::free(out);
        }
        x.ms = static_cast<long>(
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
        x.status = r.status;
        x.response = clip(r.body, kMaxBody);
        x.error = r.error;
        // Model lists (GET) are noise for a reviewer's comment.
        if (method != "GET") {
            std::lock_guard<std::mutex> lock(mutex_);
            trace_.push_back(std::move(x));
            if (trace_.size() > kKeep) trace_.erase(trace_.begin());
        }
        return r;
    }

    // Newest last, as a JSON array.
    std::string traceJson() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::string o = "[";
        for (size_t i = 0; i < trace_.size(); ++i) {
            const auto& x = trace_[i];
            if (i) o += ",";
            o += "{\"at\":\"" + x.at + "\",\"method\":\"" + jsonEscape(x.method) + "\",\"url\":\"" +
                 jsonEscape(x.url) + "\",\"status\":" + std::to_string(x.status) + ",\"ms\":" + std::to_string(x.ms) +
                 ",\"request\":\"" + jsonEscape(x.request) + "\",\"response\":\"" + jsonEscape(x.response) +
                 "\",\"error\":\"" + jsonEscape(x.error) + "\"}";
        }
        return o + "]";
    }

private:
    mutable std::mutex mutex_;
    std::vector<LlmExchange> trace_;
};

// The voice: the browser speaks the line (speechSynthesis) and the toy gets a
// babble track of about the same length, so the mouth moves while it talks.
// The page mutes the babble unless the reviewer picks it as the voice.
class WebVoice : public brain::Voice {
public:
    const char* name() const override { return "browser"; }
    void start(const std::string& text, brain::Lang lang, uint32_t sampleRate) override {
        babble_.start(text, lang, sampleRate);
        event("say", text, brain::toString(lang));
    }
    bool poll(std::vector<int16_t>& pcm) override { return babble_.poll(pcm); }
    void cancel() override {
        babble_.cancel();
        event("hush", "");
    }

private:
    brain::BabbleVoice babble_;
};

std::string today() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    char buf[16];
    std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
    return buf;
}

class TypedRecognizer : public brain::Recognizer {
public:
    explicit TypedRecognizer(sim::SimBoard& b) : b_(b) {}
    const char* name() const override { return "browser"; }
    std::string transcribe(const std::vector<int16_t>&, uint32_t, brain::Lang) override {
        if (b_.childSays.empty()) return "";
        std::string s = b_.childSays.front();
        b_.childSays.pop_front();
        return s;
    }

private:
    sim::SimBoard& b_;
};

struct Toy {
    sim::SimBoard sim;
    WebStorage storage;
    hal::Board board;
    bridge::HalProfileStore profileStore;
    bridge::HalProfileStore feedbackStore;
    brain::FeedbackBook feedback;
    brain::IntroductionScenario scenario;
    TypedRecognizer recognizer;
    WebVoice voice;
    WebHttpClient http;
    std::unique_ptr<brain::LlmChain> llm;
    bridge::LocalBrainLink link;
    core::ToyCore core;
    std::vector<uint8_t> rgba;
    uint64_t lastFrames = ~0ull;
    uint64_t releaseAt = 0;

    Toy(const sim::SimConfig& cfg, brain::Lang lang)
        : sim(cfg),
          board{sim.clock, storage, sim.transport, sim.mic, sim.speaker, sim.eyes, sim.inputs, sim.motor, sim.camera, sim.power},
          profileStore(storage),
          feedbackStore(storage, "brain.feedback"),
          scenario(profileStore, lang),
          recognizer(sim),
          link(scenario, recognizer, voice, cfg.sampleRate,
               [](const char* who, const std::string& text) {
                   // The toy's own lines come from the said hook below, with their id.
                   if (std::string(who) != "toy") event("log", who, text);
               }),
          core(board, {}, &link) {
        // Each toy line carries its id and source, so the page can mark or
        // comment on any recent line, not only the last one.
        link.setOnSaid([](const bridge::SaidRecord& r) {
            pushEvent(std::string("{\"type\":\"log\",\"a\":\"toy\",\"b\":\"") + jsonEscape(r.said.text) +
                      "\",\"id\":" + std::to_string(r.id) + ",\"source\":\"" + jsonEscape(r.said.source) +
                      "\",\"band\":\"" + jsonEscape(r.band) + "\"}");
        });
    }
};

std::unique_ptr<Toy> gToy;
WebStorage* gPreload = nullptr;  // blobs handed over before start
std::vector<std::pair<std::string, std::vector<uint8_t>>> gPending;

// A grown-up's mark on one of the toy's recent lines (id from the "log"
// event; 0 = the last line). Reason id as in feedback.hpp. The scope follows
// the reason (ADR 0003): family-wide, or the child who heard the line then.
std::string markLine(uint32_t id, const char* reason, const char* note, const char* better) {
    if (!gToy) return "not started";
    Toy& t = *gToy;
    brain::MarkReason r;
    if (!brain::parseMarkReason(reason ? reason : "", r)) return "unknown reason";
    if (!id) id = t.link.lastSaidId();
    const bridge::SaidRecord* rec = t.link.said(id);
    if (!rec) return id ? "that line is too old to mark" : "the toy has not said anything yet";
    const auto n = t.feedback.mark(rec->said, r, rec->child, note ? note : "", better ? better : "", rec->band, today());
    if (!n) return "the toy has not said anything yet";
    t.feedbackStore.save(t.feedback.serialize());
    return std::string("Marked ") + brain::describe(r) + (n->child.empty() ? " for the family" : " for " + n->child) +
           ": \"" + n->line + "\"";
}

char* dupString(const std::string& s) {
    char* p = static_cast<char*>(std::malloc(s.size() + 1));
    std::memcpy(p, s.c_str(), s.size() + 1);
    return p;  // the page frees it
}

}  // namespace

extern "C" {

// Before toy_start: one of the reviewer's saved blobs.
EMSCRIPTEN_KEEPALIVE void toy_preload(const char* key, const uint8_t* data, int len) {
    gPending.emplace_back(key, std::vector<uint8_t>(data, data + len));
}

// providers: comma-separated names the Worker holds keys for ("cloudflare,groq").
EMSCRIPTEN_KEEPALIVE int toy_start(const char* lang, int width, int height, int round, const char* providers,
                                   unsigned seed) {
    (void)gPreload;
    sim::SimConfig cfg;
    cfg.display.width = static_cast<uint16_t>(width);
    cfg.display.height = static_cast<uint16_t>(height);
    cfg.display.shape = round ? hal::DisplayShape::Round : hal::DisplayShape::Rectangle;
    cfg.sampleRate = 16000;
    brain::Lang l = brain::Lang::Ru;
    brain::parseLang(lang, l);
    gToy = std::make_unique<Toy>(cfg, l);
    Toy& t = *gToy;
    for (auto& [k, v] : gPending) t.storage.preload(k, std::move(v));
    gPending.clear();
    {
        std::string text;
        if (t.feedbackStore.load(text)) t.feedback = brain::FeedbackBook::parse(text);
    }
    t.scenario.setFeedback(&t.feedback);
    t.scenario.setToday(today());
    t.scenario.setSeed(seed);

    // The keys live in the Worker; the brain only needs to know which
    // providers to try. Any non-empty value turns a provider on.
    const std::string list = std::string(",") + (providers ? providers : "") + ",";
    auto has = [&list](const char* p) { return list.find(std::string(",") + p + ",") != std::string::npos; };
    auto secret = [&has](const std::string& k) -> std::string {
        if (k == "GROQ_API_KEY") return has("groq") ? "proxy" : "";
        if (k == "OPENROUTER_API_KEY") return has("openrouter") ? "proxy" : "";
        if (k == "GEMINI_API_KEY") return has("gemini") ? "proxy" : "";
        if (k == "CLOUDFLARE_AI_TOKEN" || k == "CLOUDFLARE_ACCOUNT_ID") return has("cloudflare") ? "proxy" : "";
        return "";
    };
    auto chain = brain::knownProviders(secret, {});
    if (!chain.empty()) {
        t.llm = std::make_unique<brain::LlmChain>(t.http, std::move(chain),
                                                  [](const std::string& line) { event("log", "llm", line); });
        t.link.setUnderstander(t.llm.get());
    }
    t.link.setAsyncRecognition(true);
    t.core.begin();
    return t.llm ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void toy_tick() {
    if (!gToy) return;
    Toy& t = *gToy;
    const uint64_t now = t.sim.clock.nowMs();
    // Typed or recognised words: hold the squeeze a moment, then let go.
    if (t.releaseAt && now >= t.releaseAt) {
        t.releaseAt = 0;
        t.sim.press(hal::InputKind::SqueezeUp);
    }
    // The browser recogniser gives words, not audio: the core still wants a
    // capture of at least minCaptureMs, so feed silence while it listens.
    if (t.sim.mic.started()) {
        static int16_t silence[320] = {};
        t.sim.mic.feed(silence, 160);
    }
    t.core.tick();
}

// Input kinds as in hal.hpp: 0 squeeze down, 1 squeeze up, 2 stop, 3 mute on,
// 4 mute off, 5 shutter closed, 6 shutter open, 7 tap, 8 long press, 9 shake,
// 10 picked up.
EMSCRIPTEN_KEEPALIVE void toy_press(int kind) {
    if (gToy) gToy->sim.press(static_cast<hal::InputKind>(kind));
}

// The child's words for the next turn. hold=1: squeeze now and let go shortly
// (typed words); hold=0: the page already holds the squeeze (speech).
EMSCRIPTEN_KEEPALIVE void toy_child_says(const char* text, int hold) {
    if (!gToy) return;
    Toy& t = *gToy;
    t.sim.childSays.push_back(text ? text : "");
    if (hold) {
        t.sim.press(hal::InputKind::SqueezeDown);
        t.releaseAt = t.sim.clock.nowMs() + 600;
    }
}

EMSCRIPTEN_KEEPALIVE void toy_set_power(int battery, int temperature, int charging) {
    if (!gToy) return;
    auto& s = gToy->sim.power.state();
    s.batteryPercent = static_cast<uint8_t>(std::clamp(battery, 0, 100));
    s.temperatureC = static_cast<float>(temperature);
    s.charging = charging != 0;
}

EMSCRIPTEN_KEEPALIVE void toy_set_display(int width, int height, int round) {
    if (!gToy) return;
    gToy->sim.eyes.setInfo({static_cast<uint16_t>(width), static_cast<uint16_t>(height),
                            round ? hal::DisplayShape::Round : hal::DisplayShape::Rectangle});
}

// The newest frame as RGBA, or null when nothing changed since the last call.
EMSCRIPTEN_KEEPALIVE const uint8_t* toy_frame() {
    if (!gToy) return nullptr;
    Toy& t = *gToy;
    if (t.sim.eyes.frames() == t.lastFrames) return nullptr;
    t.lastFrames = t.sim.eyes.frames();
    const auto& f = t.sim.eyes.frame();
    const unsigned bright = t.sim.eyes.brightness();
    t.rgba.resize(f.size() * 4);
    for (size_t i = 0; i < f.size(); ++i) {
        const uint16_t p = f[i];
        const unsigned r = ((p >> 11) & 31) * 255 / 31, g = ((p >> 5) & 63) * 255 / 63, b = (p & 31) * 255 / 31;
        t.rgba[i * 4 + 0] = static_cast<uint8_t>(r * bright / 100);
        t.rgba[i * 4 + 1] = static_cast<uint8_t>(g * bright / 100);
        t.rgba[i * 4 + 2] = static_cast<uint8_t>(b * bright / 100);
        t.rgba[i * 4 + 3] = 255;
    }
    return t.rgba.data();
}
EMSCRIPTEN_KEEPALIVE int toy_frame_width() { return gToy ? gToy->sim.eyes.frameWidth() : 0; }
EMSCRIPTEN_KEEPALIVE int toy_frame_height() { return gToy ? gToy->sim.eyes.frameHeight() : 0; }

// Speaker samples (16 kHz PCM16) for the page to play; out holds max samples.
EMSCRIPTEN_KEEPALIVE int toy_drain_audio(int16_t* out, int max) {
    if (!gToy) return 0;
    return static_cast<int>(gToy->sim.speaker.drain(out, static_cast<size_t>(max)));
}
// The page tells the toy how much it still has to play (for the mouth).
EMSCRIPTEN_KEEPALIVE void toy_audio_pending(int samples) {
    if (gToy) gToy->sim.speaker.setDevicePending(static_cast<size_t>(std::max(0, samples)));
}
EMSCRIPTEN_KEEPALIVE unsigned toy_speaker_stops() { return gToy ? static_cast<unsigned>(gToy->sim.speaker.stopCount()) : 0; }

// Everything that happened since the last call, as a JSON array.
EMSCRIPTEN_KEEPALIVE char* toy_take_events() {
    std::string out;
    {
        std::lock_guard<std::mutex> lock(gEventsMutex);
        out = "[" + gEvents + "]";
        gEvents.clear();
    }
    char* p = static_cast<char*>(std::malloc(out.size() + 1));
    std::memcpy(p, out.c_str(), out.size() + 1);
    return p;  // the page frees it
}

// State for the panel, as JSON.
EMSCRIPTEN_KEEPALIVE char* toy_status() {
    std::string s = "{}";
    if (gToy) {
        Toy& t = *gToy;
        const auto& c = t.core.status();
        const auto& p = t.scenario.profile();
        s = std::string("{\"mode\":\"") + core::toString(c.mode) + "\",\"caption\":\"" + jsonEscape(c.caption) +
            "\",\"step\":\"" + brain::toString(t.scenario.step()) + "\",\"lang\":\"" + brain::toString(t.scenario.lang()) +
            "\",\"child\":\"" + jsonEscape(p.childName) + "\",\"toy\":\"" + jsonEscape(p.toyName) +
            "\",\"age\":" + std::to_string(p.age) + ",\"colour\":\"" + jsonEscape(p.colourId) + "\",\"animal\":\"" +
            jsonEscape(p.animal) + "\",\"memories\":" + std::to_string(p.memories.size()) + ",\"band\":\"" +
            brain::toString(t.scenario.band()) + "\",\"marks\":" + std::to_string(t.feedback.notes().size()) +
            ",\"muted\":" + (c.muted ? "true" : "false") + ",\"turns\":" + std::to_string(c.turns) +
            ",\"lastSaid\":\"" + jsonEscape(t.link.lastSaid().text) + "\",\"lastSource\":\"" +
            jsonEscape(t.link.lastSaid().source) + "\"}";
    }
    char* p = static_cast<char*>(std::malloc(s.size() + 1));
    std::memcpy(p, s.c_str(), s.size() + 1);
    return p;
}

// Shared simulator-only character mesh, consumed synchronously by Canvas.
static companion3d::Mesh companionMesh;
static companion3d::Raster companionRaster;
static int companionTouch=0;
static float companionTouchAt=0;
// An ear was touched: 1 or -1 for the ear at the model's +x or -x side.
EMSCRIPTEN_KEEPALIVE void toy_companion_touch(int side,float time) { companionTouch=std::clamp(side,-1,1); companionTouchAt=time; }
static companion3d::State companionState(int character,int material,int quality,float time,float rotation,int reduced,int preview,int action) {
    companion3d::State s;
    s.character=character; s.action=std::clamp(action,0,8); s.material=material; s.quality=quality; s.time=time; s.rotation=rotation; s.reduced=reduced!=0;
    if(gToy) {
        const auto& c=gToy->core.status();
        s.mouth=c.mouthOpen; s.mood=c.faceMoodLevel; s.emotion=static_cast<int>(c.faceMood);
        s.bit=static_cast<int>(c.bit); s.bitPhase=c.bitPhase; s.awaiting=c.awaitingAnswer; s.hearing=c.hearLevel; s.beat=c.songBeat;
        s.listening=c.mode==core::Mode::Listening; s.thinking=c.mode==core::Mode::Thinking;
        s.speaking=c.mode==core::Mode::Speaking; s.resting=c.mode==core::Mode::Resting;
    }
    if(preview>0) { s.bit=0; s.beat=preview==11?time*1.6f:-1.f; s.hearing=std::max(0.f,std::sin(time*2.2f))*(.6f+.4f*std::sin(time*17)); s.awaiting=false; s.listening=preview==1; s.thinking=preview==2; s.speaking=preview==3||preview==11; s.resting=preview==4; s.mouth=preview==11?.2f+.5f*std::abs(std::sin(time*5.f)):s.speaking?.7f:0.f; s.mood=preview>=5&&preview<=10?1.f:0.f; s.emotion=preview==5?1:preview==6?2:preview==7?4:preview==8?3:preview==9?5:preview==10?7:0; }
    if(companionTouch&&time-companionTouchAt>=0&&time-companionTouchAt<1.2f) { s.touch=companionTouch; s.touchAge=time-companionTouchAt; }
    return s;
}
EMSCRIPTEN_KEEPALIVE const float* toy_companion_mesh(int character,int material,int quality,float time,float rotation,int reduced,int preview,int action) {
    companionMesh.build(companionState(character,material,quality,time,rotation,reduced,preview,action));
    companionRaster.draw(companionMesh,quality?480:360);
    return reinterpret_cast<const float*>(companionRaster.pixels.data());
}
// Trumbo for the page's graphics chip (public/fur.js). toy_trumbo_rig gives his
// mesh once: 6 counts, 4 ear bones, then 5 addresses. toy_trumbo_pose gives a
// frame: 12 numbers a bone, 8 for the ears, 4 for the coat's mood, 10 colours.
// It also moves the folds of the mouth inside the mesh.
static companion3d::TrumboRig trumboRig;
static std::vector<float> trumboFrame;
EMSCRIPTEN_KEEPALIVE const float* toy_trumbo_pose(int material,float time,float rotation,int reduced,int preview,int action,float petted) {
    auto s=companionState(0,material,0,time,rotation,reduced,preview,action);
    s.petted=petted;
    trumboRig.pose(s);
    const auto& p=trumboRig.posed();
    trumboFrame.clear();
    for(const auto& b:trumboRig.bones) for(auto v:{b.x,b.y,b.z,b.at}) trumboFrame.insert(trumboFrame.end(),{v.x,v.y,v.z});
    trumboFrame.insert(trumboFrame.end(),trumboRig.ears.begin(),trumboRig.ears.end());
    trumboFrame.insert(trumboFrame.end(),{p.puff,p.droop,p.ripple,p.tremble});
    for(const auto& c:p.palette) trumboFrame.insert(trumboFrame.end(),{c.r,c.g,c.b});
    return trumboFrame.data();
}
EMSCRIPTEN_KEEPALIVE const int32_t* toy_trumbo_rig() {
    using namespace companion3d::trumbo_rig;
    static std::array<int32_t,15> out;
    const auto& r=trumboRig;
    if(r.tag.empty()) toy_trumbo_pose(0,0,0,1,0,0,0);
    auto address=[](const auto& v){return static_cast<int32_t>(reinterpret_cast<intptr_t>(v.data()));};
    out={int(r.tag.size()/4),int(r.solid.size()),int(r.coat.size()),r.boneCount,r.foldStart,r.foldCount,
         b_ear_r,b_ear_pad_r,b_ear_l,b_ear_pad_l,address(r.pos),address(r.nor),address(r.tag),address(r.solid),address(r.coat)};
    return out.data();
}
EMSCRIPTEN_KEEPALIVE int toy_companion_count() { return static_cast<int>(companionMesh.faces.size()); }

EMSCRIPTEN_KEEPALIVE char* toy_mark_line(unsigned id, const char* reason, const char* note, const char* better) {
    return dupString(markLine(id, reason, note, better));
}

// The toy's last line (kept for older pages).
EMSCRIPTEN_KEEPALIVE char* toy_mark(const char* reason, const char* note, const char* better) {
    return dupString(markLine(0, reason, note, better));
}

// The last LLM exchanges (request and response bodies), newest last, for a
// reviewer's comment.
EMSCRIPTEN_KEEPALIVE char* toy_llm_trace() {
    const std::string s = gToy ? gToy->http.traceJson() : "[]";
    char* p = static_cast<char*>(std::malloc(s.size() + 1));
    std::memcpy(p, s.c_str(), s.size() + 1);
    return p;
}

EMSCRIPTEN_KEEPALIVE int toy_set_band(const char* band) {
    return gToy && gToy->scenario.setBandOverride(band ? band : "") ? 1 : 0;
}

}  // extern "C"

int main() { return 0; }
