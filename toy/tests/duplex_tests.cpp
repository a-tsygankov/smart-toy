// Talking without a squeeze (ADR 0011): the toy's own voice taken out of the
// microphone, the core stopping for the child and going on, a reply said in
// phrases, and what a word said over the toy means.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <string>
#include <vector>

#include "sim_board.hpp"
#include "sim_support.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/overheard.hpp"
#include "toy/brain/phrases.hpp"
#include "toy/bridge/local_brain_link.hpp"
#include "toy/core/duplex_ear.hpp"
#include "toy/core/toy_core.hpp"

using namespace toy;

namespace {

int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

// Something like speech: gliding harmonics, breath noise and gaps between words.
std::vector<int16_t> talk(uint32_t ms, double hz, uint32_t seed, double amp = 6000.0) {
    std::vector<int16_t> out(16 * ms);
    double phase = 0.0, low = 0.0;
    uint32_t x = seed;
    for (size_t i = 0; i < out.size(); ++i) {
        const double t = static_cast<double>(i) / 16000.0;
        x = x * 1664525u + 1013904223u;
        const double noise = static_cast<double>(static_cast<int32_t>(x)) / 2147483648.0;
        low = 0.6 * low + 0.4 * noise;
        const double f = hz * (1.0 + 0.18 * std::sin(2 * 3.14159 * (1.7 + 0.1 * (seed % 5)) * t) + 0.07 * std::sin(2 * 3.14159 * 4.1 * t));
        phase += 2.0 * 3.14159265358979 * f / 16000.0;
        double v = 0.0;
        for (int h = 1; h <= 12; ++h) v += std::sin(h * phase) / h * (1.0 + std::sin(h * 1.3 + 5.0 * t));
        const double syllable = std::max(0.0, std::sin(2 * 3.14159 * 3.3 * t + 0.6));
        out[i] = static_cast<int16_t>(std::clamp(amp * syllable * (0.45 * v + 0.5 * low), -32000.0, 32000.0));
    }
    return out;
}

double power(const std::vector<int16_t>& v, size_t from, size_t to) {
    double s = 0.0;
    for (size_t i = from; i < std::min(to, v.size()); ++i) s += static_cast<double>(v[i]) * v[i];
    return s / static_cast<double>(std::max<size_t>(1, to - from));
}

// ------------------------------------------------------------ the ear alone
struct Room {
    explicit Room(int delay) : delay_(delay) {}
    std::vector<int16_t> mic(const std::vector<int16_t>& played, float gain) const {
        std::vector<int16_t> out(played.size());
        const struct { int at; float g; } paths[] = {{0, 1.0f}, {37, -0.6f}, {120, 0.35f}, {410, 0.2f}, {900, -0.1f}};
        for (size_t i = 0; i < out.size(); ++i) {
            float v = 0.0f;
            for (const auto& p : paths) {
                const auto j = static_cast<int64_t>(i) - delay_ - p.at;
                if (j >= 0 && j < static_cast<int64_t>(played.size())) v += p.g * gain * static_cast<float>(played[static_cast<size_t>(j)]);
            }
            out[i] = static_cast<int16_t>(std::clamp(v, -32768.0f, 32767.0f));
        }
        return out;
    }
    int delay_;
};

std::vector<int16_t> clean(core::DuplexEar& ear, const std::vector<int16_t>& played, const std::vector<int16_t>& mic) {
    std::vector<int16_t> out;
    int16_t block[core::DuplexEar::kBlock];
    float floorDb;
    ear.begin();
    ear.played(played.data(), std::min<size_t>(1920, played.size()));
    for (size_t at = 0; at + 80 <= mic.size(); at += 80) {
        if (at + 2000 <= played.size()) ear.played(played.data() + at + 1920, 80);
        ear.heard(mic.data() + at, 80);
        while (ear.next(block, floorDb)) out.insert(out.end(), block, block + core::DuplexEar::kBlock);
    }
    return out;
}

void testEarRemovesItsOwnVoice() {
    core::DuplexEar ear(16000);
    const auto line = talk(6000, 170.0, 11);
    // The microphone hears the speaker 95 ms late.
    const auto mic = Room(1520).mic(line, 0.5f);
    const auto out = clean(ear, line, mic);
    CHECK(ear.located());
    CHECK(std::abs(ear.delaySamples() - 1520) <= 2);
    const double removed = 10.0 * std::log10(power(mic, 48000, 95000) / (power(out, 48000, 95000) + 1.0));
    std::printf("    removed %.1f dB\n", removed);
    CHECK(removed > 15.0);
    CHECK(ear.measured() && ear.leftDb() < -15.0f);

    // The next line, with the streams starting 40 ms apart the other way round:
    // found again, and what was learned about the room still holds.
    const auto next = talk(3000, 190.0, 23);
    const auto mic2 = Room(-640).mic(next, 0.5f);
    const auto out2 = clean(ear, next, mic2);
    CHECK(std::abs(ear.delaySamples() + 640) <= 2);
    const double removed2 = 10.0 * std::log10(power(mic2, 16000, 47000) / (power(out2, 16000, 47000) + 1.0));
    std::printf("    after another start: %.1f dB\n", removed2);
    CHECK(removed2 > 12.0);
}

void testEarKeepsTheChild() {
    core::DuplexEar ear(16000);
    const auto line = talk(8000, 170.0, 11);
    auto mic = Room(1520).mic(line, 0.5f);
    const auto child = talk(1000, 330.0, 77, 3000.0);
    const size_t at = 80000;
    for (size_t i = 0; i < child.size(); ++i) mic[at + i] = static_cast<int16_t>(std::clamp(mic[at + i] + child[i], -32768, 32767));
    const auto out = clean(ear, line, mic);
    // What comes out where the child talks is mostly the child.
    double error = 0.0;
    for (size_t i = 0; i < child.size(); ++i) {
        const double d = static_cast<double>(out[at + i]) - child[i];
        error += d * d;
    }
    const double ratio = 10.0 * std::log10(power(child, 0, child.size()) / (error / static_cast<double>(child.size())));
    std::printf("    child over the rest %.1f dB\n", ratio);
    CHECK(ratio > 8.0);
}

void testEarWithNothingToRemove() {
    // Headphones: the microphone hears no speaker. The child comes through untouched.
    core::DuplexEar ear(16000);
    const auto line = talk(3000, 170.0, 11);
    std::vector<int16_t> mic(line.size(), 0);
    const auto child = talk(800, 330.0, 77, 3000.0);
    std::copy(child.begin(), child.end(), mic.begin() + 24000);
    const auto out = clean(ear, line, mic);
    CHECK(std::equal(out.begin() + 24000, out.begin() + 24000 + 12000, child.begin(), [](int a, int b) { return std::abs(a - b) <= 40; }));
}

// ------------------------------------------------------------------ the core
// Says two phrases with a pause, and answers what it hears over them as told.
class TalkBrain : public core::BrainLink {
public:
    const char* name() const override { return "talk"; }
    void begin() override { say(true); }
    using core::BrainLink::turn;
    void turn(const std::vector<int16_t>&, uint32_t) override {}
    void turn(const std::vector<int16_t>& pcm, uint32_t, const core::TurnInfo& info) override {
        turns.push_back(info);
        heard = pcm;
    }
    void noAnswer() override { ++silences; }
    void stopped() override { out_.clear(); }
    bool poll(core::BrainReply& out) override {
        if (out_.empty()) return false;
        out = std::move(out_.front());
        out_.pop_front();
        return true;
    }
    void say(bool question) {
        core::BrainReply r;
        const auto one = talk(2500, 170.0, 5), two = talk(2000, 180.0, 9);
        r.pcm = one;
        r.pcm.insert(r.pcm.end(), 16 * 600, 0);
        const auto start = static_cast<uint32_t>(r.pcm.size());
        r.pcm.insert(r.pcm.end(), two.begin(), two.end());
        r.phrases = {{0, 16 * 2500}, {start, static_cast<uint32_t>(r.pcm.size())}};
        r.duplex = true;
        r.expectAnswer = r.handsFree = question;
        r.handsFreeStartMs = 3000;
        r.listenAfterMs = question ? 0 : 1500;
        r.endQuietMs = 800;
        r.caption = "line";
        out_.push_back(std::move(r));
    }
    void control(core::Talk t, bool falseAlarm = false) {
        core::BrainReply r;
        r.talk = t;
        r.falseAlarm = falseAlarm;
        out_.push_back(std::move(r));
    }
    std::vector<core::TurnInfo> turns;
    std::vector<int16_t> heard;
    int silences = 0;

private:
    std::deque<core::BrainReply> out_;
};

struct TalkRig {
    sim::SimBoard sim;
    TalkBrain brain;
    core::ToyCore core;
    sim::MicSource room{sim::MicMode::Silence, 16000, 0.0f};
    bool micWorks = true;
    std::vector<int16_t> played;

    static sim::SimConfig board() {
        sim::SimConfig c;
        c.virtualTime = true;
        return c;
    }
    explicit TalkRig(float echoDb = -6.0f, core::CoreConfig cfg = {}) : sim(board()), core(sim.board(), cfg, &brain) {
        room.setEcho(echoDb);
        core.begin();
    }
    void run(uint64_t ms) {
        int16_t out[80];
        for (uint64_t t = 0; t < ms; t += 5) {
            if (micWorks) room.pump(sim.mic, sim.clock.nowMs());
            core.tick();
            const size_t n = sim.speaker.drain(out, 80);
            played.insert(played.end(), out, out + n);
            room.played(out, n);
            sim.clock.advance(5);
        }
    }
    const core::CoreStatus& st() const { return core.status(); }
};

void testItsOwnVoiceStopsNothing() {
    TalkRig r(-3.0f);
    r.run(4000);
    CHECK(r.st().duplex && r.sim.mic.started());
    CHECK(r.st().echoRemovedDb > 10.0f);
    CHECK(std::abs(r.st().echoDelayMs - 80) <= 6);
    r.run(1250);
    CHECK(r.st().mode == core::Mode::Listening && r.st().handsFree);  // the question's window
    r.run(3000);
    CHECK(r.brain.silences == 1);
    r.brain.say(false);
    r.run(5300);
    CHECK(r.st().interruptions == 0 && r.st().shortWords == 0 && r.brain.turns.empty());
    // After a statement it listens for a moment, and silence means nothing.
    CHECK(r.st().mode == core::Mode::Listening);
    r.run(1500);
    CHECK(r.st().mode == core::Mode::Idle && r.brain.silences == 1 && !r.sim.mic.started());
}

void testChildInterruptsAndToyGoesOn() {
    TalkRig r;
    r.run(1500);
    r.room.say(talk(1000, 330.0, 77, 9000.0));
    r.run(900);
    CHECK(r.st().mode == core::Mode::Listening);  // it fell silent while the child still talks
    CHECK(r.sim.speaker.pending() == 0);
    CHECK(r.st().interruptions == 1);
    r.run(1100);
    CHECK(r.brain.turns.size() == 1);
    if (r.brain.turns.empty()) return;
    CHECK(r.brain.turns[0].interrupted && !r.brain.turns[0].overheard && !r.brain.turns[0].questionHeard);
    CHECK(r.brain.heard.size() > 16000 && r.brain.heard.size() < 16 * 2700);  // the word's beginning is in it
    CHECK(r.st().mode == core::Mode::Thinking);
    // It was nothing: the cut phrase again from its start, then the rest.
    const size_t before = r.played.size();
    r.brain.control(core::Talk::GoOn);
    r.run(5150);
    CHECK(r.st().wentOn == 1);
    const size_t again = r.played.size() - before;
    CHECK(again > 16 * 5000 && again <= 16 * 5100);
    r.run(200);
    CHECK(r.st().mode == core::Mode::Listening && r.st().handsFree);  // and its question still gets a window
}

void testChildSpeaksInThePause() {
    TalkRig r;
    r.run(2700);  // 200 ms into the pause
    r.room.say(talk(500, 330.0, 77, 5000.0));
    r.run(500);
    CHECK(r.st().mode == core::Mode::Listening && r.st().interruptions == 1);
    r.run(1200);
    CHECK(r.brain.turns.size() == 1);
    // Only the second phrase is left to say.
    const size_t before = r.played.size();
    r.brain.control(core::Talk::GoOn, true);
    r.run(2300);
    const size_t again = r.played.size() - before;
    CHECK(again > 16 * 1900 && again < 16 * 2100);
}

void testShortWordOverThePhrase() {
    TalkRig r;
    r.run(1500);
    r.room.say(talk(260, 330.0, 78, 9000.0));
    r.run(1000);
    CHECK(r.st().mode == core::Mode::Speaking);  // it talks on
    CHECK(r.st().shortWords == 1 && r.brain.turns.size() == 1);
    if (r.brain.turns.empty()) return;
    CHECK(r.brain.turns[0].overheard && !r.brain.turns[0].interrupted);
    // The brain: that was "стоп".
    r.brain.control(core::Talk::StopNow);
    r.run(10);
    CHECK(r.st().mode == core::Mode::Thinking && r.sim.speaker.pending() == 0 && !r.sim.mic.started());
    // And the answer follows.
    r.brain.say(true);
    r.run(100);
    CHECK(r.st().mode == core::Mode::Speaking && r.st().duplex);
}

void testDuplexOffMuteStopSqueeze() {
    {
        core::CoreConfig cfg;
        cfg.duplex = false;
        TalkRig r(-6.0f, cfg);
        r.run(1500);
        CHECK(!r.sim.mic.started() && r.st().mode == core::Mode::Speaking);
    }
    {
        TalkRig r;  // a backend that is deaf while it plays
        r.micWorks = false;
        r.run(1500);
        CHECK(r.st().mode == core::Mode::Speaking && !r.st().duplex && !r.sim.mic.started());
        r.run(3800);
        CHECK(r.st().mode == core::Mode::Listening);  // the window still opens
    }
    {
        TalkRig r;
        r.run(1000);
        r.sim.press(hal::InputKind::MuteOn);
        r.run(1000);
        CHECK(r.st().mode == core::Mode::Speaking && !r.sim.mic.started());
        r.run(3500);
        CHECK(!r.sim.mic.started() && r.st().mode == core::Mode::Idle);
    }
    {
        TalkRig r;
        r.run(1000);
        r.sim.press(hal::InputKind::StopPressed);
        r.run(50);
        CHECK(r.st().mode == core::Mode::Idle && !r.sim.mic.started() && r.sim.speaker.pending() == 0);
    }
    {
        TalkRig r;
        r.run(1000);
        r.sim.press(hal::InputKind::SqueezeDown);
        r.run(500);
        CHECK(r.st().mode == core::Mode::Listening && !r.st().handsFree && !r.st().duplex);
        r.sim.press(hal::InputKind::SqueezeUp);
        r.run(20);
        CHECK(r.brain.turns.size() == 1 && !r.brain.turns[0].interrupted);
    }
}

// ----------------------------------------------------------------- the brain
void testPhrases() {
    using brain::AgeBand;
    auto p = brain::splitPhrases("Привет! Я твоя новая игрушка. Как тебя зовут?", AgeBand::FiveSix);
    CHECK(p.size() == 2);
    if (p.size() == 2) {
        CHECK(p[0].text == "Привет! Я твоя новая игрушка." && p[0].pauseMs == 600);
        CHECK(p[1].text == "Как тебя зовут?" && p[1].pauseMs == 0);
    }
    CHECK(brain::splitPhrases("Да! И ушами.", AgeBand::FiveSix).size() == 1);
    CHECK(brain::splitPhrases("Я называю слово: яблоко. Едят?", AgeBand::FiveSix).size() == 1);
    CHECK(brain::splitPhrases("Это стоит 3.5 рубля за штуку", AgeBand::FiveSix).size() == 1);
    CHECK(brain::splitPhrases("", AgeBand::FiveSix).empty());
    p = brain::splitPhrases("Он сказал: «Кто это пришёл к нам?» Все молчали и ждали… Потом зашумел лес!", AgeBand::Two);
    CHECK(p.size() == 3);
    if (p.size() == 3) {
        CHECK(p[0].text == "Он сказал: «Кто это пришёл к нам?»");
        CHECK(p[0].pauseMs == 1500 && p[1].pauseMs == 900);  // a question waits longer
    }
}

void testOverheard() {
    using brain::Overheard;
    brain::OverheardMoment m;
    m.saying = "Жил-был маленький слонёнок. Хочешь узнать, что было дальше?";
    m.asked = true;
    auto is = [&](const char* text) { return brain::judgeOverheard(text, m); };
    CHECK(is("") == Overheard::Nothing);
    CHECK(is("Ага.") == Overheard::GoOn);
    CHECK(is("ух ты") == Overheard::GoOn);
    CHECK(is("да") == Overheard::GoOn);  // the question has not come yet
    CHECK(is("нет") == Overheard::Turn);
    CHECK(is("маленький слонёнок") == Overheard::Echo);
    m.questionHeard = true;
    CHECK(is("да") == Overheard::Turn);
    CHECK(is("ну ага") == Overheard::Turn);
    CHECK(is("ух ты") == Overheard::GoOn);
    CHECK(is("слонёнок") == Overheard::Turn);  // may be an answer now
    CHECK(is("маленький слонёнок, хочешь узнать") == Overheard::Echo);
    CHECK(is("подожди") == Overheard::Hush);
    CHECK(is("Подожди, я хочу сказать") == Overheard::Hush);
    CHECK(is("подожди, мне пять лет") == Overheard::Turn);
    CHECK(is("Stop.") == Overheard::Hush);
    CHECK(is("hold on a minute") == Overheard::Hush);
    CHECK(is("Хватит, давай поиграем") == Overheard::Turn);
    CHECK(is("а как зовут слонёнка") == Overheard::Turn);
    m.playing = true;
    CHECK(is("стоп") == Overheard::Turn);  // the game's own word for "enough"
    CHECK(is("тихо") == Overheard::Hush);
}

struct MemoryStore : brain::ProfileStore {
    std::string text;
    bool load(std::string& t) override {
        t = text;
        return !text.empty();
    }
    bool save(const std::string& t) override {
        text = t;
        return true;
    }
    bool clear() override {
        text.clear();
        return true;
    }
};
struct Words : brain::Recognizer {
    std::string next;
    const char* name() const override { return "test"; }
    std::string transcribe(const std::vector<int16_t>&, uint32_t, brain::Lang) override { return next; }
};

void testLinkJudgesWhatItHears() {
    MemoryStore store;
    brain::IntroductionScenario scenario(store, brain::Lang::Ru);
    Words words;
    brain::BabbleVoice voice;
    bridge::LocalBrainLink link(scenario, words, voice, 16000);
    link.setAsyncRecognition(false);
    link.setOpenTalk(true);
    const std::vector<int16_t> pcm(16000, 0);
    core::BrainReply r;
    auto poll = [&] {
        r = {};
        for (int i = 0; i < 40; ++i)
            if (link.poll(r)) return true;
        return false;
    };
    link.begin();
    CHECK(poll());
    CHECK(r.duplex && r.handsFree && r.phrases.size() >= 3 && r.endQuietMs > 0);
    for (size_t i = 1; i < r.phrases.size(); ++i) CHECK(r.phrases[i].start >= r.phrases[i - 1].end + 16 * 500);
    CHECK(r.phrases.back().end <= r.pcm.size());

    core::TurnInfo over;
    over.interrupted = true;
    words.next = "ага";
    link.turn(pcm, 16000, over);
    CHECK(poll() && r.talk == core::Talk::GoOn && !r.falseAlarm);
    CHECK(!poll());

    // A real answer in the middle of the line: stop, then the scenario's reply.
    over = {};
    over.overheard = true;
    words.next = "Меня зовут Маша";
    link.turn(pcm, 16000, over);
    CHECK(poll() && r.talk == core::Talk::StopNow);
    CHECK(poll() && r.talk == core::Talk::Say && r.caption.find("Маша") != std::string::npos);
    CHECK(scenario.step() == brain::Step::ConfirmName);

    // Quiet asked for: a short answer, then silence is respected.
    over = {};
    over.interrupted = true;
    words.next = "подожди";
    link.turn(pcm, 16000, over);
    CHECK(poll() && r.caption == "Хорошо, слушаю тебя." && r.handsFree);
    link.noAnswer();
    CHECK(poll() && r.caption.empty() && !r.handsFree && r.listenAfterMs == 0);
    CHECK(scenario.step() == brain::Step::ConfirmName);

    // The same in the open window: it is no answer to the question.
    over = {};
    over.handsFree = true;
    link.turn(pcm, 16000, over);
    CHECK(poll() && r.caption == "Хорошо, слушаю тебя.");
    CHECK(scenario.step() == brain::Step::ConfirmName);
    over = {};
    over.interrupted = true;

    // Sounds without words: go on once, then ask.
    words.next = "";
    link.turn(pcm, 16000, over);
    CHECK(poll() && r.talk == core::Talk::GoOn && r.falseAlarm);
    link.turn(pcm, 16000, over);
    CHECK(poll() && r.talk == core::Talk::Say && r.caption.find("Повтори") != std::string::npos);

    // Off: one piece of audio, a squeeze for the answer, as before.
    link.setOpenTalk(false);
    link.noAnswer();
    CHECK(poll() && !r.duplex && !r.handsFree && r.phrases.empty());
}

}  // namespace

int main() {
    struct {
        const char* name;
        void (*fn)();
    } tests[] = {
        {"ear: takes its own voice out", testEarRemovesItsOwnVoice},
        {"ear: keeps the child", testEarKeepsTheChild},
        {"ear: nothing to remove", testEarWithNothingToRemove},
        {"core: its own voice stops nothing", testItsOwnVoiceStopsNothing},
        {"core: the child interrupts, the toy goes on", testChildInterruptsAndToyGoesOn},
        {"core: the child speaks in the pause", testChildSpeaksInThePause},
        {"core: a short word over a phrase", testShortWordOverThePhrase},
        {"core: off, deaf, mute, stop, squeeze", testDuplexOffMuteStopSqueeze},
        {"phrases", testPhrases},
        {"overheard words", testOverheard},
        {"link: what it hears", testLinkJudgesWhatItHears},
    };
    for (const auto& t : tests) {
        const int before = failures;
        t.fn();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
