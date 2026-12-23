// An in-process brain behind the core's BrainLink: recognizer -> scenario ->
// voice. This is the "local brain" of ADR 0001 (brain on the same board, or
// on the simulator). A P01 WebSocket client will implement the same BrainLink
// and talk to the house instead; the core does not change.
#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "toy/brain/feedback.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/mood.hpp"
#include "toy/brain/music.hpp"
#include "toy/brain/overheard.hpp"
#include "toy/brain/phrases.hpp"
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

// How one turn went, with the time each part took, for a grown-up's comment
// and the daily analysis. -1: that part did not run.
struct TurnTrace {
    std::string at;            // ISO UTC time the child's turn reached the brain
    std::string recognizer;
    int64_t audioMs = 0;       // length of the capture
    int64_t voiceMs = -1;      // how much of it was voice, when the core measured it
    float level = 0;           // loudest sample, 0..1; 0 for typed words
    int64_t recogniseMs = -1;
    std::string heard;
    std::string step, game, band;  // where the conversation was
    std::string llm;           // "answered", "no answer", "not needed", "off", "nothing heard"
    int64_t llmMs = -1;
    std::string llmSource;     // "groq/…  640 ms"
    std::string llmProblem;    // why nobody answered
    std::string noReaction;    // why the model's answer brought no words
    std::string understood;    // "intent=chat activity=joke correct"
    std::string over;          // said over the toy's talk, and what it was taken for (overheard.hpp); "" = not
    uint32_t saidId = 0;       // the toy's line this led to
    std::string replySource;
    std::string voice;         // who made the speech: the voice or the singer
    int64_t voiceMadeMs = -1;  // making the speech
    int64_t totalMs = -1;      // from the child's turn to speech ready
    int64_t speechMs = 0;      // length of the speech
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
    // The last turns, oldest first (at most kTurnTraces), and as a JSON array.
    static constexpr size_t kTurnTraces = 24;
    const std::deque<TurnTrace>& turns() const { return turns_; }
    std::string turnsJson() const;
    // Called with each turn once its answer is ready to be heard.
    void setOnTurn(std::function<void(const TurnTrace&)> f) { onTurn_ = std::move(f); }
    // Run a slow recognizer on a worker thread (default). Headless runs on a
    // virtual clock turn this off so results do not depend on CPU speed.
    void setAsyncRecognition(bool on) { async_ = on; }
    // Analyse what the child says with an LLM chain (understanding.hpp) before
    // the scenario answers. Null: rules only (the offline script).
    void setUnderstander(brain::Understander* u) { understander_ = u; }
    // Talk without a squeeze (ADR 0011; the host has a real mic and a real
    // recogniser): replies come phrase by phrase with pauses, the core listens
    // while they are said and after them, and what the child says over the toy
    // is judged (overheard.hpp) before the scenario hears of it.
    void setOpenTalk(bool on) { openTalk_ = on; }
    bool openTalk() const { return openTalk_; }
    // Says text now, keeping the display and whether the toy waits for an
    // answer (a new voice saying hello). False if the toy is busy hearing,
    // thinking or about to speak.
    bool preview(const std::string& text, brain::Lang lang);
    ~LocalBrainLink() override;
    // Sung replies come from this singer when it sings the language (else the voice).
    void setSinger(brain::Singer* singer) { performer_.setSinger(singer); }

private:
    static constexpr uint32_t kAnswerWaitMs = 9000;   // CoreConfig::answerTimeoutMs
    static constexpr uint32_t kListenAfterMs = 4000;  // after a statement
    void startTurn(const std::vector<int16_t>& pcm, uint32_t sampleRate, bool sang);
    void speak(const brain::Reply& r, const brain::Understanding* u = nullptr);
    void heard(std::string text);
    // Whether what was said over the toy, or into an open window, needs no answer from the scenario.
    bool settle(const std::string& text);
    void hush();
    void control(core::Talk t, bool falseAlarm = false);
    void startVoice();
    bool pollVoice(std::vector<int16_t>& pcm);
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
    bool openTalk_ = false;
    std::vector<brain::Phrase> phrases_;       // of reply_, when it is said phrase by phrase
    std::vector<core::PhraseSpan> spans_;      // where they are in made_
    std::vector<int16_t> made_;
    core::TurnInfo info_;         // of the turn being answered
    std::deque<std::pair<core::Talk, bool>> controls_;  // for the core, before anything else
    std::string question_;        // the last phrase of the last line that asked something
    bool askedBefore_ = false;    // reply_ asks it again: "да" may come before it is said
    int unclear_ = 0;             // turns without a squeeze and without words, in a row
    bool hushed_ = false;         // the child asked for quiet: silence is what they wanted
    std::vector<std::future<std::string>> droppedHearing_;  // recognitions nobody waits for
    bool sang_ = false;           // the core heard singing in the turn being answered
    bool pending_ = false;
    bool async_ = true;
    std::future<std::string> hearing_;  // a slow recognizer at work
    brain::Understander* understander_ = nullptr;
    brain::Understander* asked_ = nullptr;  // the one this turn was given to; it may have been changed since
    std::future<std::optional<brain::Understanding>> thinking_;  // the LLM at work
    std::string thinkingAbout_;
    // Answers nobody waits for any more (stop pressed); dropped once ready.
    std::vector<std::future<std::optional<brain::Understanding>>> abandoned_;
    // Fresh wordings being written for later (ADR 0012), and for which child.
    std::future<std::vector<brain::WrittenLine>> writing_;
    std::string writingFor_;
    void writeAhead();
    brain::Reply reply_;
    brain::Mood mood_ = brain::Mood::Neutral;  // the face for reply_
    std::string lastHeard_;
    brain::SaidLine lastSaid_;
    std::deque<SaidRecord> said_;
    uint32_t nextSaidId_ = 1;
    std::function<void(const SaidRecord&)> onSaid_;
    std::function<void(const TurnTrace&)> onTurn_;
    using Clock = std::chrono::steady_clock;
    TurnTrace* turnNow() { return tracing_ && !turns_.empty() ? &turns_.back() : nullptr; }
    static int64_t since(Clock::time_point t);
    std::deque<TurnTrace> turns_;
    bool tracing_ = false;  // turns_.back() is the turn being answered
    Clock::time_point turnAt_{}, llmAt_{}, voiceAt_{};
    int64_t turnVoiceMs_ = -1;
};

core::DisplayScene toCoreScene(const brain::Scene& s);
core::Mood toCoreMood(brain::Mood m);

}  // namespace toy::bridge
