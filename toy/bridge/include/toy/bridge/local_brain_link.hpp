// An in-process brain behind the core's BrainLink: recognizer -> scenario ->
// voice. This is the "local brain" of ADR 0001 (brain on the same board, or
// on the simulator). A P01 WebSocket client will implement the same BrainLink
// and talk to the house instead; the core does not change.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <optional>
#include <string>
#include <vector>

#include "toy/brain/feedback.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/mood.hpp"
#include "toy/brain/music.hpp"
#include "toy/brain/speech.hpp"
#include "toy/brain/understanding.hpp"
#include "toy/core/brain_link.hpp"
#include "toy/hal/hal.hpp"

namespace toy::bridge {

// Keeps the ChildProfile in HAL Storage (one blob, atomic put).
class HalProfileStore : public brain::ProfileStore {
public:
    explicit HalProfileStore(hal::Storage& storage, std::string key = "brain.profile")
        : storage_(storage), key_(std::move(key)) {}
    bool load(std::string& text) override;
    bool save(const std::string& text) override;
    bool clear() override;

private:
    hal::Storage& storage_;
    std::string key_;
};

// One of the toy's recent lines, as a grown-up can mark it later: the words,
// where they came from, and who heard them in which age band at that moment.
struct SaidRecord {
    uint32_t id = 0;          // 1, 2, 3... per run; 0 = none
    brain::SaidLine said;
    std::string child;        // the child who heard it; lines before the name was given
                              // get it once it is known ("" until then)
    std::string band;         // the age band it was said in ("5-6")
};

class LocalBrainLink : public core::BrainLink {
public:
    // who: "toy", "child" or "llm"; for logs and subtitles.
    using Log = std::function<void(const char* who, const std::string& text)>;

    LocalBrainLink(brain::IntroductionScenario& scenario, brain::Recognizer& recognizer, brain::Voice& voice,
                   uint32_t sampleRate, Log log = {});

    const char* name() const override { return "introduction"; }
    void begin() override;
    void turn(const std::vector<int16_t>& pcm, uint32_t sampleRate) override;
    // With what the core noticed: singing counts as filling a song's gap.
    void turn(const std::vector<int16_t>& pcm, uint32_t sampleRate, const core::TurnInfo& info) override;
    void noAnswer() override;
    void together(const core::TogetherReport& report) override;
    void stopped() override;
    bool poll(core::BrainReply& out) override;

    const std::string& lastHeard() const { return lastHeard_; }
    // The toy's last non-empty line and where it came from, for a grown-up's
    // mark (feedback.hpp).
    const brain::SaidLine& lastSaid() const { return lastSaid_; }
    // The toy's recent lines, oldest first (at most kSaidHistory), so a
    // grown-up can mark any of them, not only the last one.
    static constexpr size_t kSaidHistory = 64;
    const std::deque<SaidRecord>& saidHistory() const { return said_; }
    // A recent line by id, or null if it is too old or unknown.
    const SaidRecord* said(uint32_t id) const;
    uint32_t lastSaidId() const { return said_.empty() ? 0 : said_.back().id; }
    // Called for each new line, before it is logged (the web page tags its
    // conversation lines with the id).
    void setOnSaid(std::function<void(const SaidRecord&)> f) { onSaid_ = std::move(f); }
    // Run a slow recognizer on a worker thread (default). Headless runs on a
    // virtual clock turn this off so results do not depend on CPU speed.
    void setAsyncRecognition(bool on) { async_ = on; }
    // Analyse what the child says with an LLM chain (understanding.hpp) before
    // the scenario answers. Null: rules only (the offline script).
    void setUnderstander(brain::Understander* u) { understander_ = u; }
    // Says text now, keeping the display and whether the toy waits for an
    // answer (a new voice saying hello). False if the toy is busy hearing,
    // thinking or about to speak.
    bool preview(const std::string& text, brain::Lang lang);
    ~LocalBrainLink() override;
    // Sung replies come from this singer when it sings the language (else the voice).
    void setSinger(brain::Singer* singer) { performer_.setSinger(singer); }

private:
    void startTurn(const std::vector<int16_t>& pcm, uint32_t sampleRate, bool sang);
    void speak(const brain::Reply& r, const brain::Understanding* u = nullptr);
    void heard(std::string text);
    // asked: whether the understander was asked (false when the rules were sure).
    void answer(const std::string& text, const std::optional<brain::Understanding>& u, bool asked = true);
    void abandonThinking();

    brain::IntroductionScenario& scenario_;
    brain::Recognizer& recognizer_;
    brain::Voice& voice_;
    uint32_t rate_;
    Log log_;
    brain::Performer performer_;  // sung replies (music.hpp), through voice_
    bool performing_ = false;     // reply_ is rendered by performer_
    bool sang_ = false;           // the core heard singing in the turn being answered
    bool pending_ = false;
    bool async_ = true;
    std::future<std::string> hearing_;  // a slow recognizer at work
    brain::Understander* understander_ = nullptr;
    std::future<std::optional<brain::Understanding>> thinking_;  // the LLM at work
    std::string thinkingAbout_;
    // Answers nobody waits for any more (stop pressed); dropped once ready.
    std::vector<std::future<std::optional<brain::Understanding>>> abandoned_;
    brain::Reply reply_;
    brain::Mood mood_ = brain::Mood::Neutral;  // the face for reply_
    std::string lastHeard_;
    brain::SaidLine lastSaid_;
    std::deque<SaidRecord> said_;
    uint32_t nextSaidId_ = 1;
    std::function<void(const SaidRecord&)> onSaid_;
};

core::DisplayScene toCoreScene(const brain::Scene& s);
core::Mood toCoreMood(brain::Mood m);

}  // namespace toy::bridge
