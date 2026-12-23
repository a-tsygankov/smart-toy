#include "toy/bridge/local_brain_link.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "toy/brain/json.hpp"
#include "toy/brain/llm.hpp"

namespace toy::bridge {

bool HalProfileStore::load(std::string& text) {
    std::vector<uint8_t> raw;
    if (!storage_.get(key_, raw) || raw.empty()) return false;
    text.assign(raw.begin(), raw.end());
    return true;
}

bool HalProfileStore::save(const std::string& text) {
    return storage_.put(key_, std::vector<uint8_t>(text.begin(), text.end()));
}

bool HalProfileStore::clear() {
    storage_.remove(key_);
    return true;
}

core::DisplayScene toCoreScene(const brain::Scene& s) {
    core::DisplayScene d;
    switch (s.kind) {
        case brain::SceneKind::Eyes: d.kind = core::SceneKind::Eyes; break;
        case brain::SceneKind::Caption: d.kind = core::SceneKind::Caption; break;
        case brain::SceneKind::Number: d.kind = core::SceneKind::Number; break;
        case brain::SceneKind::Colour: d.kind = core::SceneKind::Colour; break;
        case brain::SceneKind::Celebrate: d.kind = core::SceneKind::Celebrate; break;
    }
    d.text = s.text;
    d.number = s.number;
    d.rgb = s.rgb;
    return d;
}

LocalBrainLink::LocalBrainLink(brain::IntroductionScenario& scenario, brain::Recognizer& recognizer,
                               brain::Voice& voice, uint32_t sampleRate, Log log)
    : scenario_(scenario),
      recognizer_(recognizer),
      voice_(voice),
      rate_(sampleRate),
      log_(std::move(log)),
      performer_(voice) {}

core::Mood toCoreMood(brain::Mood m) {
    // The same names in the same order (brain/mood.hpp, core/brain_link.hpp).
    static_assert(static_cast<int>(brain::Mood::Caring) + 1 == core::kMoodCount, "moods out of step");
    return static_cast<core::Mood>(m);
}

void LocalBrainLink::speak(const brain::Reply& r, const brain::Understanding* u) {
    reply_ = r;
    mood_ = brain::guessMood(r, u);
    pending_ = true;
    if (!r.say.empty()) {
        lastSaid_ = {r.say, r.lang, r.source};
        SaidRecord rec{nextSaidId_++, lastSaid_, scenario_.profile().childName, brain::toString(scenario_.band())};
        // Lines said before the child gave their name were heard by this
        // child: fill them in, back to the last line with a name.
        if (!rec.child.empty())
            for (auto it = said_.rbegin(); it != said_.rend() && it->child.empty(); ++it) it->child = rec.child;
        said_.push_back(rec);
        while (said_.size() > kSaidHistory) said_.pop_front();
        if (onSaid_) onSaid_(rec);
    }
    if (log_ && !r.say.empty()) log_("toy", r.say);
    voiceAt_ = Clock::now();
    if (TurnTrace* tr = turnNow()) {
        tr->saidId = r.say.empty() ? 0 : lastSaidId();
        tr->replySource = r.source;
    }
    performing_ = !r.perform.empty();
    if (performing_) performer_.start(r.perform, r.lang, rate_);
    else voice_.start(r.say, r.lang, rate_);
}

const SaidRecord* LocalBrainLink::said(uint32_t id) const {
    for (const auto& r : said_)
        if (r.id == id) return &r;
    return nullptr;
}

void LocalBrainLink::begin() { speak(scenario_.start()); }

void LocalBrainLink::turn(const std::vector<int16_t>& pcm, uint32_t sampleRate, const core::TurnInfo& info) {
    turnVoiceMs_ = info.voiceMs ? static_cast<int64_t>(info.voiceMs) : -1;
    startTurn(pcm, sampleRate, info.sang);
}

void LocalBrainLink::turn(const std::vector<int16_t>& pcm, uint32_t sampleRate) { startTurn(pcm, sampleRate, false); }

void LocalBrainLink::startTurn(const std::vector<int16_t>& pcm, uint32_t sampleRate, bool sang) {
    voice_.cancel();
    performer_.cancel();
    pending_ = false;
    abandonThinking();
    sang_ = sang;
    turnAt_ = Clock::now();
    TurnTrace tr;
    tr.at = brain::isoUtcNow();
    tr.recognizer = recognizer_.name();
    tr.audioMs = sampleRate ? static_cast<int64_t>(pcm.size()) * 1000 / sampleRate : 0;
    tr.voiceMs = turnVoiceMs_;
    turnVoiceMs_ = -1;
    int peak = 0;
    for (int16_t v : pcm) peak = std::max(peak, std::abs(static_cast<int>(v)));
    tr.level = static_cast<float>(peak) / 32768.0f;
    turns_.push_back(std::move(tr));
    if (turns_.size() > kTurnTraces) turns_.pop_front();
    tracing_ = true;
    if (async_ && recognizer_.slow()) {
        // Keep the core's loop (eyes, stop button) running while the model works.
        const brain::Lang hint = scenario_.lang();
        hearing_ = std::async(std::launch::async, [this, pcm, sampleRate, hint] {
            return recognizer_.transcribe(pcm, sampleRate, hint);
        });
        return;
    }
    heard(recognizer_.transcribe(pcm, sampleRate, scenario_.lang()));
}

LocalBrainLink::~LocalBrainLink() {
    // Futures from std::async wait in their destructors; at most one LLM budget.
    if (thinking_.valid()) thinking_.wait();
    for (auto& f : abandoned_) f.wait();
    if (writing_.valid()) writing_.wait();
}

// While the child listens to a reply, nobody waits for the model: ask it for
// lines the scenario is short of. Never in headless runs, which must repeat.
void LocalBrainLink::writeAhead() {
    if (!async_ || !understander_ || writing_.valid() || thinking_.valid()) return;
    std::vector<brain::LineOrder> orders = scenario_.wantedLines();
    if (orders.empty()) return;
    writingFor_ = scenario_.profile().childName;
    writing_ = std::async(std::launch::async, [u = understander_, ctx = scenario_.context(), orders = std::move(orders)] {
        return u->write(ctx, orders);
    });
}

void LocalBrainLink::heard(std::string text) {
    lastHeard_ = std::move(text);
    const brain::DialogueContext ctx = scenario_.context();
    if (TurnTrace* tr = turnNow()) {
        tr->recogniseMs = since(turnAt_);
        tr->heard = lastHeard_;
        tr->step = ctx.step;
        tr->game = ctx.gameKind;
        tr->band = brain::toString(ctx.band);
        tr->llm = brain::words(lastHeard_).empty() ? "nothing heard" : understander_ ? "" : "off";
    }
    if (log_)
        log_("child", lastHeard_.empty() ? std::string(sang_ ? "(sang, no words caught)" : "(not understood)")
                                         : lastHeard_ + (sang_ ? " (sang)" : ""));
    if (!understander_ || brain::words(lastHeard_).empty()) {
        answer(lastHeard_, std::nullopt);
        return;
    }
    // ADR 0006: in the introduction the rules answer what they are sure of;
    // the model is asked only when they are not (and always after it).
    if (!scenario_.wantsUnderstanding(lastHeard_)) {
        if (log_) log_("llm", "(not asked: the rules are sure)");
        if (TurnTrace* tr = turnNow()) tr->llm = "not needed";
        answer(lastHeard_, std::nullopt, false);
        return;
    }
    llmAt_ = Clock::now();
    if (!async_) {
        answer(lastHeard_, understander_->understand(ctx, lastHeard_));
        return;
    }
    // Keep the eyes and the stop button alive while the model thinks.
    thinkingAbout_ = lastHeard_;
    brain::Understander* u = understander_;
    thinking_ = std::async(std::launch::async, [u, ctx, text = lastHeard_] { return u->understand(ctx, text); });
}

void LocalBrainLink::answer(const std::string& text, const std::optional<brain::Understanding>& u, bool asked) {
    // u without understander_: the LLM was switched off while it thought; its answer still counts.
    if (asked && (understander_ || u) && !brain::words(text).empty()) {
        std::string facts;
        const std::string problem = !u && understander_ ? understander_->lastProblem() : "";
        if (!u) {
            facts = "(offline: the script's own rules" + (problem.empty() ? "" : "; " + problem) + ")";
        } else {
            facts = std::string("intent=") + brain::toString(u->intent);
            if (!u->childName.empty()) facts += " name=" + u->childName;
            if (!u->toyName.empty()) facts += " toy=" + u->toyName;
            if (u->age) facts += " age=" + std::to_string(*u->age);
            if (!u->colourId.empty()) facts += " colour=" + u->colourId;
            if (!u->animal.empty()) facts += " animal=" + u->animal;
            for (const auto& m : u->memories) facts += " remember{" + m.topic + ": " + m.text + "}";
            if (u->concern) facts += " CONCERN";
            if (u->activity != brain::Activity::None) facts += std::string(" activity=") + brain::toString(u->activity);
            if (u->correct) facts += *u->correct ? " correct" : " wrong";
            if (u->mood) facts += std::string(" mood=") + brain::toString(*u->mood);
            if (!u->noReaction.empty()) facts += " (no reaction: " + u->noReaction + ")";
        }
        if (TurnTrace* tr = turnNow()) {
            tr->llm = u ? "answered" : "no answer";
            tr->llmMs = since(llmAt_);
            tr->llmProblem = problem;
            if (u) {
                tr->understood = facts;
                tr->llmSource = u->source;
                tr->noReaction = u->noReaction;
            }
        }
        if (log_) log_("llm", u ? facts + " [" + u->source + "]" : facts);
    }
    scenario_.setHeardSinging(sang_);
    sang_ = false;
    const brain::Reply r = scenario_.answer(text, u ? &*u : nullptr);
    if (r.concern && log_) log_("llm", "(concern flagged for a grown-up)");
    speak(r, u ? &*u : nullptr);
}

void LocalBrainLink::abandonThinking() {
    if (thinking_.valid()) abandoned_.push_back(std::move(thinking_));
}

bool LocalBrainLink::preview(const std::string& text, brain::Lang lang) {
    if (pending_ || hearing_.valid() || thinking_.valid()) return false;
    tracing_ = false;
    brain::Reply r = reply_;
    r.say = text;
    r.lang = lang;
    r.concern = false;
    r.perform.clear();
    speak(r);
    return true;
}

void LocalBrainLink::together(const core::TogetherReport& r) {
    scenario_.togetherHeard(r.listened);
    if (!log_) return;
    char line[200];
    std::snprintf(line, sizeof(line), "(sang together: %s, echo %s%.0f dB, child %.1f s, down %u, back in %u%s)",
                  r.listened ? "listening" : "not listening", r.echoMeasured ? "" : "~", r.echoDb,
                  r.childSangMs / 1000.0, r.ducks, r.joins, r.finished ? "" : ", stopped");
    log_("child", line);
}

void LocalBrainLink::noAnswer() {
    tracing_ = false;
    speak(scenario_.noAnswer());  // may be empty: the core then just goes idle
}

int64_t LocalBrainLink::since(Clock::time_point t) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count();
}

std::string LocalBrainLink::turnsJson() const {
    namespace json = brain::json;
    std::string o = "[";
    for (const auto& t : turns_) {
        if (o.size() > 1) o += ",";
        char level[16];
        std::snprintf(level, sizeof level, "%.3f", static_cast<double>(t.level));
        o += "{\"at\":" + json::quote(t.at) + ",\"recognizer\":" + json::quote(t.recognizer) + ",\"audioMs\":" +
             std::to_string(t.audioMs) + ",\"voiceMs\":" + std::to_string(t.voiceMs) + ",\"level\":" + level +
             ",\"recogniseMs\":" + std::to_string(t.recogniseMs) + ",\"heard\":" + json::quote(t.heard) +
             ",\"step\":" + json::quote(t.step) + ",\"game\":" + json::quote(t.game) + ",\"band\":" +
             json::quote(t.band) + ",\"llm\":" + json::quote(t.llm) + ",\"llmMs\":" + std::to_string(t.llmMs) +
             ",\"llmSource\":" + json::quote(t.llmSource) + ",\"llmProblem\":" + json::quote(t.llmProblem) +
             ",\"noReaction\":" + json::quote(t.noReaction) + ",\"understood\":" + json::quote(t.understood) +
             ",\"saidId\":" + std::to_string(t.saidId) + ",\"replySource\":" + json::quote(t.replySource) +
             ",\"voiceMadeMs\":" + std::to_string(t.voiceMadeMs) + ",\"totalMs\":" + std::to_string(t.totalMs) +
             ",\"speechMs\":" + std::to_string(t.speechMs) + "}";
    }
    return o + "]";
}

void LocalBrainLink::stopped() {
    tracing_ = false;
    voice_.cancel();
    performer_.cancel();
    pending_ = false;
    if (hearing_.valid()) hearing_.get();  // drop what was being recognised
    abandonThinking();
    scenario_.stopped();
}

bool LocalBrainLink::poll(core::BrainReply& out) {
    if (hearing_.valid() && hearing_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) heard(hearing_.get());
    if (thinking_.valid() && thinking_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        answer(thinkingAbout_, thinking_.get());
    abandoned_.erase(std::remove_if(abandoned_.begin(), abandoned_.end(),
                                    [](auto& f) {
                                        return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
                                    }),
                     abandoned_.end());
    if (writing_.valid() && writing_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const auto lines = writing_.get();
        // Not for another child, after a "start over" meanwhile.
        if (!writingFor_.empty() && writingFor_ == scenario_.profile().childName) scenario_.addLines(lines);
    }
    if (!pending_) return false;
    std::vector<int16_t> pcm;
    if (performing_ ? !performer_.poll(pcm) : !voice_.poll(pcm)) return false;
    pending_ = false;
    if (TurnTrace* tr = turnNow()) {
        tr->voiceMadeMs = since(voiceAt_);
        tr->totalMs = since(turnAt_);
        tr->speechMs = static_cast<int64_t>(pcm.size()) * 1000 / std::max<uint32_t>(rate_, 1);
        tracing_ = false;
    }
    out.pcm = std::move(pcm);
    out.caption = reply_.say;
    out.scene = toCoreScene(reply_.scene);
    out.expectAnswer = reply_.expectAnswer;
    out.hasAccent = reply_.hasAccent;
    out.accentRgb = reply_.accentRgb;
    out.mood = toCoreMood(mood_);
    out.answerTimeoutMs = reply_.answerWaitMs;
    out.handsFree = reply_.handsFree;
    out.handsFreeStartMs = reply_.handsFreeStartMs;
    out.song.clear();
    if (performing_)
        for (const auto& s : performer_.spans()) out.song.push_back({s.startMs, s.endMs, s.bpm});
    if (performing_ && !performer_.together().empty()) {
        // A song sung together: the toy's voice on its own track (ADR 0009).
        const brain::Together& tg = performer_.together();
        out.vocal = tg.vocal;
        out.beatMs = tg.beatMs;
        out.sung.reserve(tg.notes.size());
        for (const brain::SungWindow& w : tg.notes) out.sung.push_back({w.start, w.end, w.lineStart});
    }
    writeAhead();
    return true;
}

}  // namespace toy::bridge
