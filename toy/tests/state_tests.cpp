// The toy's state as one file (ADR 0019): nothing lost or redated on the way,
// dates moved together when asked, wrong files refused without a trace, and a
// live toy that takes another one's memory and can go back.
#include <cstdio>
#include <string>
#include <vector>

#include "sim_board.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/llm.hpp"
#include "toy/brain/moment.hpp"
#include "toy/brain/practice.hpp"
#include "toy/brain/speech.hpp"
#include "toy/bridge/local_brain_link.hpp"
#include "toy/bridge/toy_state.hpp"
#include "toy/core/toy_core.hpp"

using namespace toy;
using brain::ChildProfile;
using brain::FeedbackBook;
using brain::Lang;
using brain::World;
using bridge::ToyState;

namespace {

int failures = 0;

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)
#define CHECK_EQ(a, b)                                                                                       \
    do {                                                                                                     \
        const std::string x_ = (a), y_ = (b);                                                                \
        if (x_ != y_) {                                                                                      \
            std::fprintf(stderr, "  FAIL %s:%d: \"%s\", wanted \"%s\"\n", __FILE__, __LINE__, x_.c_str(), y_.c_str()); \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)

// Every kind of line a profile can have.
ChildProfile andryusha() {
    ChildProfile p;
    p.childName = "Андрюша";
    p.toyName = "Киса";
    p.age = 7;
    p.ageSet = "2026-12-17";
    p.birthday = "2019-03-02";
    p.colourId = "green";
    p.animal = "динозавры";
    p.introduced = true;
    p.avoidTopics = {"уколы"};
    p.locked = {"age"};
    p.lastTalk = "2026-12-24T11:50";
    p.memories = {{"2026-12-17", "pets", "Есть кот Тири.", World::Real, true},
                  {"2026-12-18", "plans", "Идёт в планетарий 26 декабря.", World::Real},
                  {"2026-12-18", "other", "Болеет.", World::Real, false, true},
                  {"2026-12-19", "activities", "Летал на | корабле \"Восток\" \\ к Луне.", World::Pretend},
                  {"2026-12-20", "concern", "мне страшно в темноте", World::Real}};
    p.about = {{"fav_food", "мороженое", "2026-12-17", false}, {"dislikes", "каша", "2026-12-19", true}};
    p.games = {{"riddle", 4, "2026-12-23"}, {"maths", 9, "2026-12-24"}};
    p.practice.tellAnswers = false;  // ADR 0021
    p.practice.hard = {{{'x', 7, 8}, 1, "2026-12-26", "2026-12-23"}, {{':', 28, 4}, 0, "2026-12-25", "2026-12-24"}};
    p.practice.months = {{"2026-11", 'x', 5, 1, 0}, {"2026-12", 'x', 12, 3, 2}};
    p.forgotten = {"12345"};
    p.fresh = {{"hello_morning", Lang::Ru, "2026-12-23", "Доброе утро, капитан!"}};
    return p;
}

ToyState saved() {
    ToyState s;
    s.at = "2026-12-24T12:00";
    s.saved = "2026-12-24T09:00:00Z";
    s.origin = "test";
    s.profile = andryusha().serialize();
    s.talk = "version=1\nat=2026-12-24T11:50\nturn=привет\tПривет, Андрюша!\n";
    FeedbackBook b;
    b.mark({"Бу!", Lang::Ru, "joke.ru.1"}, brain::MarkReason::Scary, "", "не пугать", "", "7-8", "2026-12-22");
    s.marks = b.serialize();
    return s;
}

void testNothingLost() {
    const ToyState s = saved();
    const std::string file = bridge::writeState(s);
    ToyState r;
    std::string problem;
    CHECK(bridge::readState(file, r, problem));
    CHECK_EQ(problem, "");
    CHECK_EQ(r.profile, s.profile);
    CHECK_EQ(r.talk, s.talk);
    CHECK_EQ(r.marks, s.marks);
    CHECK_EQ(r.at, s.at);
    CHECK_EQ(bridge::writeState(r), file);
    CHECK(contains(file, "\n    \"kept=2026-12-17|pets|Есть кот Тири.\""));  // a person can read it
    CHECK(bridge::readState("\xEF\xBB\xBF" + file, r, problem));
    // Last night's talk is over: not in the file.
    ToyState late = s;
    late.at = "2026-12-25T00:30";
    CHECK(!contains(bridge::writeState(late), "привет\\t"));
}

void testMovedDates() {
    ToyState s = saved();
    CHECK(bridge::moveTime(s, "2027-01-03T15:30"));  // ten days and three and a half hours on
    const ChildProfile p = ChildProfile::parse(s.profile);
    CHECK_EQ(p.memories[0].day, "2026-12-27");
    CHECK_EQ(p.memories[1].text, "Идёт в планетарий 5 января.");
    CHECK_EQ(p.memories[1].day, "2026-12-28");
    CHECK_EQ(p.lastTalk, "2027-01-03T15:20");
    CHECK_EQ(p.birthday, "2019-03-02");
    CHECK_EQ(p.ageSet, "2026-12-27");
    CHECK_EQ(p.games[1].day, "2027-01-03");
    CHECK_EQ(p.practice.hard[0].due, "2027-01-05");
    CHECK_EQ(p.practice.hard[1].sum.key(), "28:4");
    CHECK(!p.practice.tellAnswers);
    CHECK_EQ(p.practice.months[1].month, "2026-12");
    CHECK_EQ(p.about[0].day, "2026-12-27");
    CHECK(contains(s.talk, "at=2027-01-03T15:20\n"));
    CHECK(contains(s.marks, "note=2027-01-01|"));
    CHECK_EQ(s.at, "2027-01-03T15:30");
    // Back again: a toy from a story that ended later than today.
    CHECK(bridge::moveTime(s, "2026-12-24T12:00"));
    CHECK_EQ(ChildProfile::parse(s.profile).memories[1].text, "Идёт в планетарий 26 декабря.");
    CHECK_EQ(s.talk, saved().talk);

    CHECK_EQ(brain::moveDates("Going to Granny's on December 30.", "2026-12-24", 5), "Going to Granny's on January 4.");
    CHECK_EQ(brain::moveDates("December 24 was fun", "2026-12-25", -24), "November 30 was fun");
    CHECK_EQ(brain::addMinutes("2026-12-31T23:59", 1), "2027-01-01T00:00");
    CHECK_EQ(brain::addMinutes("2026-03-01T00:00", -1), "2026-02-28T23:59");
}

void testRefused() {
    const std::string file = bridge::writeState(saved());
    const auto with = [&file](const std::string& a, const std::string& b) {
        std::string t = file;
        const size_t at = t.find(a);
        CHECK(at != std::string::npos);
        return at == std::string::npos ? t : t.replace(at, a.size(), b);
    };
    const std::vector<std::string> bad = {
        "", "{", "[]", "{\"format\":\"other\"}", file.substr(0, file.size() / 2),
        with("\"version\": 1", "\"version\": 2"), with("\"version\": 1", "\"version\": \"1\""),
        with("2026-12-24T12:00", "soon"), with("kept=2026-12-17", "kept=2026-02-31"),
        with("Есть кот", "Есть \xD0 кот"), with("age=7", "age=700"),
        with("Есть кот Тири.", std::string(2000, 'x')), with("last_talk=2026-12-24T11:50", "last_talk=x"),
        with("\"profile\": [", "\"profile\": [7,"), "{\"format\":\"smart-toy-state\",\"version\":1,\"at\":\"2026-12-24T12:00\"}",
        std::string(bridge::kMaxStateBytes + 1, ' ')};
    for (size_t i = 0; i < bad.size(); ++i) {
        ToyState r;
        r.profile = "untouched";
        std::string problem;
        if (bridge::readState(bad[i], r, problem) || problem.empty() || r.profile != "untouched") {
            std::fprintf(stderr, "  FAIL wrong file %zu was taken (%s)\n", i, problem.c_str());
            ++failures;
        }
    }
    // What a newer toy may have added is no reason to refuse.
    ToyState r;
    std::string problem;
    CHECK(bridge::readState(with("kept=2026-12-17|pets|", "kept=2026-12-17|robots|"), r, problem));
    CHECK_EQ(ChildProfile::parse(r.profile).memories[0].topic, "other");
}

class Nobody : public brain::Recognizer {
public:
    const char* name() const override { return "test"; }
    std::string transcribe(const std::vector<int16_t>&, uint32_t, Lang) override { return "давай поиграем в загадки"; }
};

// A toy in the middle of a talk takes another one's memory, and goes back.
void testLiveToy() {
    std::string now = "2026-12-24T12:05";
    sim::SimConfig cfg;
    sim::SimBoard board(cfg);
    brain::MemoryProfileStore profile, talk, marks, before;
    ChildProfile masha;
    masha.childName = "Маша";
    masha.toyName = "Пушок";
    masha.age = 5;
    masha.colourId = "blue";
    masha.animal = "котики";
    masha.introduced = true;
    profile.save(masha.serialize());
    brain::IntroductionScenario scenario(profile, Lang::Ru);
    scenario.setTalkStore(&talk);
    scenario.setClock([&now] { return now; });
    FeedbackBook feedback;
    scenario.setFeedback(&feedback);
    bridge::StateDesk desk({scenario, feedback, profile, talk, marks, before, "test", "abc"});
    Nobody recognizer;
    brain::SilentVoice voice;
    bridge::LocalBrainLink link(scenario, recognizer, voice, 16000);
    link.setAsyncRecognition(false);
    core::ToyCore core(board.board(), {}, &link);
    core.begin();
    core.tick();
    CHECK(contains(link.lastSaid().text, "Маша"));
    link.turn(std::vector<int16_t>(16000), 16000);
    CHECK_EQ(scenario.context().gameKind, "riddle");
    CHECK_EQ(desk.undoable(now), "");
    const std::string hers = desk.save(now);
    CHECK(contains(hers, "game.kind=riddle"));

    // A wrong file leaves her alone.
    CHECK(!desk.load("{}", false, now).empty());
    CHECK_EQ(desk.save(now).substr(hers.find("\"origin\"")), hers.substr(hers.find("\"origin\"")));

    CHECK_EQ(desk.load(bridge::writeState(saved()), false, now), "");
    core.beginAgain();
    core.tick();
    CHECK_EQ(scenario.profile().childName, "Андрюша");
    CHECK(contains(link.lastSaid().text, "Андрюша"));
    CHECK(scenario.context().gameKind != "riddle");  // that was hers
    CHECK(feedback.notes().size() == 1);
    CHECK_EQ(scenario.context().recent.empty() ? "" : scenario.context().recent.front().child, "привет");
    CHECK(contains(desk.undoable(now), "\"child\":\"Маша\""));

    CHECK_EQ(desk.undo(now), "");
    core.beginAgain();
    core.tick();
    CHECK_EQ(scenario.profile().childName, "Маша");
    CHECK(feedback.empty());
    CHECK_EQ(scenario.context().gameKind, "riddle");  // on with it
    CHECK(contains(desk.undoable(now), "\"child\":\"Андрюша\""));  // the way back has a way back

    // "Start over" forgets the child, but keeps a copy, and a toy that has
    // hardly met the next child does not push it out. Seven days later it goes.
    scenario.reset();
    core.beginAgain();
    core.tick();
    CHECK(scenario.profile().childName.empty());
    CHECK(contains(desk.undoable(now), "\"child\":\"Маша\""));
    scenario.answer("Петя");
    scenario.answer("да");
    CHECK_EQ(scenario.profile().childName, "Петя");
    scenario.reset();
    CHECK(contains(desk.undoable(now), "\"child\":\"Маша\""));
    CHECK_EQ(desk.undo(now), "");
    core.beginAgain();
    core.tick();
    CHECK_EQ(scenario.profile().childName, "Маша");
    const std::string today = brain::isoUtcNow().substr(0, 10);
    profile.save(masha.serialize());
    CHECK_EQ(desk.load(bridge::writeState(saved()), false, now), "");
    desk.tidy(brain::addDays(today, 6));
    CHECK(!desk.undoable(now).empty());
    desk.tidy(brain::addDays(today, 9));
    CHECK_EQ(desk.undoable(now), "");
}

// A store that is full.
class Full : public brain::MemoryProfileStore {
public:
    bool save(const std::string& t) override { return !full && MemoryProfileStore::save(t); }
    bool full = false;
};

void testFullDisk() {
    Full profile, marks;
    brain::MemoryProfileStore talk, before;
    ChildProfile p;
    p.childName = "Маша";
    profile.save(p.serialize());
    brain::IntroductionScenario scenario(profile, Lang::Ru);
    FeedbackBook feedback;
    bridge::StateDesk desk({scenario, feedback, profile, talk, marks, before, "test", ""});
    marks.full = true;
    CHECK(!desk.load(bridge::writeState(saved()), false, "2026-12-24T12:05").empty());
    std::string text;
    profile.load(text);
    CHECK_EQ(ChildProfile::parse(text).childName, "Маша");
    CHECK(feedback.empty());
}

void testCommand() {
    brain::MemoryProfileStore profile, talk, marks, before;
    brain::IntroductionScenario scenario(profile, Lang::Ru);
    FeedbackBook feedback;
    bridge::StateDesk desk({scenario, feedback, profile, talk, marks, before, "test", ""});
    const std::string now = "2026-12-20T12:00";
    const auto ask = [&](const std::string& what, const std::string& text, bool& changed) {
        brain::json::Value m, a;
        CHECK(brain::json::parse("{\"do\":\"" + what + "\",\"text\":" + brain::json::quote(text) + ",\"asIfNow\":true}", m));
        CHECK(brain::json::parse("{" + desk.command(m, now, changed) + "}", a));
        return a;
    };
    bool changed = true;
    const std::string file = bridge::writeState(saved());
    auto a = ask("look", file, changed);
    CHECK(a["ok"].boolean() && !changed);
    CHECK_EQ(a["about"].getString("child"), "Андрюша");
    CHECK(a["about"]["facts"].num() == 5 && a["about"]["games"].num() == 13 && a["about"]["marks"].num() == 1);
    CHECK(a["about"]["minutesAgo"].num() == -1);  // from later than now
    a = ask("load", file, changed);
    CHECK(a["ok"].boolean() && changed);
    a = ask("save", "", changed);
    CHECK(!changed && contains(a.getString("text"), "2026-12-13|pets|"));
    CHECK(ask("undoable", "", changed)["about"].isNull());  // nobody was known before
    CHECK(!ask("load", "x", changed)["ok"].boolean() && !changed);
    const auto n = ask("stats", "", changed)["about"];
    CHECK(!changed && n["facts"].num() == 5 && n["most"].num() == 300 && n["marks"].num() == 1 && n["bytes"].num() > 100);
    double byTopic = 0;
    for (const auto& t : n["topics"].items()) byTopic += t.items()[1].num();
    CHECK(byTopic + n["concerns"].num() == n["facts"].num());
    CHECK(n["real"].num() + n["imagined"].num() + n["past"].num() + n["over"].num() + n["concerns"].num() == n["facts"].num());
    CHECK(ask("forget", "", changed)["ok"].boolean() && changed);
    CHECK_EQ(ask("undoable", "", changed)["about"].getString("child"), "Андрюша");
    CHECK(ask("undo", "", changed)["ok"].boolean() && changed);
    CHECK(contains(ask("save", "", changed).getString("text"), "Андрюша"));
    CHECK(!ask("dance", "", changed)["ok"].boolean());
}

}  // namespace

int main() {
    testNothingLost();
    testMovedDates();
    testRefused();
    testLiveToy();
    testFullDisk();
    testCommand();
    std::printf("state tests: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
