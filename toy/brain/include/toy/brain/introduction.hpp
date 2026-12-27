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
#include <functional>
#include <optional>
#include <string>

#include "toy/brain/age.hpp"
#include "toy/brain/companion.hpp"
#include "toy/brain/feedback.hpp"
#include "toy/brain/music.hpp"
#include "toy/brain/profile.hpp"
#include "toy/brain/text.hpp"
#include "toy/brain/moment.hpp"
#include "toy/brain/understanding.hpp"
#include "toy/brain/wording.hpp"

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
    // The wording and the companion point into this object.
    IntroductionScenario(const IntroductionScenario&) = delete;
    IntroductionScenario& operator=(const IntroductionScenario&) = delete;

    // The toy woke up: greet a new child, resume, or greet a friend by name.
    // Everything is read from the stores again, so it also follows an import.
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
    // Local time as "2026-12-23T08:10", asked at each turn: greetings then fit
    // the hour and how long the child was away, and the date follows (ADR 0012).
    void setClock(std::function<std::string()> localTime) {
        clock_ = std::move(localTime);
        tellTime();
    }
    // Questions are heard without a squeeze: the toy stops saying "squeeze my paw".
    void setHandsFreeTalk(bool on) { wording_.setHandsFree(on); }
    // Lines worth writing in fresh words now, or none (most turns). Each call
    // that returns some counts as asked; hand the answer to addLines().
    std::vector<LineOrder> wantedLines();
    // Keeps the lines that pass every check a model's reply has to pass.
    // Returns how many.
    int addLines(const std::vector<WrittenLine>& lines);
    // Where the talk of the moment is kept: the last exchanges and the running
    // game, so that a restart does not cut it off (ADR 0017). Apart from the
    // profile, because it is saved every turn. Null: not kept. Owned by the host.
    void setTalkStore(ProfileStore* store) { talkStore_ = store; }
    // How long a restart may take for the game, and for the last exchanges.
    static constexpr int kGameKeptMinutes = 3 * 60;
    static constexpr int kTalkKeptMinutes = 12 * 60;
    // Grown-ups' marks (feedback.hpp), owned by the host; null: none.
    void setFeedback(const FeedbackBook* book) { feedback_ = book; }
    // A grown-up pins the band whatever the age says ("3-4"), or "" to follow
    // the age again. Saved with the profile ("start over" forgets it).
    // Returns false for an unknown band.
    bool setBandOverride(const std::string& band);
    // The band the toy talks in now (age.hpp).
    AgeBand band() const { return bandFor(profile_, today_); }
    // Seeds the choice of jokes, riddles, numbers and wordings. Without it
    // (tests, headless runs) every line keeps its plain wording.
    void setSeed(uint32_t seed) {
        companion_ = Companion(seed);
        wording_.setSeed(seed ? seed : 1);
        companion_.setWording(&wording_);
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
    // Forget the child and start again. At once: who asks for it by talking is
    // asked "really?" first, when the toy knows them already.
    void reset();
    // Called just before that happens, while everything is still in the stores.
    void setOnForget(std::function<void()> f) { onForget_ = std::move(f); }

    // The toy's local time, "" without a clock.
    std::string now() const { return clock_ ? clock_() : now_; }
    Step step() const { return step_; }
    Lang lang() const { return profile_.lang; }
    const ChildProfile& profile() const { return profile_; }
    // Heard but not yet confirmed (shown in the simulator's memory view).
    const std::string& pending() const { return pending_; }
    const std::string& offeredToyName() const { return offeredToyName_; }

private:
    // A question asked after a greeting, waiting for its answer.
    enum class SmallTalk : uint8_t { None, Slept, Day, How, About };

    std::string line(Line l, const Slots& slots = {});
    std::string t(const std::string& ru, const std::string& en) const;
    // The step's question in the wording it was last asked in.
    std::string question(Step s) const;
    // Asks it, maybe in other words, and remembers how.
    std::string ask(Step s);
    Slots questionSlots(Step s) const;
    Line questionLine(Step s) const;
    Step firstMissing() const;
    Reply reply(const std::string& say, bool expect, Scene scene = {}) const;
    Reply answerTurn(const std::string& transcript, const Understanding* u);
    // Not an answer. lead: what to say first; help: the lead is only "sorry?",
    // so the second time the toy explains what it needs instead.
    Reply askAgain(const std::string& lead, bool help = false);
    Reply goTo(Step next, const std::string& lead, Scene scene = {});
    // The first fact after `from` that is still missing, or the end. joiner:
    // "Маша, а", said only when a question follows.
    Reply goToFact(Step from, const std::string& lead, const std::string& joiner, Scene scene);
    // Facts for later questions said along with this answer.
    void keepExtras(const std::string& text, const Understanding* u);
    void tellTime();
    // Whether nobody has talked with the toy for longer than this. It may have
    // been on all the time: the limits of a restart hold for it too.
    bool leftFor(int minutes) const;
    std::optional<Reply> actTurn(const std::string& text, const Understanding* u);
    std::optional<Reply> smallTalkTurn(const std::string& text, const Understanding* u);
    std::string askSmallTalk(SmallTalk kind);
    std::string recallFact();
    std::string offer();
    Reply finish(const std::string& lead);
    Reply greet();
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
    std::deque<Exchange> recent_;  // the last few exchanges
    std::string today_;
    std::function<std::string()> clock_;
    std::string now_;           // local time, "" without a clock
    std::string lastHeardAt_;   // when the child last spoke, to the minute
    std::string activeAt_;      // the last start, answer or silence
    Wording wording_;
    Companion companion_;
    std::string asked_;         // the question as it was asked (for askedStep_)
    Step askedStep_ = Step::Done;
    bool askBoth_ = false;      // confirming the child's name and the toy's together
    bool forgetAsked_ = false;  // "really forget everything?" waits for a yes
    bool keptAge_ = false;      // the age came along with another answer
    SmallTalk smallTalk_ = SmallTalk::None;
    Reply lastReply_;           // for "что? повтори"
    int turnNo_ = 0;
    int linesAskedAt_ = -1;
    bool handsFreeSongs_ = false;
    bool heardSinging_ = false;
    bool togetherWorks_ = true;
    const FeedbackBook* feedback_ = nullptr;
    ProfileStore* talkStore_ = nullptr;
    std::function<void()> onForget_;
    // inGame: a game was running when the child spoke.
    void rememberTurn(const std::string& raw, const Understanding* u, const Reply& r, bool inGame);
    void countGame(const std::string& before);
    void saveTalk();
    void loadTalk();
    // The next thing to ask about, now and then ("" most turns).
    std::string couldAsk() const;
    std::string recallAsked(const std::string& text) const;
};

}  // namespace toy::brain
