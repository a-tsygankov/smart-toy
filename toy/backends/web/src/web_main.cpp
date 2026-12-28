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
//    With the reviewer's own model server the page makes the call instead
//    (Module.ownLlm, web/public/own-llm.js) and that thread waits for it.
//
// The page polls events (what was said, storage writes, lines to speak) with
// toy_take_events() as one JSON array.
//
// The same file also builds without a browser, for the Rust simulator
// (backends/rust, ADR 0016): there the program around the WebAssembly supplies
// HTTP, the microphone, speech recognition and the voice (wasi_host.hpp).
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#include <emscripten/proxying.h>
#include <emscripten/threading.h>
#else
#include "wasi_host.hpp"
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "sim_board.hpp"
#include "../../shared/trumbo_rig.hpp"
#include "toy/brain/feedback.hpp"
#include "toy/brain/handed_voice.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/llm.hpp"
#include "toy/brain/speech.hpp"
#include "toy/brain/voices.hpp"
#include "toy/bridge/diagnostics.hpp"
#include "toy/bridge/local_brain_link.hpp"
#include "toy/bridge/perf_rows.hpp"
#include "toy/bridge/scenario_desk.hpp"
#include "toy/bridge/toy_state.hpp"
#include "toy/core/toy_core.hpp"

using namespace toy;

#ifdef __EMSCRIPTEN__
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

// The reviewer's own server, called by the page's main thread: that is where a
// browser asks for permission to reach the local network. The page knows the
// real address and key; this file knows only a stand-in name, so neither can
// end up in the LLM records that go with a reviewer's comment.
EM_JS(void, web_own_fetch, (void* call, const char* method, const char* path, const char* body, int timeoutMs), {
    const done = (r) => _toy_own_done(call, r.status, stringToNewUTF8(r.text));
    Module["ownLlm"]({ method: UTF8ToString(method), path: UTF8ToString(path), body: body ? UTF8ToString(body) : "", timeoutMs })
        .then(done, (e) => done({ status: 0, text: "the page could not ask" }));
});
#endif  // __EMSCRIPTEN__

namespace {

constexpr const char* kOwnServer = "http://my-server";
#ifndef __EMSCRIPTEN__
constexpr const char* kOllamaServer = "http://my-ollama";  // Ollama on this computer
#endif

#ifdef __EMSCRIPTEN__
struct OwnCall {
    const char* method;
    const char* path;
    const char* body;
    int timeoutMs;
    em_proxying_ctx* ctx = nullptr;
    int status = 0;
    char* text = nullptr;
};

}  // namespace

extern "C" EMSCRIPTEN_KEEPALIVE void toy_own_done(void* call, int status, char* text) {
    auto* c = static_cast<OwnCall*>(call);
    c->status = status;
    c->text = text;
    emscripten_proxy_finish(c->ctx);  // the brain's thread goes on; c is gone after this
}

namespace {
#else
}  // namespace

namespace {
#endif  // __EMSCRIPTEN__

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

void event(const char* type, const std::string& a, const std::string& b = "", const std::string& c = "") {
    pushEvent(std::string("{\"type\":\"") + type + "\",\"a\":\"" + jsonEscape(a) + "\",\"b\":\"" + jsonEscape(b) +
              (c.empty() ? "" : "\",\"c\":\"" + jsonEscape(c)) + "\"}");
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

// HTTPS through the Worker's proxy, which adds the keys. The chain itself keeps
// the last requests and answers for a reviewer's comment (LlmChain::traceJson).
class WebHttpClient : public brain::HttpClient {
public:
    brain::HttpResponse request(const std::string& method, const std::string& url, const Headers&,
                                const std::string& body, int timeoutMs) override {
        char* out = nullptr;
        brain::HttpResponse r;
        const char* sent = body.empty() ? nullptr : body.c_str();
#ifndef __EMSCRIPTEN__
        r.status = host_http(method.c_str(), url.c_str(), sent, timeoutMs, &out, &r.retryAfterSec);
#else
        if (url.rfind(kOwnServer, 0) == 0) {
            OwnCall call{method.c_str(), url.c_str() + std::strlen(kOwnServer), sent, timeoutMs};
            const int ok = emscripten_proxy_sync_with_ctx(
                emscripten_proxy_get_system_queue(), emscripten_main_runtime_thread_id(),
                [](em_proxying_ctx* ctx, void* arg) {
                    auto* c = static_cast<OwnCall*>(arg);
                    c->ctx = ctx;
                    web_own_fetch(c, c->method, c->path, c->body, c->timeoutMs);
                },
                &call);
            if (ok) {
                r.status = call.status;
                out = call.text;
            }
        } else {
            r.status = web_http_sync(method.c_str(), url.c_str(), sent, timeoutMs, &out);
        }
#endif
        if (out) {
            if (r.status == 0) r.error = out;
            else r.body = out;
            std::free(out);
        }
        return r;
    }
};

#ifdef __EMSCRIPTEN__
// toy_hand_voice. Kept outside the toy: the page chooses before toy_start,
// which already says a line.
bool gHandVoice = false;

// The voice: the browser speaks the line (speechSynthesis) and the toy gets a
// babble track of about the same length, so the mouth moves while it talks.
// The page mutes the babble unless the reviewer picks it as the voice. With
// toy_hand_voice(1) the page makes the Russian lines itself and hands the
// samples over (toy_voice_ready), so the mouth moves with the real sound.
class WebVoice : public brain::HandedVoice {
public:
    WebVoice()
        : HandedVoice(
              [](const std::string& text, brain::Lang lang, uint32_t line) {
                  // caption, language, for a voice that guesses stress
                  pushEvent("{\"type\":\"say\",\"a\":\"" + jsonEscape(text) + "\",\"b\":\"" + brain::toString(lang) + "\",\"c\":\"" +
                            jsonEscape(brain::spokenText(text, lang)) + "\",\"line\":" + std::to_string(line) + "}");
              },
              [] { event("hush", ""); }) {
        setHanded(gHandVoice);
    }
};
#else
// The voice: the program makes the speech on a thread of its own and hands the
// samples over, so the mouth moves with the real sound. Without a voice there
// the toy babbles.
class WebVoice : public brain::Voice {
public:
    const char* name() const override { return "host"; }
    void start(const std::string& text, brain::Lang lang, uint32_t sampleRate) override {
        rate_ = sampleRate;
        babble_.start(text, lang, sampleRate);
        host_voice_start(brain::spokenText(text, lang).c_str(), brain::toString(lang), sampleRate);
        event("say", text, brain::toString(lang));
    }
    bool poll(std::vector<int16_t>& pcm) override {
        const int n = host_voice_poll();
        if (n == kHostVoiceBusy) return false;
        if (n == kHostVoiceNone) return babble_.poll(pcm);
        pcm.resize(static_cast<size_t>(n));
        if (n) host_voice_read(pcm.data(), n);
        if (pitch_) pcm = brain::shiftPitch(pcm, rate_, pitch_);
        return true;
    }
    void cancel() override {
        babble_.cancel();
        host_voice_cancel();
        event("hush", "");
    }
    void setPitch(int semitones) {
        pitch_ = std::clamp(semitones, brain::VoiceSettings::kMinPitch, brain::VoiceSettings::kMaxPitch);
    }

private:
    brain::BabbleVoice babble_;
    uint32_t rate_ = 16000;
    int pitch_ = brain::VoiceSettings::kDefaultPitch;
};
#endif

// Local time as "2026-12-23T08:10".
std::string localTime() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef __EMSCRIPTEN__
    localtime_r(&t, &tm);
#else
    t += host_utc_offset();  // WASI has no time zones
    gmtime_r(&t, &tm);
#endif
    char buf[24];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M", &tm);
    return buf;
}

std::string today() { return localTime().substr(0, 10); }

class TypedRecognizer : public brain::Recognizer {
public:
    explicit TypedRecognizer(sim::SimBoard& b) : b_(b) {}
#ifdef __EMSCRIPTEN__
    const char* name() const override { return "browser"; }
    std::string transcribe(const std::vector<int16_t>&, uint32_t, brain::Lang) override {
        if (b_.childSays.empty()) return "";
#else
    const char* name() const override { return "host"; }
    // Typed words are ready: the main thread takes them. Sound goes to a thread
    // of its own, which must not look at childSays.
    bool slow() const override { return b_.childSays.empty(); }
    std::string transcribe(const std::vector<int16_t>& pcm, uint32_t rate, brain::Lang lang) override {
        if (!pcm.empty() && b_.childSays.empty()) {
            char* out = host_transcribe(pcm.data(), static_cast<int>(pcm.size()), rate, brain::toString(lang));
            std::string words = out ? out : "";
            std::free(out);
            return words;
        }
#endif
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
    bridge::HalProfileStore talkStore;
    bridge::HalProfileStore feedbackStore;
    bridge::HalProfileStore beforeStore;  // the toy before an import
    brain::FeedbackBook feedback;
    brain::IntroductionScenario scenario;
    bridge::StateDesk state;
    TypedRecognizer recognizer;
    WebVoice voice;
    WebHttpClient http;
    // Every chain of this run: a turn may still wait on a replaced one.
    std::vector<std::unique_ptr<brain::LlmChain>> chains;
    brain::LlmChain* llm = nullptr;  // the one that answers; null: the script only
#ifndef __EMSCRIPTEN__
    // toy_choose_model: the usual models, and their chains by the one asked first.
    std::vector<brain::ProviderConfig> usual;
    std::map<std::string, brain::LlmChain*> usualChains;
    brain::LlmChain* usualLlm = nullptr;
    std::future<void> checkingUsual;
    std::vector<std::future<void>> warming;
#endif
    std::future<void> checking;  // LlmChain::check() on its own thread
    bool warmUp = false;         // the reviewer's own server has not loaded its model yet
    bridge::LocalBrainLink link;
    core::ToyCore core;
    std::vector<uint8_t> rgba;
    uint64_t lastFrames = ~0ull;
    uint64_t releaseAt = 0;
    bool muteSwitch = false;  // as the page pressed it, perhaps not yet felt by the core
    bool muteAgain = false;   // typed words came while muted
    uint64_t fedAt = 0;  // when silence was last fed to the microphone
    uint64_t fedMs = 0;  // and how much since it opened

    // The page ends a turn, not the core: a child may talk for a while, and the
    // words come from the browser, so a full capture buffer must not cut them.
    static core::CoreConfig coreConfig() {
        core::CoreConfig c;
        c.maxCaptureMs = 60000;
        return c;
    }

    Toy(const sim::SimConfig& cfg, brain::Lang lang)
        : sim(cfg),
          board{sim.clock, storage, sim.transport, sim.mic, sim.speaker, sim.eyes, sim.inputs, sim.motor, sim.camera, sim.power},
          profileStore(storage),
          talkStore(storage, "brain.talk"),
          feedbackStore(storage, "brain.feedback"),
          beforeStore(storage, "brain.before_import"),
          scenario(profileStore, lang),
          state({scenario, feedback, profileStore, talkStore, feedbackStore, beforeStore, "web", ""}),
          recognizer(sim),
          link(scenario, recognizer, voice, cfg.sampleRate,
               [](const char* who, const std::string& text) {
                   // The toy's own lines come from the said hook below, with their id.
                   if (std::string(who) != "toy") event("log", who, text);
               }),
          core(board, coreConfig(), &link) {
        // Each toy line carries its id and source, so the page can mark or
        // comment on any recent line, not only the last one.
        link.setOnTurn([](const bridge::TurnTrace& tr) {
            pushEvent("{\"type\":\"perf\",\"row\":" + bridge::perfTurn("", tr) + "}");
        });
        link.setOnSaid([](const bridge::SaidRecord& r) {
            pushEvent(std::string("{\"type\":\"log\",\"a\":\"toy\",\"b\":\"") + jsonEscape(r.said.text) +
                      "\",\"id\":" + std::to_string(r.id) + ",\"source\":\"" + jsonEscape(r.said.source) +
                      "\",\"band\":\"" + jsonEscape(r.band) + "\"}");
        });
    }
};

std::unique_ptr<Toy> gToy;
WebHttpClient gDeskHttp;
std::unique_ptr<bridge::ScenarioDesk> gDesk;  // written conversations against chosen models
WebStorage* gPreload = nullptr;  // blobs handed over before start
std::vector<std::pair<std::string, std::vector<uint8_t>>> gPending;
#ifndef __EMSCRIPTEN__
bool gHostMic = false;  // the program feeds real sound while the toy listens
#endif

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

brain::LlmChain* addChain(Toy& t, std::vector<brain::ProviderConfig> list) {
    t.chains.push_back(std::make_unique<brain::LlmChain>(t.http, std::move(list),
                                                         [](const std::string& line) { event("log", "llm", line); }));
    // For the performance log; the page adds its run and its own load.
    t.chains.back()->setOnCall([](const brain::LlmCall& c, const std::string&) {
        pushEvent("{\"type\":\"perf\",\"row\":" + bridge::perfCall("", c) + "}");
    });
    return t.chains.back().get();
}

// The only provider is somebody's own server at url, a stand-in address.
std::vector<brain::ProviderConfig> ownServer(const std::string& url, const std::string& model) {
    auto list = brain::knownProviders([&](const std::string& k) -> std::string {
        if (k == "TOY_LLAMACPP_URL") return url;
        if (k == "TOY_LOCAL_LLM_MODEL") return model;
        // Shorter than the core's own patience (CoreConfig::thinkingTimeoutMs).
        if (k == "TOY_LOCAL_LLM_TIMEOUT_MS") return "15000";
        return "";
    });
    for (auto& p : list) p.name = "my server";
    return list;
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

// providers: comma-separated names the Worker holds keys for ("cloudflare,groq"),
// or "own": only the reviewer's own server, with ownModel ("": pick one).
EMSCRIPTEN_KEEPALIVE int toy_start(const char* lang, int width, int height, int round, const char* providers,
                                   const char* ownModel, unsigned seed) {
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
    t.scenario.setTalkStore(&t.talkStore);
    t.scenario.setClock(localTime);
    t.state.tidy(localTime());
    t.scenario.setSeed(seed);

    // The keys live in the Worker; the brain only needs to know which
    // providers to try. Any non-empty value turns a provider on.
    const std::string list = std::string(",") + (providers ? providers : "") + ",";
    auto has = [&list](const char* p) { return list.find(std::string(",") + p + ",") != std::string::npos; };
    const bool own = has("own");
    auto secret = [&](const std::string& k) -> std::string {
#ifndef __EMSCRIPTEN__
        // Model servers on this computer, after the online ones.
        if (k == "TOY_LLAMACPP_URL") return has("llamacpp") ? kOwnServer : "";
        if (k == "TOY_OLLAMA_URL") return has("ollama") ? kOllamaServer : "";
        if (k == "TOY_LOCAL_LLM_MODEL") return ownModel ? ownModel : "";
#endif
        if (k == "GROQ_API_KEY") return has("groq") ? "proxy" : "";
        if (k == "OPENROUTER_API_KEY") return has("openrouter") ? "proxy" : "";
        if (k == "GEMINI_API_KEY") return has("gemini") ? "proxy" : "";
        if (k == "CLOUDFLARE_AI_TOKEN" || k == "CLOUDFLARE_ACCOUNT_ID") return has("cloudflare") ? "proxy" : "";
        return "";
    };
    auto chain = own ? ownServer(kOwnServer, ownModel ? ownModel : "") : brain::knownProviders(secret, {});
    t.warmUp = own;
    gDesk = std::make_unique<bridge::ScenarioDesk>(&gDeskHttp, chain, "web", "", [](const std::string& e) {
        pushEvent("{\"type\":\"scenario\",\"event\":" + e + "}");
    });
#ifndef __EMSCRIPTEN__
    t.usual = chain;
#endif
    if (!chain.empty()) {
        t.llm = addChain(t, std::move(chain));
#ifndef __EMSCRIPTEN__
        t.usualLlm = t.usualChains[""] = t.llm;
#endif
        t.link.setUnderstander(t.llm);
    }
    t.link.setAsyncRecognition(true);
    t.core.begin();
    return t.llm ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void toy_tick() {
    if (!gToy) return;
    Toy& t = *gToy;
    const uint64_t now = t.sim.clock.nowMs();
    // Typed words: hold the squeeze until the core has heard enough, then let
    // go. A slow phone ticks rarely, so the clock alone is not enough; when the
    // toy does not listen at all (muted, resting) it lets go anyway.
    if (t.releaseAt && now >= t.releaseAt && (t.fedMs >= 400 || now >= t.releaseAt + 2400)) {
        t.releaseAt = 0;
        t.sim.press(hal::InputKind::SqueezeUp);
        if (t.muteAgain) t.sim.press(hal::InputKind::MuteOn);
        t.muteAgain = false;
    }
    // The browser recogniser gives words, not audio: the core still wants a
    // capture of at least minCaptureMs, so feed as much silence as time passed.
#ifndef __EMSCRIPTEN__
    // With a real microphone the program feeds it (toy_feed_mic); typed words
    // still need the silence.
    if (t.sim.mic.started() && gHostMic && !t.releaseAt) {
        t.fedAt = t.fedMs = 0;
        t.core.tick();
        return;
    }
#endif
    if (t.sim.mic.started()) {
        static int16_t silence[1600] = {};
        const uint64_t ms = t.fedAt ? std::clamp<uint64_t>(now - t.fedAt, 1, 100) : 10;
        t.sim.mic.feed(silence, static_cast<size_t>(ms * 16));
        t.fedAt = now;
        t.fedMs += ms;
    } else {
        t.fedAt = t.fedMs = 0;
    }
    t.core.tick();
}

// Input kinds as in hal.hpp: 0 squeeze down, 1 squeeze up, 2 stop, 3 mute on,
// 4 mute off, 5 shutter closed, 6 shutter open, 7 tap, 8 long press, 9 shake,
// 10 picked up.
EMSCRIPTEN_KEEPALIVE void toy_press(int kind) {
    if (!gToy) return;
    const auto k = static_cast<hal::InputKind>(kind);
    if (k == hal::InputKind::MuteOn || k == hal::InputKind::MuteOff) {
        gToy->muteSwitch = k == hal::InputKind::MuteOn;
        gToy->muteAgain = false;
    }
    gToy->sim.press(k);
}

// The child's words for the next turn. hold=1: squeeze now and let go shortly
// (typed words); hold=0: the page already holds the squeeze (speech).
EMSCRIPTEN_KEEPALIVE void toy_child_says(const char* text, int hold) {
    if (!gToy) return;
    Toy& t = *gToy;
    // Words of a squeeze the core ignored must not answer for the next one.
    t.sim.childSays.clear();
    t.sim.childSays.push_back(text ? text : "");
    if (hold) {
        // Mute is about the microphone: typed words still reach the toy.
        if (t.muteSwitch) {
            t.muteAgain = true;
            t.sim.press(hal::InputKind::MuteOff);
        }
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

// 0: another picture is on screen, so the core need not draw the face.
EMSCRIPTEN_KEEPALIVE void toy_show_face(int shown) {
    if (gToy) gToy->core.setFaceShown(shown != 0);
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
            ",\"mood\":\"" + core::toString(c.faceMoodLevel > 0.1f ? c.faceMood : core::Mood::Neutral) +
            "\",\"muted\":" + (t.muteSwitch ? "true" : "false") + ",\"turns\":" + std::to_string(c.turns) +
            ",\"bit\":\"" + core::toString(c.bit) + "\",\"bitPhase\":" + std::to_string(c.bitPhase) +
            ",\"mouthOpen\":" + std::to_string(c.mouthOpen) + ",\"songBeat\":" + std::to_string(c.songBeat) +
            ",\"mouthWide\":" + std::to_string(c.mouthWide) + ",\"hearLevel\":" + std::to_string(c.hearLevel) +
            ",\"moodLevel\":" + std::to_string(c.faceMoodLevel) + ",\"awaiting\":" + (c.awaitingAnswer ? "true" : "false") +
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
    companion3d::showAs(s,preview,time);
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

// The last LLM requests and answers with their times and sizes, for a
// reviewer's comment: {"prompts":{…},"calls":[…]}, newest last.
EMSCRIPTEN_KEEPALIVE char* toy_llm_trace() {
    return dupString(gToy && gToy->llm ? gToy->llm->traceJson() : "{\"prompts\":{},\"calls\":[]}");
}

// How each LLM provider is doing now, for the status light.
EMSCRIPTEN_KEEPALIVE char* toy_llm_health() {
    return dupString(gToy && gToy->llm ? gToy->llm->healthJson()
                                       : "{\"state\":\"none\",\"checkedAt\":\"\",\"providers\":[]}");
}

// Asks the providers whether they answer (their model lists: no quota used),
// on a thread. 0: there is no LLM or a check is still running.
EMSCRIPTEN_KEEPALIVE int toy_llm_check() {
    if (!gToy || !gToy->llm) return 0;
    Toy& t = *gToy;
    if (t.checking.valid() && t.checking.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return 0;
    // The first look at the reviewer's own server also makes it load the model.
    t.checking = std::async(std::launch::async, [chain = t.llm, warm = std::exchange(t.warmUp, false)] {
        if (warm) chain->prepare();
        else chain->check();
    });
    return 1;
}

// The child's profile, the toy's hardware state and the last turns with the
// time each part took, for a reviewer's comment.
EMSCRIPTEN_KEEPALIVE char* toy_details() {
    if (!gToy) return dupString("{}");
    Toy& t = *gToy;
    return dupString("{\"profile\":" + bridge::profileJson(t.scenario.profile(), brain::toString(t.scenario.band())) +
                     ",\"toy\":" + bridge::coreJson(t.core.status(), t.sim.power.status(), t.sim.eyes.info()) +
                     ",\"turns\":" + t.link.turnsJson() + "}");
}

// Scenario runs (docs/protocols/scenario-run-v1.md): what happens comes as
// "scenario" events. Both return "" or why not.
EMSCRIPTEN_KEEPALIVE char* toy_scenario_models() { return dupString(gDesk ? gDesk->listModels() : "The toy is still loading."); }
EMSCRIPTEN_KEEPALIVE char* toy_scenario_start(const char* plan) {
    brain::json::Value v;
    if (!gDesk || !plan || !brain::json::parse(plan, v)) return dupString("The toy is still loading.");
    return dupString(gDesk->start(v));
}
// What to do about the line a run is held at: "" or why not.
EMSCRIPTEN_KEEPALIVE char* toy_scenario_decide(const char* choice) {
    brain::json::Value v;
    if (!gDesk || !choice || !brain::json::parse(choice, v)) return dupString("The toy is still loading.");
    return dupString(gDesk->decide(v));
}
EMSCRIPTEN_KEEPALIVE void toy_scenario_look() {
    if (gDesk) gDesk->look();
}
EMSCRIPTEN_KEEPALIVE void toy_scenario_stop() {
    if (gDesk) gDesk->stop();
}

// Saves the toy's state or takes another (toy_state.hpp, StateDesk::command).
EMSCRIPTEN_KEEPALIVE char* toy_state(const char* request) {
    brain::json::Value m;
    if (!gToy || !request || !brain::json::parse(request, m))
        return dupString("{\"ok\":false,\"text\":\"The toy is still loading.\",\"about\":null}");
    bool changed = false;
    const std::string answer = "{" + gToy->state.command(m, localTime(), changed) + "}";
    if (changed) gToy->core.beginAgain();
    return dupString(answer);
}

EMSCRIPTEN_KEEPALIVE int toy_set_band(const char* band) {
    return gToy && gToy->scenario.setBandOverride(band ? band : "") ? 1 : 0;
}

// Says it now, to hear a voice. 0: the toy is busy.
EMSCRIPTEN_KEEPALIVE int toy_preview_voice(const char* text) {
    return gToy && text && gToy->link.preview(text, gToy->scenario.lang()) ? 1 : 0;
}

#ifdef __EMSCRIPTEN__
// ------------------------------------------------- only for the page
// 1: the page makes the Russian lines and answers each "say" event that has a
// line number with toy_voice_ready. count -1: it could not, so babble.
EMSCRIPTEN_KEEPALIVE void toy_hand_voice(int on) {
    gHandVoice = on != 0;
    if (gToy) gToy->voice.setHanded(gHandVoice);
}
EMSCRIPTEN_KEEPALIVE void toy_voice_ready(int line, const int16_t* pcm, int count) {
    if (gToy) gToy->voice.give(static_cast<uint32_t>(line), pcm, count);
}
#else
// ------------------------------------------------- only for the Rust program
EMSCRIPTEN_KEEPALIVE void toy_use_mic(int on) { gHostMic = on != 0; }
EMSCRIPTEN_KEEPALIVE int toy_mic_started() { return gToy && gToy->sim.mic.started() ? 1 : 0; }
// Samples from the microphone (16 kHz PCM16); dropped while the toy does not listen.
EMSCRIPTEN_KEEPALIVE void toy_feed_mic(const int16_t* pcm, int count) {
    if (gToy && gHostMic && !gToy->releaseAt) gToy->sim.mic.feed(pcm, static_cast<size_t>(std::max(0, count)));
}
EMSCRIPTEN_KEEPALIVE void toy_set_pitch(int semitones) {
    if (gToy) gToy->voice.setPitch(semitones);
}
EMSCRIPTEN_KEEPALIVE void toy_set_face(const char* style) {
    core::FaceStyle s;
    if (gToy && core::parseFaceStyle(style ? style : "", s)) gToy->core.setFaceStyle(s);
}
EMSCRIPTEN_KEEPALIVE void toy_set_lively(int on) {
    if (gToy) gToy->core.setLively(on != 0);
}
// 0: the toy follows its own script only.
EMSCRIPTEN_KEEPALIVE void toy_use_llm(int on) {
    if (gToy) gToy->link.setUnderstander(on ? gToy->llm : nullptr);
}
// Which models answer from the next turn on: with ownUrl only that server (a
// stand-in address, never the real one) with ownModel ("": the toy picks one),
// else the usual ones, first of them the provider named first ("": the usual
// order). Returns whether there is one.
EMSCRIPTEN_KEEPALIVE int toy_choose_model(const char* first, const char* ownUrl, const char* ownModel) {
    if (!gToy) return 0;
    Toy& t = *gToy;
    const std::string name = first ? first : "";
    if (!t.usual.empty()) {
        brain::LlmChain*& chain = t.usualChains[name];
        if (!chain) {
            auto list = t.usual;
            std::stable_partition(list.begin(), list.end(), [&name](const auto& p) { return p.name == name; });
            chain = addChain(t, std::move(list));
        }
        t.usualLlm = chain;
    }
    t.llm = ownUrl && *ownUrl ? addChain(t, ownServer(ownUrl, ownModel ? ownModel : "")) : t.usualLlm;
    t.link.setUnderstander(t.llm);
    if (!t.llm) return 0;
    const auto done = [](const std::future<void>& f) { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; };
    t.warming.erase(std::remove_if(t.warming.begin(), t.warming.end(), done), t.warming.end());
    t.warming.push_back(std::async(std::launch::async, [chain = t.llm] { chain->prepare(); }));
    return 1;
}
// toy_llm_health and toy_llm_check of the usual models, whichever answer now.
EMSCRIPTEN_KEEPALIVE char* toy_usual_health() {
    return dupString(gToy && gToy->usualLlm ? gToy->usualLlm->healthJson() : "{\"state\":\"none\",\"checkedAt\":\"\",\"providers\":[]}");
}
EMSCRIPTEN_KEEPALIVE void toy_usual_check() {
    if (!gToy || !gToy->usualLlm) return;
    Toy& t = *gToy;
    if (t.checkingUsual.valid() && t.checkingUsual.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    t.checkingUsual = std::async(std::launch::async, [chain = t.usualLlm] { chain->check(); });
}
// The marks the toy learns from, as a JSON array.
EMSCRIPTEN_KEEPALIVE char* toy_notes() {
    std::string s;
    if (gToy)
        for (const auto& n : gToy->feedback.notes())
            s += std::string(s.empty() ? "" : ",") + "{\"day\":\"" + jsonEscape(n.day) + "\",\"reason\":\"" + brain::describe(n.reason) +
                 "\",\"child\":\"" + jsonEscape(n.child) + "\",\"band\":\"" + jsonEscape(n.band) + "\",\"line\":\"" + jsonEscape(n.line) +
                 "\",\"note\":\"" + jsonEscape(n.note) + "\",\"better\":\"" + jsonEscape(n.better) + "\",\"active\":" +
                 (n.active ? "true" : "false") + "}";
    return dupString("[" + s + "]");
}
// Switches a mark off or on, or removes it. The line guards against an old
// list: 0 when it is not that mark's.
EMSCRIPTEN_KEEPALIVE int toy_change_note(int index, const char* line, int remove) {
    if (!gToy || !line) return 0;
    auto& notes = gToy->feedback.notes();
    if (index < 0 || static_cast<size_t>(index) >= notes.size()) return 0;
    const auto it = notes.begin() + index;
    if (it->line != line) return 0;
    if (remove) notes.erase(it);
    else it->active = !it->active;
    gToy->feedbackStore.save(gToy->feedback.serialize());
    return 1;
}
#endif

}  // extern "C"

#ifdef __EMSCRIPTEN__
int main() { return 0; }
#endif
