// The introduction scenario: the toy introduces itself, learns the child's
// name, gets a nickname from the child, asks age, favourite colour and
// favourite animal, and remembers it all in the ChildProfile.
//
// Pure logic: text in, text and a display scene out. No audio, no HAL, no
// threads, so it runs in tests, in the simulator, on a Linux board, or as the
// reference for the house brain (whatever language that ends up in).
#pragma once

#include <cstdint>
#include <deque>
#include <string>

#include "toy/brain/age.hpp"
#include "toy/brain/companion.hpp"
#include "toy/brain/feedback.hpp"
#include "toy/brain/music.hpp"
#include "toy/brain/profile.hpp"
#include "toy/brain/text.hpp"
#include "toy/brain/understanding.hpp"

namespace toy::brain {

enum class SceneKind : uint8_t { Eyes, Caption, Number, Colour, Celebrate };

struct Scene {
    SceneKind kind = SceneKind::Eyes;
    std::string text;
    int number = 0;
    uint32_t rgb = 0;
};

struct Reply {
    std::string say;
    Lang lang = Lang::Ru;
    Scene scene;
    bool expectAnswer = false;
    bool hasAccent = false;
    uint32_t accentRgb = 0;
    // The child said something a grown-up should hear about (safety.hpp).
    bool concern = false;
    // Where the words came from (feedback.hpp SaidLine::source): a built-in
    // item id, "llm:<provider/model>" or "script".
    std::string source = "script";
    // Sung or hummed (music.hpp); empty: say `say`.
    Performance perform;
    // How long the toy waits for an answer (0: its default).
    uint32_t answerWaitMs = 0;
    // Listen without a squeeze (a song's gap, ADR 0009); see CompanionReply.
    bool handsFree = false;
    uint32_t handsFreeStartMs = 0;
};

enum class Step : uint8_t {
    AskName,
    ConfirmName,
    AskToyName,
    ConfirmToyName,
    AskAge,
    AskColour,
    AskAnimal,
    Done,
};

const char* toString(Step s);

class IntroductionScenario {
public:
    IntroductionScenario(ProfileStore& store, Lang defaultLang);

    // The toy woke up: greet a new child, resume, or greet a friend by name.
    Reply start();
    // One transcribed turn (empty if nothing was understood). understood:
    // what an LLM made of it (understanding.hpp), or null to use only the
    // built-in rules. Facts from the LLM win; the rules fill the gaps.
    Reply answer(const std::string& transcript, const Understanding* understood = nullptr);
    // What an Understander needs to know about this moment.
    DialogueContext context() const;
    // How sure the built-in rules are about this answer at the current step
    // (ADR 0006). Sure: the rules handle it alone. Guess or None: an
    // Understander (an LLM) should look, when one is available.
    Certainty certainty(const std::string& transcript) const;
    // Whether to ask the Understander about this answer: in the introduction
    // only when the rules are not sure; after it (free talk, games) always.
    bool wantsUnderstanding(const std::string& transcript) const {
        return step_ == Step::Done || certainty(transcript) != Certainty::Sure;
    }
    // Today's date for new memories ("2026-12-14"); set by the host.
    void setToday(std::string day) { today_ = std::move(day); }
    // Grown-ups' marks (feedback.hpp), owned by the host; null: none.
    void setFeedback(const FeedbackBook* book) { feedback_ = book; }
    // A grown-up pins the band whatever the age says ("3-4"), or "" to follow
    // the age again. Saved with the profile ("start over" forgets it).
    // Returns false for an unknown band.
    bool setBandOverride(const std::string& band);
    // The band the toy talks in now (age.hpp).
    AgeBand band() const { return bandFor(profile_, today_); }
    // Seeds the choice of jokes, riddles and numbers (tests keep the default).
    void setSeed(uint32_t seed) {
        companion_ = Companion(seed);
        syncCompanion();
    }
    // Songs listen without a squeeze in their gaps (the host has a real mic).
    void setHandsFreeSongs(bool on) {
        handsFreeSongs_ = on;
        companion_.setHandsFree(on);
    }
    // The core heard singing in the turn about to be answered (TurnInfo::sang).
    void setHeardSinging(bool sang) { heardSinging_ = sang; }
    // The core's report on a song sung together: whether it could listen.
    void togetherHeard(bool listened) {
        togetherWorks_ = listened;
        companion_.setTogetherHeard(listened);
    }
    const Companion& companion() const { return companion_; }
    // The child did not answer the last question.
    Reply noAnswer();
    // Physical stop: forget the re-prompt state, keep what was learned.
    void stopped();
    // Forget the child and start again.
    void reset();

    Step step() const { return step_; }
    Lang lang() const { return profile_.lang; }
    const ChildProfile& profile() const { return profile_; }
    // Heard but not yet confirmed (shown in the simulator's memory view).
    const std::string& pending() const { return pending_; }
    const std::string& offeredToyName() const { return offeredToyName_; }

private:
    std::string t(const std::string& ru, const std::string& en) const;
    std::string question(Step s) const;
    Step firstMissing() const;
    Reply reply(const std::string& say, bool expect, Scene scene = {}) const;
    Reply answerTurn(const std::string& transcript, const Understanding* u);
    Reply askAgain(const std::string& ruLead, const std::string& enLead, const std::string& reaction = "");
    Reply goTo(Step next, const std::string& lead, Scene scene = {});
    Reply finish(const std::string& lead);
    Reply recall();
    Reply fromCompanion(const CompanionReply& c) const;
    void save();
    void setAge(int age);
    void syncCompanion();

    ProfileStore& store_;
    Lang defaultLang_;
    ChildProfile profile_;
    Step step_ = Step::AskName;
    std::string pending_;  // name or nickname waiting for confirmation
    std::string offeredToyName_;  // a nickname the child gave before being asked
    int misses_ = 0;       // unclear answers to the current question
    int offers_ = 0;       // names the toy offered for itself (ADR 0006)
    int silences_ = 0;     // questions nobody answered
    std::deque<Exchange> recent_;  // the last few exchanges (memory only)
    std::string today_;
    Companion companion_;
    bool handsFreeSongs_ = false;
    bool heardSinging_ = false;
    bool togetherWorks_ = true;
    const FeedbackBook* feedback_ = nullptr;
    void rememberTurn(const std::string& raw, const Understanding* u, const Reply& r);
};

}  // namespace toy::brain
