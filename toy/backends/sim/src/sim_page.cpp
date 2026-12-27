#include "sim_page.hpp"

#include "sim_models.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "sim_app.hpp"
#include "toy/bridge/diagnostics.hpp"

namespace toy::sim {

namespace json = brain::json;

namespace {
// {"a":1,"b":"…"} piece by piece.
class Fields {
public:
    explicit Fields(const char* type) : s_("{\"t\":" + json::quote(type)) {}
    Fields& raw(const char* k, const std::string& v) {
        s_ += "," + json::quote(k) + ":" + v;
        return *this;
    }
    Fields& text(const char* k, const std::string& v) { return raw(k, json::quote(v)); }
    Fields& flag(const char* k, bool v) { return raw(k, v ? "true" : "false"); }
    Fields& num(const char* k, long long v) { return raw(k, std::to_string(v)); }
    std::string done() const { return s_ + "}"; }

private:
    std::string s_;
};

// [f(x), f(y)…]
template <class List, class F>
std::string array(const List& list, F f) {
    std::string s = "[";
    for (const auto& x : list) s += (s.size() > 1 ? "," : "") + f(x);
    return s + "]";
}

std::string noteJson(const brain::FeedbackNote& n) {
    return Fields("note").text("day", n.day).text("reason", brain::describe(n.reason)).text("child", n.child).text("band", n.band)
        .text("source", n.source).text("line", n.line).text("note", n.note).text("better", n.better).flag("active", n.active).done();
}
}  // namespace

void PageLog::add(const std::string& who, const std::string& text, const std::string& source, uint32_t saidId) {
    lines_.push_back({++last_, who, text, source, saidId});
    if (lines_.size() > kMax) lines_.pop_front();
}

const PageLine* PageLog::find(uint32_t n) const {
    for (const auto& l : lines_)
        if (l.n == n) return &l;
    return nullptr;
}

uint32_t PageLog::saidNear(uint32_t n) const {
    uint32_t id = 0;
    for (const auto& l : lines_) {
        if (l.n > n) break;
        if (l.saidId) id = l.saidId;
    }
    return id;
}

std::string pageLineJson(const PageLine& l) {
    return Fields("line").num("n", l.n).text("who", l.who).text("text", l.text).text("source", l.source).num("saidId", l.saidId).done();
}

std::string pageLive(App& app) {
    const auto& s = app.core.status();
    char level[16];
    // Coarse steps, so that a quiet room sends nothing.
    std::snprintf(level, sizeof level, "%.2f", std::round(std::min(1.0f, app.micLevel * 2.0f) * 25.0f) / 25.0f);
    const auto mood = s.faceMoodLevel > 0.1f ? s.faceMood : core::Mood::Neutral;
    return Fields("live").text("mode", core::toString(s.mode)).text("mood", core::toString(mood)).flag("muted", app.sim.muteSwitch || app.muteAgain)
        .text("bit", core::toString(s.bit)).raw("bitPhase", std::to_string(s.bitPhase)).raw("mouthOpen", std::to_string(s.mouthOpen)).raw("songBeat", std::to_string(s.songBeat))
        .raw("mouthWide", std::to_string(s.mouthWide)).raw("hearLevel", std::to_string(s.hearLevel)).raw("moodLevel", std::to_string(s.faceMoodLevel)).flag("awaiting", s.awaitingAnswer)
        .flag("micOn", app.sim.mic.started()).raw("level", level).done();
}

std::string pageInfo(App& app, const PageLooks& k, const std::vector<std::string>& favourites) {
    const auto& power = app.sim.power.state();
    const auto& status = app.core.status();
    Fields o("info");
    o.text("build", simBuildSha()).text("storage", app.opt.storageDir);

    const brain::Lang lang = app.scenario ? app.scenario->lang() : brain::Lang::Ru;
    o.text("lang", brain::toString(lang)).flag("brain", app.scenario != nullptr);
    if (app.voices) {
        const brain::VoiceInfo* now = app.voices->current(lang);
        o.raw("voice", Fields("voice").text("id", now ? now->id : "").text("name", now ? now->name : "babble")
                           .flag("off", app.voice != app.voices).num("pitch", app.voices->pitch()).done());
        o.num("pitchMin", brain::VoiceSettings::kMinPitch).num("pitchMax", brain::VoiceSettings::kMaxPitch);
        o.raw("voices", array(app.voices->voicesFor(lang), [](const brain::VoiceInfo* v) {
                  return "[" + json::quote(v->id) + "," + json::quote(v->engine.empty() || v->engine == v->name ? v->name : v->name + " · " + v->engine) + "]";
              }));
        o.raw("favourites", array(favourites, [](const std::string& n) { return json::quote(n); }));
    }
    if (app.scenario) {
        const auto& p = app.scenario->profile();
        o.text("band", p.bandOverride).text("bandNow", brain::toString(app.scenario->band()));
        o.text("step", brain::toString(app.scenario->step())).text("memory", memoryReport(p));
    }
    o.raw("looks", Fields("looks").text("character", k.character < 0 ? "face" : std::to_string(k.character))
                       .text("material", std::to_string(k.material)).text("quality", std::to_string(k.quality))
                       .text("drawing", k.graphicsChip ? "0" : "1").num("rotation", k.rotation).flag("autoRotate", k.autoRotate)
                       .text("movement", std::to_string(k.movement)).text("preview", std::to_string(k.preview)).done());
    o.text("drawnBy", k.drawnBy).text("face", core::toString(status.face));
    const auto& eyes = app.sim.eyes.info();
    std::string screen, own = "[\"\"," + json::quote(std::to_string(eyes.width) + "x" + std::to_string(eyes.height)) + "]";
    for (const auto& p : presets())
        if (p.display.width == eyes.width && p.display.height == eyes.height && p.display.shape == eyes.shape) screen = p.name;
    std::string screens = array(presets(), [](const Preset& p) { return "[" + json::quote(p.name) + "," + json::quote(p.description) + "]"; });
    if (screen.empty()) screens.insert(1, own + ",");
    o.text("screen", screen).raw("screens", screens);
    o.flag("round", eyes.shape == hal::DisplayShape::Round);
    o.flag("lively", app.core.character().config().lively).flag("shutter", app.sim.shutterSwitch);
    o.num("battery", power.batteryPercent).num("temperature", std::lround(power.temperatureC)).flag("charging", power.charging);
    o.num("turns", status.turns);

    o.flag("device", app.deviceActive());
    if (app.device) o.flag("laptopSpeaker", app.device->laptopSpeakerWanted());
    if (app.llm) o.flag("llmOn", app.llmOn);
    if (app.models) o.raw("llmChoice", app.models->choiceJson()).raw("llmDefaults", app.models->defaultsJson());
    if (app.canOpenTalk) o.flag("openTalk", app.openTalk);
    o.raw("llm", app.chain && app.llmOn ? app.chain->healthJson() : "{\"state\":\"none\",\"providers\":[]}");
    if (app.link) o.raw("history", app.link->turnsJson());
    o.text("hearing", app.hearing ? app.hearing : "").text("mic", k.micLabel).flag("micOpen", app.micOpen).flag("speakerOpen", app.speakerOpen);
    if (app.feedback) o.raw("marks", array(app.feedback->notes(), noteJson));
    if (app.cloudMarks) o.text("cloud", app.cloudMarks->status()).num("cloudWaiting", static_cast<long long>(app.cloudMarks->pending()));
    return o.done();
}

std::string pageMark(App& app, const PageLog& log, const json::Value& m) {
    const std::string kind = m.getString("kind");
    const uint32_t n = m["line"].isNumber() && m["line"].num() > 0 ? static_cast<uint32_t>(m["line"].num()) : 0;
    const PageLine* line = n ? log.find(n) : nullptr;
    MarkRequest r;
    r.category = m.getString("category");
    r.note = m.getString("text");
    r.better = m.getString("better");
    r.shotThen = m.getString("shotThen");
    r.shotNow = m.getString("shotNow");
    r.shotWindow = m.getString("shotWindow");
    r.page = "{\"userAgent\":" + json::quote(m.getString("userAgent")) + ",\"screen\":" + json::quote(m.getString("screen")) +
             ",\"ui\":" + json::quote(m.getString("ui")) +
             ",\"markedAt\":" + json::quote(m.getString("at")) + "}";
    if (line) {
        r.saidId = line->saidId ? line->saidId : log.saidNear(n);
        r.line = line->text;
        r.source = line->who == "toy" ? line->source : line->who;
    } else {
        // A draft can outlive the run its line was said in: only the words are left.
        const std::string role = m.getString("lineRole");
        r.line = m.getString("lineText");
        r.source = role == "person" ? "child" : role == "note" ? "llm" : "";
    }
    std::string message;
    bool ok = false;
    if (kind == "general") {
        ok = sendComment(app, kind, r, message);
    } else if (!line && !r.line.empty() && (kind == "mark" || kind == "comment")) {
        ok = sendComment(app, kind, r, message);
        if (ok) message = "saved for the reviewers; the toy no longer remembers this line";
    } else if (!line) {
        message = "that line is gone";
    } else if (kind == "mark" && line->who == "toy") {
        ok = markLine(app, r, message);
        // Too old for the toy to learn from; the reviewers can still see it.
        if (!ok && app.link && !app.link->said(r.saidId) && sendComment(app, kind, r, message)) {
            ok = true;
            message = "saved for the reviewers; the toy no longer remembers this line";
        }
    } else if (kind == "comment") {
        ok = sendComment(app, kind, r, message);
    } else {
        message = "unknown kind " + kind;
    }
    return Fields("marked").num("request", static_cast<long long>(m["request"].num())).flag("ok", ok).text("text", message).done();
}

}  // namespace toy::sim
