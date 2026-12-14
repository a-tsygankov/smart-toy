#include "toy/bridge/local_brain_link.hpp"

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
    : scenario_(scenario), recognizer_(recognizer), voice_(voice), rate_(sampleRate), log_(std::move(log)) {}

void LocalBrainLink::speak(const brain::Reply& r) {
    reply_ = r;
    pending_ = true;
    if (log_ && !r.say.empty()) log_("toy", r.say);
    voice_.start(r.say, r.lang, rate_);
}

void LocalBrainLink::begin() { speak(scenario_.start()); }

void LocalBrainLink::turn(const std::vector<int16_t>& pcm, uint32_t sampleRate) {
    voice_.cancel();
    lastHeard_ = recognizer_.transcribe(pcm, sampleRate, scenario_.lang());
    if (log_) log_("child", lastHeard_.empty() ? std::string("(not understood)") : lastHeard_);
    speak(scenario_.answer(lastHeard_));
}

void LocalBrainLink::noAnswer() {
    speak(scenario_.noAnswer());  // may be empty: the core then just goes idle
}

void LocalBrainLink::stopped() {
    voice_.cancel();
    pending_ = false;
    scenario_.stopped();
}

bool LocalBrainLink::poll(core::BrainReply& out) {
    if (!pending_) return false;
    std::vector<int16_t> pcm;
    if (!voice_.poll(pcm)) return false;
    pending_ = false;
    out.pcm = std::move(pcm);
    out.caption = reply_.say;
    out.scene = toCoreScene(reply_.scene);
    out.expectAnswer = reply_.expectAnswer;
    out.hasAccent = reply_.hasAccent;
    out.accentRgb = reply_.accentRgb;
    return true;
}

}  // namespace toy::bridge
