#include "toy/bridge/local_brain_link.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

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
    startTurn(pcm, sampleRate, info.sang);
}

void LocalBrainLink::turn(const std::vector<int16_t>& pcm, uint32_t sampleRate) { startTurn(pcm, sampleRate, false); }

void LocalBrainLink::startTurn(const std::vector<int16_t>& pcm, uint32_t sampleRate, bool sang) {
    voice_.cancel();
    performer_.cancel();
    pending_ = false;
    abandonThinking();
    sang_ = sang;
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
}

void LocalBrainLink::heard(std::string text) {
    lastHeard_ = std::move(text);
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
        answer(lastHeard_, std::nullopt, false);
        return;
    }
    const brain::DialogueContext ctx = scenario_.context();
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
    if (log_ && asked && (understander_ || u) && !brain::words(text).empty()) {
        if (!u) {
            log_("llm", "(offline: the script's own rules)");
        } else {
            std::string facts = std::string("intent=") + brain::toString(u->intent);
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
            log_("llm", facts + " [" + u->source + "]");
        }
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
    speak(scenario_.noAnswer());  // may be empty: the core then just goes idle
}

void LocalBrainLink::stopped() {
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
    if (!pending_) return false;
    std::vector<int16_t> pcm;
    if (performing_ ? !performer_.poll(pcm) : !voice_.poll(pcm)) return false;
    pending_ = false;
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
    return true;
}

}  // namespace toy::bridge
