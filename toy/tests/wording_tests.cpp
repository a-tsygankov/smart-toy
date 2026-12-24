// Tests of talk that fits the moment (ADR 0012): the book of wordings, the
// clock, small phrases said at any time, both names in one answer, greetings,
// small talk, and lines a model writes ahead of time.
#include <algorithm>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "toy/brain/introduction.hpp"
#include "toy/brain/llm.hpp"
#include "toy/brain/moment.hpp"
#include "toy/brain/nlu.hpp"
#include "toy/brain/wording.hpp"

using namespace toy;
using brain::DayPart;
using brain::Lang;
using brain::Line;
using brain::Step;
using brain::TalkAct;

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

#define CHECK_SAYS(reply, part)                                                                             \
    do {                                                                                                    \
        if (!contains((reply).say, part)) {                                                                 \
            std::fprintf(stderr, "  FAIL %s:%d: \"%s\" lacks \"%s\"\n", __FILE__, __LINE__, (reply).say.c_str(), \
                         std::string(part).c_str());                                                        \
            ++failures;                                                                                     \
        }                                                                                                   \
    } while (0)

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

std::string fill(std::string s, const brain::Slots& slots) {
    if (!s.empty() && s[0] == '*') s.erase(0, 1);
    for (const auto& [k, v] : slots) {
        const std::string key = std::string("{") + k + "}";
        for (size_t at = s.find(key); at != std::string::npos; at = s.find(key)) s.replace(at, key.size(), v);
    }
    return s;
}

// Whether the text holds any wording of a line.
bool says(const std::string& text, Line line, Lang lang, const brain::Slots& slots = {}) {
    for (const char* w : brain::Wording::all(line, lang))
        if (contains(text, fill(w, slots))) return true;
    return false;
}

const brain::Slots kMasha = {{"child", "Маша"}, {"toy", "Киса"}};

void testBook() {
    for (size_t i = 0; i < static_cast<size_t>(Line::Count_); ++i) {
        const Line l = static_cast<Line>(i);
        for (Lang lang : {Lang::Ru, Lang::En}) {
            const auto& all = brain::Wording::all(l, lang);
            std::set<std::string> distinct(all.begin(), all.end());
            if (all.empty() || !*all.front() || distinct.size() != all.size() || all.size() < 2) {
                std::fprintf(stderr, "  FAIL line %zu: %zu wordings, %zu distinct\n", i, all.size(), distinct.size());
                ++failures;
            }
            for (const std::string w : all) {
                CHECK(!w.empty() && w.back() != ' ');
                // The plain wording's slots are the only ones a line is given.
                for (size_t at = w.find('{'); at != std::string::npos; at = w.find('{', at + 1)) {
                    const std::string slot = w.substr(at, w.find('}', at) - at + 1);
                    if (slot == "{child}" || slot == "{toy}" || contains(all.front(), slot)) continue;
                    if (slot == "{fact}" || slot == "{name}" || slot == "{eyes}" || slot == "{n}") continue;
                    std::fprintf(stderr, "  FAIL unknown slot in \"%s\"\n", w.c_str());
                    ++failures;
                }
                for (const auto& x : brain::words(w))
                    for (const char* g : {"рад", "рада", "ждал", "ждала", "скучал", "скучала", "соскучился",
                                          "соскучилась", "готов", "готова", "умница", "большой", "большая"})
                        CHECK(x != g);
            }
        }
    }
}

void testChoosing() {
    brain::Wording w;
    // Plain until seeded.
    for (int i = 0; i < 5; ++i) CHECK(w.say(Line::Right, Lang::Ru) == brain::Wording::all(Line::Right, Lang::Ru)[0]);
    w.setSeed(7);
    // Every wording is used before one comes back, and never twice in a row.
    const size_t n = brain::Wording::all(Line::AskSlept, Lang::Ru).size();
    std::string last;
    for (int round = 0; round < 4; ++round) {
        std::set<std::string> seen;
        for (size_t i = 0; i < n - (round ? 1 : 0); ++i) {
            const std::string s = w.say(Line::AskSlept, Lang::Ru);
            CHECK(s != last);
            last = s;
            seen.insert(s);
        }
        CHECK(seen.size() == n - (round ? 1 : 0));
    }
    // Squeeze or no squeeze.
    for (int i = 0; i < 12; ++i) CHECK(contains(w.say(Line::PlayLater, Lang::Ru), "лапк"));
    w.setHandsFree(true);
    for (int i = 0; i < 12; ++i) {
        const std::string s = w.say(Line::PlayLater, Lang::Ru);
        CHECK(!contains(s, "лапк") && !contains(s, "*"));
    }
    // A marked wording is not said while others are left.
    const std::string marked = brain::Wording::all(Line::Right, Lang::En)[1];
    w.setBlocked([&](const std::string& s) { return s == marked; });
    for (int i = 0; i < 12; ++i) CHECK(w.say(Line::Right, Lang::En) != marked);
    // Short ones for the youngest.
    w.setYoung(true);
    for (int i = 0; i < 12; ++i)
        CHECK(brain::words(w.say(Line::WellDoneName, Lang::Ru, kMasha)).size() <= 3);
}

void testMoment() {
    CHECK(brain::dayPart("2026-12-23T08:10") == DayPart::Morning);
    CHECK(brain::dayPart("2026-12-23T12:00") == DayPart::Day);
    CHECK(brain::dayPart("2026-12-23T19:30") == DayPart::Evening);
    CHECK(brain::dayPart("2026-12-23T23:30") == DayPart::Night);
    CHECK(brain::dayPart("2026-12-23T03:00") == DayPart::Night);
    CHECK(brain::dayPart("") == DayPart::Unknown);
    CHECK(brain::dayPart("yesterday") == DayPart::Unknown);
    CHECK(brain::minutesBetween("2026-12-31T23:50", "2027-01-01T00:20") == 30);
    CHECK(brain::minutesBetween("2026-12-23T08:10", "2026-12-23T08:00") == -1);
    CHECK(brain::minutesBetween("", "2026-12-23T08:00") == -1);
    CHECK(brain::describeMoment("2026-12-23T08:10") == "Wednesday morning, 2026-12-23, 08:10");
}

void testTalkActs() {
    const std::vector<std::pair<const char*, TalkAct>> k = {
        {"Что?", TalkAct::Repeat}, {"повтори, пожалуйста", TalkAct::Repeat}, {"Я не расслышала", TalkAct::Repeat},
        {"What?", TalkAct::Repeat}, {"can you repeat that please", TalkAct::Repeat},
        {"подожди", TalkAct::Wait}, {"Hold on!", TalkAct::Wait},
        {"Доброе утро!", TalkAct::Hello}, {"привет, Киса!", TalkAct::Hello}, {"Привет, как дела?", TalkAct::HowAreYou},
        {"Пока, Киса!", TalkAct::Bye}, {"Спокойной ночи", TalkAct::GoodNight}, {"пока, спокойной ночи", TalkAct::GoodNight},
        {"Спасибо большое!", TalkAct::Thanks}, {"я тебя люблю", TalkAct::Love}, {"А как тебя зовут?", TalkAct::AskToyName},
        {"как меня зовут?", TalkAct::AskOwnName}, {"good night", TalkAct::GoodNight},
        // Answers and stories, not small phrases.
        {"привет, я Маша", TalkAct::None}, {"что лучше, кошка или собака", TalkAct::None}, {"пока не хочу", TalkAct::None},
        {"мы пошли гулять и было здорово", TalkAct::None}, {"Маша", TalkAct::None}, {"", TalkAct::None},
        {"я люблю тебя и маму и мороженое", TalkAct::None}, {"I love cats", TalkAct::None}};
    for (const auto& [text, want] : k) {
        const TalkAct got = brain::talkAct(text, "Киса");
        if (got == want) continue;
        std::fprintf(stderr, "  FAIL \"%s\": %s, not %s\n", text, brain::toString(got), brain::toString(want));
        ++failures;
    }
    using brain::Feeling;
    const std::vector<std::pair<const char*, Feeling>> f = {
        {"хорошо", Feeling::Good}, {"Отлично, а ты?", Feeling::Good}, {"не очень", Feeling::Bad}, {"плохо", Feeling::Bad},
        {"мне снился страшный сон", Feeling::Bad}, {"нормально", Feeling::Good}, {"неплохо", Feeling::Good},
        {"good", Feeling::Good}, {"not good", Feeling::Bad}, {"I'm tired and sad", Feeling::Bad},
        {"я видел трактор", Feeling::Unclear}};
    for (const auto& [text, want] : f) {
        if (brain::parseFeeling(text) == want) continue;
        std::fprintf(stderr, "  FAIL feeling \"%s\"\n", text);
        ++failures;
    }
    for (const char* m : {"может быть", "наверное", "maybe", "not sure"}) CHECK(brain::isMaybe(m));
    for (const char* m : {"да", "нет", "Маша", "yes"}) CHECK(!brain::isMaybe(m));
    for (const char* y : {"почему бы и нет", "ещё бы", "конечно", "sure", "why not", "хочу"})
        if (brain::parseYesNo(y) != brain::YesNo::Yes) {
            std::fprintf(stderr, "  FAIL yes \"%s\"\n", y);
            ++failures;
        }
    for (const char* n : {"не хочу", "ни за что", "неа", "nope", "no way"})
        if (brain::parseYesNo(n) != brain::YesNo::No) {
            std::fprintf(stderr, "  FAIL no \"%s\"\n", n);
            ++failures;
        }
}

// Both names in one answer, in many forms, and one question to confirm them.
void testBothNames() {
    struct Case {
        Lang lang;
        const char* text;
        const char* child;
        const char* toy;
    };
    const std::vector<Case> k = {
        {Lang::Ru, "Меня зовут Андрей, а тебя - Киса", "Андрей", "Киса"},
        {Lang::Ru, "Меня зовут Андрей, а тебя Киса", "Андрей", "Киса"},
        {Lang::Ru, "меня андрей зовут а тебя киса", "Андрей", "Киса"},
        {Lang::Ru, "Я Андрей, а ты Киса", "Андрей", "Киса"},
        {Lang::Ru, "Я Андрей, ты Киса", "Андрей", "Киса"},
        {Lang::Ru, "Меня Андрей, тебя Киса", "Андрей", "Киса"},
        {Lang::Ru, "Привет! Я Андрей, а ты будешь Киса", "Андрей", "Киса"},
        {Lang::Ru, "Ты Киса, а я Андрей", "Андрей", "Киса"},
        {Lang::Ru, "моё имя Андрей, а твоё имя Киса", "Андрей", "Киса"},
        {Lang::Ru, "зови меня Андрюша, а я буду звать тебя Киса", "Андрюша", "Киса"},
        {Lang::En, "My name is Sam and yours is Bobo", "Sam", "Bobo"},
        {Lang::En, "I'm Sam, and you are Bobo", "Sam", "Bobo"},
        {Lang::En, "I'm Sam and I'll call you Bobo", "Sam", "Bobo"},
        {Lang::En, "You're Bobo and I'm Sam", "Sam", "Bobo"}};
    for (const auto& c : k) {
        brain::MemoryProfileStore store;
        brain::IntroductionScenario s(store, c.lang);
        s.start();
        const brain::Reply asked = s.answer(c.text);
        const bool both = s.step() == Step::ConfirmName && contains(asked.say, c.child) && contains(asked.say, c.toy);
        s.answer(c.lang == Lang::Ru ? "да" : "yes");
        if (both && s.profile().childName == c.child && s.profile().toyName == c.toy && s.step() == Step::AskAge) continue;
        std::fprintf(stderr, "  FAIL both names \"%s\": asked \"%s\", child=%s toy=%s\n", c.text, asked.say.c_str(),
                     s.profile().childName.c_str(), s.profile().toyName.c_str());
        ++failures;
    }

    auto fresh = [](brain::IntroductionScenario& s) {
        s.start();
        s.answer("Меня зовут Андрей, а тебя - Киса");
    };
    {  // One of the two corrected: both are asked again.
        brain::MemoryProfileStore store;
        brain::IntroductionScenario s(store, Lang::Ru);
        fresh(s);
        brain::Reply r = s.answer("нет, тебя зовут Пушок");
        CHECK(s.step() == Step::ConfirmName);
        CHECK_SAYS(r, "Андрей");
        CHECK_SAYS(r, "Пушок");
        r = s.answer("да");
        CHECK(s.profile().childName == "Андрей" && s.profile().toyName == "Пушок");
    }
    {
        brain::MemoryProfileStore store;
        brain::IntroductionScenario s(store, Lang::Ru);
        fresh(s);
        brain::Reply r = s.answer("нет, я Даша");
        CHECK_SAYS(r, "Даша");
        CHECK_SAYS(r, "Киса");
        s.answer("верно");
        CHECK(s.profile().childName == "Даша" && s.profile().toyName == "Киса");
    }
    {  // A plain no: one at a time.
        brain::MemoryProfileStore store;
        brain::IntroductionScenario s(store, Lang::Ru);
        fresh(s);
        s.answer("нет");
        CHECK(s.step() == Step::AskName);
        s.answer("Андрей");
        s.answer("да");
        CHECK(s.step() == Step::AskToyName);
    }
    {  // Not sure, then the question again; "да" still works.
        brain::MemoryProfileStore store;
        brain::IntroductionScenario s(store, Lang::Ru);
        fresh(s);
        CHECK(s.certainty("может быть") == brain::Certainty::Sure);
        brain::Reply r = s.answer("может быть");
        CHECK(s.step() == Step::ConfirmName && r.expectAnswer);
        CHECK_SAYS(r, "Киса");
        s.answer("да, Киса");
        CHECK(s.profile().toyName == "Киса" && s.step() == Step::AskAge);
    }
    {  // The age said along is kept, and not asked again.
        brain::MemoryProfileStore store;
        brain::IntroductionScenario s(store, Lang::Ru);
        s.start();
        s.answer("Меня зовут Маша, мне пять лет");
        CHECK(s.step() == Step::ConfirmName);
        s.answer("да");
        s.answer("Киса");
        const brain::Reply r = s.answer("да");
        CHECK(s.profile().age == 5);
        CHECK(s.step() == Step::AskColour);
        CHECK_SAYS(r, "5");
    }
}

// Small phrases during the introduction do not cost a miss.
void testActsInIntro() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.setSeed(5);
    const std::string first = s.start().say;
    for (int i = 0; i < 5; ++i) {
        const brain::Reply r = s.answer(i % 2 ? "Что?" : "Привет!");
        CHECK(r.expectAnswer && s.step() == Step::AskName);
        CHECK(says(r.say, Line::AskName, Lang::Ru));
    }
    CHECK(!s.answer("подожди").expectAnswer);
    CHECK(s.step() == Step::AskName);
    s.answer("Маша");
    CHECK(s.step() == Step::ConfirmName);
    CHECK(first != s.answer("что?").say);
}

brain::ChildProfile masha() {
    brain::ChildProfile p;
    p.lang = Lang::Ru;
    p.childName = "Маша";
    p.toyName = "Киса";
    p.age = 5;
    p.colourId = "blue";
    p.animal = "кошки";
    p.introduced = true;
    return p;
}

struct Talk {
    brain::MemoryProfileStore store;
    std::string now;
    brain::IntroductionScenario s{store, Lang::Ru};
    Talk(const brain::ChildProfile& p, const std::string& at, uint32_t seed) : now(at) {
        store.save(p.serialize());
        s.setClock([this] { return now; });
        s.setSeed(seed);
    }
};

void testGreetings() {
    std::set<std::string> mornings;
    for (uint32_t seed = 1; seed <= 12; ++seed) {
        brain::ChildProfile p = masha();
        p.lastTalk = "2026-12-22T19:00";
        auto hello = [&](const std::string& at) {
            Talk t(p, at, seed * 7919);
            return t.s.start();
        };
        brain::Reply r = hello("2026-12-23T08:10");
        mornings.insert(r.say);
        CHECK(r.expectAnswer && says(r.say, Line::HelloMorning, Lang::Ru, kMasha) && says(r.say, Line::AskSlept, Lang::Ru));
        r = hello("2026-12-23T18:30");
        CHECK(says(r.say, Line::HelloEvening, Lang::Ru, kMasha) && says(r.say, Line::AskDay, Lang::Ru));
        r = hello("2026-12-23T13:00");
        CHECK(says(r.say, Line::HelloDay, Lang::Ru, kMasha));
        r = hello("2026-12-23T22:30");
        CHECK(says(r.say, Line::HelloNight, Lang::Ru, kMasha) && says(r.say, Line::OfferLullaby, Lang::Ru));
        r = hello("2026-12-22T19:10");
        CHECK(says(r.say, Line::HelloSoon, Lang::Ru, kMasha));
        r = hello("2026-12-28T13:00");
        CHECK(says(r.say, Line::HelloLong, Lang::Ru, kMasha) && says(r.say, Line::AskHow, Lang::Ru));
    }
    CHECK(mornings.size() >= 6);

    // Night: "да" is the lullaby.
    brain::ChildProfile p = masha();
    Talk night(p, "2026-12-23T22:00", 3);
    night.s.start();
    CHECK(!night.s.answer("давай").perform.empty());

    // The first meeting has the hour too.
    brain::MemoryProfileStore none;
    brain::IntroductionScenario first(none, Lang::Ru);
    first.setSeed(9);
    first.setClock([] { return std::string("2026-12-23T08:10"); });
    CHECK(says(first.start().say, Line::HiMorning, Lang::Ru));

    // The talk is remembered with its time, and a new hello after a break is a greeting.
    Talk t(p, "2026-12-23T12:00", 4);
    t.s.start();
    t.s.answer("нет");
    CHECK(t.s.profile().lastTalk == "2026-12-23T12:00");
    brain::ChildProfile saved;
    std::string text;
    CHECK(t.store.load(text));
    CHECK(contains(text, "last_talk=2026-12-23T12:00"));
    t.now = "2026-12-23T18:00";
    CHECK(says(t.s.answer("Привет!").say, Line::HelloEvening, Lang::Ru, kMasha));
}

void testSmallTalk() {
    auto morning = [](uint32_t seed) {
        brain::ChildProfile p = masha();
        p.lastTalk = "2026-12-22T19:00";
        auto t = std::make_unique<Talk>(p, "2026-12-23T08:10", seed);
        t->s.start();
        return t;
    };
    auto t = morning(1);
    CHECK(!t->s.context().question.empty());
    brain::Reply r = t->s.answer("хорошо");
    CHECK(r.expectAnswer && says(r.say, Line::FeelGood, Lang::Ru));
    CHECK(t->s.answer("не хочу").say.size() > 0);

    t = morning(2);
    r = t->s.answer("плохо");
    CHECK(says(r.say, Line::FeelBad, Lang::Ru));
    t = morning(3);
    r = t->s.answer("Хорошо, а ты?");
    CHECK(says(r.say, Line::FeelGood, Lang::Ru) && says(r.say, Line::ToyFine, Lang::Ru));
    // A game is asked for instead.
    t = morning(4);
    r = t->s.answer("давай загадку");
    CHECK(t->s.context().gameKind == "riddle");
    // Silence: the offer, once; not "are you there".
    t = morning(5);
    r = t->s.noAnswer();
    CHECK(r.expectAnswer && !r.say.empty());
    // The model answers in its own words, then the toy offers something.
    t = morning(6);
    brain::Understanding u;
    u.intent = brain::Intent::Chat;
    u.reaction = "Пони во сне, как красиво!";
    r = t->s.answer("мне снился пони", &u);
    CHECK_SAYS(r, "Пони во сне, как красиво! ");
    CHECK(r.expectAnswer);
    u.reaction = "А какого цвета пони?";
    t = morning(7);
    r = t->s.answer("мне снился пони", &u);
    CHECK(r.say == u.reaction && r.expectAnswer);

    // Goodbyes and the like after the introduction.
    CHECK(!t->s.answer("Пока!").expectAnswer);
    CHECK_SAYS(t->s.answer("как меня зовут?"), "Маша");
    CHECK_SAYS(t->s.answer("как тебя зовут?"), "Киса");
    const std::string before = t->s.answer("спасибо").say;
    CHECK_SAYS(t->s.answer("что?"), before);
}

void testLooseChoices() {
    auto start = [](Talk& t) {
        t.s.start();
        t.s.answer("нет");
        return t.s.answer("давай поиграем");
    };
    for (const char* text : {"сам выбери", "не знаю", "может быть", "любую", "почему бы и нет", "ещё бы"}) {
        Talk t(masha(), "2026-12-23T13:00", 11);
        start(t);
        t.s.answer(text);
        if (t.s.context().gameKind.empty()) {
            std::fprintf(stderr, "  FAIL \"%s\" starts no game\n", text);
            ++failures;
        }
    }
    for (const char* text : {"потом", "не сейчас", "давай потом", "не хочу"}) {
        Talk t(masha(), "2026-12-23T13:00", 11);
        start(t);
        const brain::Reply r = t.s.answer(text);
        if (!t.s.context().gameKind.empty() || !says(r.say, Line::NoPlay, Lang::Ru)) {
            std::fprintf(stderr, "  FAIL \"%s\": %s\n", text, r.say.c_str());
            ++failures;
        }
    }
    // "Что?" in a game says the question again and keeps the game.
    Talk t(masha(), "2026-12-23T13:00", 12);
    t.s.start();
    t.s.answer("загадай загадку");
    const std::string q = t.s.context().gameQuestion;
    CHECK(!q.empty());
    CHECK_SAYS(t.s.answer("повтори"), q);
    CHECK(t.s.context().gameKind == "riddle");
    // In a game of turns the toy's own word comes along, however often it is asked.
    const std::string chain = t.s.answer("давай цепочку слов").say;
    CHECK(t.s.context().gameKind == "chain");
    CHECK_SAYS(t.s.answer("что?"), chain);
    const brain::Reply again = t.s.answer("повтори");
    CHECK_SAYS(again, chain);
    CHECK(again.say.size() < chain.size() + 60);
}

void testFreshLines() {
    brain::ChildProfile p = masha();
    p.memories.push_back({"2026-12-20", "pets", "Есть щенок Рекс."});
    p.avoidTopics = {"пауки"};
    Talk t(p, "2026-12-23T13:00", 21);
    t.s.start();
    t.s.answer("нет");
    const auto orders = t.s.wantedLines();
    CHECK(!orders.empty());
    CHECK(std::any_of(orders.begin(), orders.end(), [](const auto& o) { return o.id == "ask_about"; }));
    CHECK(t.s.wantedLines().empty());  // not again so soon

    const int kept = t.s.addLines({{"ask_about", "Как там щенок Рекс?"},
                                   {"ask_about", "Рекс хороший щенок."},          // no question
                                   {"hello_day", "Маша, как я рада!"},            // gives the toy a gender
                                   {"hello_day", "Маша, а у меня паук на носу!"},  // a topic to avoid
                                   {"hello_day", "Как дела?"},                    // a greeting must not ask
                                   {"hello_day", "Маша, солнышко, привет-привет!"},
                                   {"nonsense", "Привет!"}});
    CHECK(kept == 2);
    CHECK(t.s.profile().fresh.size() == 2);
    std::string text;
    t.store.load(text);

    // Said on another day, and used up.
    bool asked = false;
    for (uint32_t seed = 1; seed < 20 && !asked; ++seed) {
        brain::MemoryProfileStore store;
        store.save(text);
        brain::IntroductionScenario s(store, Lang::Ru);
        s.setClock([] { return std::string("2026-12-24T13:00"); });
        s.setSeed(seed);
        const brain::Reply r = s.start();
        if (!contains(r.say, "Как там щенок Рекс?")) continue;
        asked = true;
        CHECK(r.expectAnswer);
        CHECK(s.context().question == "Как там щенок Рекс?");
        std::string after;
        store.load(after);
        CHECK(!contains(after, "Рекс?"));
    }
    CHECK(asked);
    // Too old: dropped.
    brain::MemoryProfileStore store;
    store.save(text);
    brain::IntroductionScenario s(store, Lang::Ru);
    s.setClock([] { return std::string("2027-02-01T13:00"); });
    s.setSeed(3);
    s.start();
    CHECK(s.profile().fresh.empty());
    // Off without a seed.
    brain::IntroductionScenario plain(store, Lang::Ru);
    plain.start();
    CHECK(plain.wantedLines().empty());
}

class WriterHttp : public brain::HttpClient {
public:
    std::string body;
    int status = 200;
    int posts = 0;
    brain::HttpResponse request(const std::string& method, const std::string&, const Headers&, const std::string& b,
                                int) override {
        brain::HttpResponse r;
        r.status = 200;
        if (method == "GET") {
            r.body = "{\"data\":[{\"id\":\"openai/gpt-oss-20b\"}]}";
            return r;
        }
        ++posts;
        body = b;
        r.status = status;
        r.body = "{\"choices\":[{\"message\":{\"content\":\"{\\\"lines\\\":[{\\\"id\\\":\\\"praise\\\",\\\"text\\\":"
                 "\\\"Маша, вот это ум!\\\"},{\\\"id\\\":\\\"\\\"}]}\"}}]}";
        return r;
    }
};

void testWriter() {
    WriterHttp http;
    brain::LlmChain llm(http, brain::knownProviders([](const std::string& k) { return k == "GROQ_API_KEY" ? "k" : ""; }));
    brain::DialogueContext ctx;
    ctx.profile = masha();
    ctx.moment = "Wednesday morning, 08:10";
    CHECK(contains(brain::userMessage(ctx, "привет"), "\"now\":\"Wednesday morning, 08:10\""));
    const std::vector<brain::LineOrder> orders = {{"praise", "praise", 2}};
    CHECK(llm.write(ctx, orders).empty() && http.posts == 0);  // no provider looked up yet
    llm.prepare();
    CHECK(llm.write(ctx, {}).empty() && http.posts == 0);
    const auto lines = llm.write(ctx, orders);
    CHECK(lines.size() == 1 && lines[0].id == "praise" && lines[0].text == "Маша, вот это ум!");
    CHECK(contains(http.body, "praise"));
    CHECK(contains(llm.traceJson(), "wanted"));
    http.status = 429;  // out of quota: left alone, also by turns
    CHECK(llm.write(ctx, orders).empty());
    const int posts = http.posts;
    CHECK(llm.write(ctx, orders).empty() && http.posts == posts);
}

}  // namespace

int main() {
    struct {
        const char* name;
        void (*fn)();
    } tests[] = {
        {"every line has its wordings", testBook},
        {"choosing a wording", testChoosing},
        {"the moment", testMoment},
        {"small phrases, feelings, yes and no", testTalkActs},
        {"both names in one answer", testBothNames},
        {"small phrases in the introduction", testActsInIntro},
        {"greetings that fit the moment", testGreetings},
        {"small talk", testSmallTalk},
        {"loose answers to an offer", testLooseChoices},
        {"lines written ahead", testFreshLines},
        {"the writer", testWriter},
    };
    for (const auto& t : tests) {
        const int before = failures;
        t.fn();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    if (failures) std::printf("%d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
