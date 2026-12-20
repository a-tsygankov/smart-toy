// Tests of the local brain: RU/EN understanding, the introduction scenario,
// the profile, and the scenario running through the core on the sim board.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "sim_board.hpp"
#include "sim_speech.hpp"
#include "sim_stt.hpp"
#include "sim_support.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/mood.hpp"
#include "toy/brain/nlu.hpp"
#include "toy/bridge/local_brain_link.hpp"
#include "toy/core/text.hpp"
#include "toy/core/toy_core.hpp"

using namespace toy;
using brain::Lang;
using brain::Step;

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b)                                                                                       \
    do {                                                                                                     \
        const auto& va = (a);                                                                                \
        const auto& vb = (b);                                                                                \
        if (!(va == vb)) {                                                                                   \
            std::fprintf(stderr, "  FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b);                    \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)

void testGuessMood() {
    using brain::Mood;
    brain::Reply r;
    r.say = "Как тебя зовут?";
    CHECK(brain::guessMood(r, nullptr) == Mood::Curious);
    r.say = "Привет! Я твоя новая игрушка.";
    CHECK(brain::guessMood(r, nullptr) == Mood::Happy);
    r.say = "Ого, настоящий динозавр";
    CHECK(brain::guessMood(r, nullptr) == Mood::Surprised);
    r.say = "Hello, Sam.";
    r.scene.kind = brain::SceneKind::Celebrate;
    CHECK(brain::guessMood(r, nullptr) == Mood::Excited);
    r.scene.kind = brain::SceneKind::Eyes;
    CHECK(brain::guessMood(r, nullptr) == Mood::Neutral);
    // The LLM's mood wins over the words; a concern always gets care.
    brain::Understanding u;
    u.mood = Mood::Sad;
    CHECK(brain::guessMood(r, &u) == Mood::Sad);
    u.concern = true;
    CHECK(brain::guessMood(r, &u) == Mood::Caring);
    // A game answer without a mood: right is excited, wrong is curious.
    brain::Understanding g;
    g.correct = true;
    CHECK(brain::guessMood(r, &g) == Mood::Excited);
    g.correct = false;
    CHECK(brain::guessMood(r, &g) == Mood::Curious);
}

void testText() {
    CHECK_EQ(brain::lower("МАША Ёлка"), std::string("маша ёлка"));
    CHECK_EQ(brain::matchKey("Ёжик"), std::string("ежик"));
    CHECK_EQ(brain::capitalizeWords("анна-мария"), std::string("Анна-Мария"));
    CHECK_EQ(brain::capitalizeWords("mister fluffy"), std::string("Mister Fluffy"));
    const auto w = brain::words("Ну, меня зовут... Маша!");
    CHECK_EQ(w.size(), size_t(4));
    CHECK_EQ(w.back(), std::string("маша"));
}

void testNames() {
    CHECK_EQ(brain::parseName("Меня зовут Маша"), std::string("Маша"));
    CHECK_EQ(brain::parseName("маша"), std::string("Маша"));
    CHECK_EQ(brain::parseName("Привет! Я Петя"), std::string("Петя"));
    CHECK_EQ(brain::parseName("моё имя Ёлка"), std::string("Елка"));  // ё folds for matching
    CHECK_EQ(brain::parseName("нет, Даша"), std::string("Даша"));
    CHECK_EQ(brain::parseName("my name is sam"), std::string("Sam"));
    CHECK_EQ(brain::parseName("I'm Lily"), std::string("Lily"));
    CHECK_EQ(brain::parseName("um, it's Tom"), std::string("Tom"));
    CHECK(brain::parseName("я не знаю").empty());
    CHECK(brain::parseName("5").empty());
    CHECK(brain::parseName("").empty());

    CHECK_EQ(brain::parseNickname("я назову тебя Пушок"), std::string("Пушок"));
    CHECK_EQ(brain::parseNickname("ты будешь Зайка"), std::string("Зайка"));
    CHECK_EQ(brain::parseNickname("пусть будет Мистер Пух"), std::string("Мистер Пух"));
    CHECK_EQ(brain::parseNickname("let's call you mister fluffy"), std::string("Mister Fluffy"));
    CHECK_EQ(brain::parseNickname("Bobo"), std::string("Bobo"));
}

// Names with their owners, from the board on December 20 and similar.
void testNameClaims() {
    auto c = brain::parseNameClaims("Меня зовут Андрюша, а тебя зовут Киса?");
    CHECK_EQ(c.child, std::string("Андрюша"));
    CHECK_EQ(c.toy, std::string("Киса"));
    c = brain::parseNameClaims("Тебя зовут Киса, а меня зовут Андрюша.");
    CHECK_EQ(c.child, std::string("Андрюша"));
    CHECK_EQ(c.toy, std::string("Киса"));
    c = brain::parseNameClaims("Меня зовут Андрюша, а тебя Киса");
    CHECK_EQ(c.toy, std::string("Киса"));
    c = brain::parseNameClaims("Андрюша меня зовут.");
    CHECK_EQ(c.child, std::string("Андрюша"));
    CHECK(c.toy.empty());
    c = brain::parseNameClaims("А тебя зовут Киса?");
    CHECK(c.child.empty());
    CHECK_EQ(c.toy, std::string("Киса"));
    c = brain::parseNameClaims("давай звать тебя Пушок");
    CHECK_EQ(c.toy, std::string("Пушок"));
    c = brain::parseNameClaims("my name is Sam and you're Bobo");
    CHECK_EQ(c.child, std::string("Sam"));
    CHECK_EQ(c.toy, std::string("Bobo"));
    c = brain::parseNameClaims("а тебя как зовут?");
    CHECK(c.toy.empty());
    c = brain::parseNameClaims("а ты кто?");
    CHECK(c.toy.empty());

    // The child's name, not the toy's, and the other way round.
    CHECK_EQ(brain::parseName("Меня зовут Андрюша, а тебя зовут Киса?"), std::string("Андрюша"));
    CHECK(brain::parseName("А тебя зовут Киса?").empty());
    CHECK_EQ(brain::parseName("Андрюша меня зовут"), std::string("Андрюша"));
    CHECK_EQ(brain::parseName("Меня зовут Маша, правильно"), std::string("Маша"));
    CHECK(brain::parseName("Ку-ку, ты меня слышишь?").empty());
    CHECK_EQ(brain::parseNickname("Тебя зовут Киса, а меня зовут Андрюша."), std::string("Киса"));
    CHECK(brain::parseNickname("Андрюша меня зовут.").empty());
}

void testYesNoAgeColour() {
    // More ways to agree or disagree.
    for (const char* yes : {"угу", "ага-ага", "да-да", "конечно", "именно", "это я", "всё так", "так и есть", "хорошо",
                            "ладно", "mm-hmm", "that's me", "exactly"})
        CHECK(brain::parseYesNo(yes) == brain::YesNo::Yes);
    for (const char* no : {"неа", "не-а", "не так", "ты ошибся", "перепутала", "да нет", "неправда"})
        CHECK(brain::parseYesNo(no) == brain::YesNo::No);
    // Ages said the way children say them.
    CHECK(brain::parseAge("почти шесть") == 5);
    CHECK(brain::parseAge("мне скоро шесть") == 5);
    CHECK(brain::parseAge("шестой год") == 5);
    CHECK(brain::parseAge("пошёл шестой") == 5);
    CHECK(brain::parseAge("almost six") == 5);
    CHECK(brain::parseAge("мне пять, а тебе?") == 5);
    CHECK(brain::parseAge("5лет") == 5);

    CHECK(brain::parseYesNo("да") == brain::YesNo::Yes);
    CHECK(brain::parseYesNo("ага, правильно") == brain::YesNo::Yes);
    CHECK(brain::parseYesNo("нет") == brain::YesNo::No);
    CHECK(brain::parseYesNo("нет, Даша") == brain::YesNo::No);
    CHECK(brain::parseYesNo("yeah") == brain::YesNo::Yes);
    CHECK(brain::parseYesNo("nope") == brain::YesNo::No);
    CHECK(brain::parseYesNo("не знаю") == brain::YesNo::Unclear);
    CHECK(brain::parseYesNo("банан") == brain::YesNo::Unclear);

    CHECK(brain::parseAge("мне пять лет") == 5);
    CHECK(brain::parseAge("5") == 5);
    CHECK(brain::parseAge("мне 4 года") == 4);
    CHECK(brain::parseAge("шесть с половиной") == 6);
    CHECK(brain::parseAge("I'm three") == 3);
    CHECK(brain::parseAge("six and a half") == 6);
    CHECK(!brain::parseAge("не знаю"));
    CHECK_EQ(std::string(brain::ruYears(1)), std::string("год"));
    CHECK_EQ(std::string(brain::ruYears(3)), std::string("года"));
    CHECK_EQ(std::string(brain::ruYears(5)), std::string("лет"));
    CHECK_EQ(std::string(brain::ruYears(11)), std::string("лет"));
    CHECK_EQ(std::string(brain::ruYears(21)), std::string("год"));

    auto colour = [](const char* s) {
        const brain::Colour* c = brain::parseColour(s);
        return std::string(c ? c->id : "");
    };
    CHECK_EQ(colour("синий"), std::string("blue"));
    CHECK_EQ(colour("мой любимый цвет розовый"), std::string("pink"));
    CHECK_EQ(colour("жёлтенький"), std::string("yellow"));
    CHECK_EQ(colour("Зелёный!"), std::string("green"));
    CHECK_EQ(colour("голубой"), std::string("lightblue"));
    CHECK_EQ(colour("I like light blue"), std::string("lightblue"));
    CHECK_EQ(colour("purple"), std::string("purple"));
    CHECK_EQ(colour("белка"), std::string(""));  // a squirrel is not white
    CHECK_EQ(colour("pink pls"), std::string("pink"));

    CHECK_EQ(brain::parseFreeAnswer("я люблю котиков"), std::string("котиков"));
    CHECK_EQ(brain::parseFreeAnswer("моё любимое животное кошка"), std::string("кошка"));
    CHECK_EQ(brain::parseFreeAnswer("I like dogs"), std::string("dogs"));

    CHECK(brain::detectLanguage("my name is Sam") == Lang::En);
    CHECK(brain::detectLanguage("меня зовут Маша") == Lang::Ru);
    CHECK(!brain::detectLanguage("Маша Sam"));
    CHECK(brain::isRestartRequest("давай заново"));
    CHECK(brain::languageRequest("говори по-английски") == Lang::En);
}

void testProfileRoundTrip() {
    brain::ChildProfile p;
    p.lang = Lang::En;
    p.childName = "Маша";
    p.toyName = "Пушок";
    p.age = 5;
    p.colourId = "blue";
    p.animal = "котики";
    p.introduced = true;
    const brain::ChildProfile q = brain::ChildProfile::parse(p.serialize());
    CHECK(q.lang == Lang::En);
    CHECK_EQ(q.childName, p.childName);
    CHECK_EQ(q.toyName, p.toyName);
    CHECK_EQ(q.age, 5);
    CHECK_EQ(q.colourId, p.colourId);
    CHECK_EQ(q.animal, p.animal);
    CHECK(q.introduced);
}

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

void testScenarioRussian() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    brain::Reply r = s.start();
    CHECK(r.expectAnswer);
    CHECK(contains(r.say, "Как тебя зовут?"));
    CHECK(s.step() == Step::AskName);

    r = s.answer("");  // nothing recognised
    CHECK(r.expectAnswer);
    CHECK(s.step() == Step::AskName);

    r = s.answer("Меня зовут Маша");
    CHECK(s.step() == Step::ConfirmName);
    CHECK(r.scene.kind == brain::SceneKind::Caption);
    CHECK_EQ(r.scene.text, std::string("Маша"));

    r = s.answer("нет, Даша");  // correction with a new name
    CHECK(s.step() == Step::ConfirmName);
    CHECK_EQ(r.scene.text, std::string("Даша"));
    r = s.answer("да");
    CHECK(s.step() == Step::AskToyName);
    CHECK_EQ(s.profile().childName, std::string("Даша"));

    r = s.answer("я назову тебя Пушок");
    CHECK(s.step() == Step::ConfirmToyName);
    r = s.answer("ага");
    CHECK(s.step() == Step::AskAge);
    CHECK(r.scene.kind == brain::SceneKind::Celebrate);
    CHECK(contains(r.say, "Даша, а сколько тебе лет?"));

    r = s.answer("сто");  // not a number word we know
    CHECK(s.step() == Step::AskAge);
    r = s.answer("мне 4 года");
    CHECK(s.step() == Step::AskColour);
    CHECK(r.scene.kind == brain::SceneKind::Number);
    CHECK_EQ(r.scene.number, 4);
    CHECK(contains(r.say, "4 года!"));

    r = s.answer("розовый");
    CHECK(s.step() == Step::AskAnimal);
    CHECK(r.scene.kind == brain::SceneKind::Colour);
    CHECK(r.hasAccent);
    CHECK(contains(r.say, "розовые"));

    r = s.answer("кошка");
    CHECK(s.step() == Step::Done);
    CHECK(r.expectAnswer);  // offers a joke or a game
    CHECK(contains(r.say, "загадки"));
    CHECK(s.profile().introduced);
    CHECK(contains(r.say, "тебе 4 года"));

    // Next day: the toy remembers.
    brain::IntroductionScenario tomorrow(store, Lang::Ru);
    r = tomorrow.start();
    CHECK(tomorrow.step() == Step::Done);
    CHECK(contains(r.say, "Привет, Даша! Это я, Пушок!"));
    CHECK(r.hasAccent);

    // "Давай заново" forgets everything.
    r = tomorrow.answer("давай заново");
    CHECK(tomorrow.step() == Step::AskName);
    CHECK(tomorrow.profile().childName.empty());
}

// The introduction as it went on the board (December 20, 2026), with the fixes.
void testScenarioNamesBothWays() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.start();
    brain::Reply r = s.answer("Ку-ку, ты меня слышишь?");  // not a name
    CHECK(s.step() == Step::AskName);
    r = s.answer("Меня зовут Андрюша, а тебя зовут Киса?");
    CHECK(s.step() == Step::ConfirmName);
    CHECK_EQ(r.scene.text, std::string("Андрюша"));
    r = s.answer("ага");  // the toy's name was kept for after
    CHECK_EQ(s.profile().childName, std::string("Андрюша"));
    CHECK(s.step() == Step::ConfirmToyName);
    CHECK(contains(r.say, "Меня зовут Киса"));
    r = s.answer("угу");
    CHECK_EQ(s.profile().toyName, std::string("Киса"));
    CHECK(s.step() == Step::AskAge);
    r = s.answer("почти шесть");
    CHECK_EQ(s.profile().age, 5);

    // Confirming the child's name and naming the toy in one go.
    brain::MemoryProfileStore store2;
    brain::IntroductionScenario s2(store2, Lang::Ru);
    s2.start();
    s2.answer("Андрюша");
    CHECK(s2.step() == Step::ConfirmName);
    r = s2.answer("А тебя зовут Киса?");
    CHECK_EQ(s2.profile().childName, std::string("Андрюша"));
    CHECK(s2.step() == Step::ConfirmToyName);
    r = s2.answer("это я, а ты Киса, да");
    CHECK_EQ(s2.profile().toyName, std::string("Киса"));

    // A wrong name gets corrected later: "меня зовут ..." while naming the toy.
    brain::MemoryProfileStore store3;
    brain::IntroductionScenario s3(store3, Lang::Ru);
    s3.start();
    s3.answer("Киса");
    s3.answer("да");
    CHECK(s3.step() == Step::AskToyName);
    r = s3.answer("Тебя зовут Киса, а меня зовут Андрюша.");
    CHECK_EQ(s3.profile().childName, std::string("Андрюша"));
    CHECK(s3.step() == Step::ConfirmToyName);
    CHECK(contains(r.say, "Тебя зовут Андрюша"));
    CHECK(contains(r.say, "Меня зовут Киса"));
    r = s3.answer("Андрюша меня зовут.");  // no new toy name: it asks again
    CHECK(s3.step() == Step::ConfirmToyName);
    r = s3.answer("правильно");
    CHECK_EQ(s3.profile().toyName, std::string("Киса"));

    // Even after the introduction: "Моё имя Андрюша" fixes a wrong name.
    brain::MemoryProfileStore store4;
    brain::IntroductionScenario s4(store4, Lang::Ru);
    s4.start();
    for (const char* a : {"Киса", "да", "Пушок", "да", "пять", "синий", "коты"}) s4.answer(a);
    CHECK(s4.step() == Step::Done);
    CHECK_EQ(s4.profile().childName, std::string("Киса"));
    r = s4.answer("Моё имя Андрюша.");
    CHECK_EQ(s4.profile().childName, std::string("Андрюша"));
    CHECK(contains(r.say, "Тебя зовут Андрюша"));
}

// Starting the introduction over: after it, in the middle, and the names after.
void testScenarioReset() {
    for (const char* phrase : {"давай заново", "Давай познакомимся заново!", "давай начнём сначала", "забудь всё",
                               "давай снова познакомимся", "let's start over"})
        CHECK(brain::isRestartRequest(phrase));
    for (const char* phrase : {"повтори", "скажи ещё раз", "давай играть", "меня зовут Андрюша"})
        CHECK(!brain::isRestartRequest(phrase));

    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.start();
    for (const char* a : {"Киса", "да", "Пушок", "да", "пять", "синий", "коты"}) s.answer(a);
    CHECK(s.step() == Step::Done);
    CHECK(s.profile().introduced);

    // After the introduction: everything is forgotten, the greeting is the first one.
    brain::Reply r = s.answer("Давай познакомимся заново");
    CHECK(s.step() == Step::AskName);
    CHECK(s.profile().childName.empty());
    CHECK(s.profile().toyName.empty());
    CHECK(s.profile().age == 0);
    CHECK(!s.profile().introduced);
    CHECK(contains(r.say, "Как тебя зовут?"));
    CHECK(contains(r.say, "новая игрушка"));

    // The names, both in one sentence, then yes in other words.
    r = s.answer("Меня зовут Андрюша, а тебя Киса");
    CHECK(s.step() == Step::ConfirmName);
    r = s.answer("угу");
    CHECK_EQ(s.profile().childName, std::string("Андрюша"));
    CHECK(s.step() == Step::ConfirmToyName);
    r = s.answer("это я, а ты Киса, всё так");
    CHECK_EQ(s.profile().toyName, std::string("Киса"));
    CHECK(s.step() == Step::AskAge);

    // In the middle: a name half-confirmed and a toy name offered are dropped too.
    r = s.answer("начнём сначала");
    CHECK(s.step() == Step::AskName);
    CHECK(s.profile().childName.empty());
    r = s.answer("А тебя зовут Пушок?");  // the toy's name first
    CHECK(s.step() == Step::AskName);
    r = s.answer("Маша");
    CHECK(s.step() == Step::ConfirmName);
    r = s.answer("да");
    CHECK_EQ(s.profile().childName, std::string("Маша"));
    CHECK(s.step() == Step::ConfirmToyName);  // Пушок, kept from before her name
    CHECK(contains(r.say, "Меня зовут Пушок"));
    r = s.answer("начнём сначала");
    r = s.answer("Маша");
    r = s.answer("да");
    CHECK(s.step() == Step::AskToyName);  // the offered name went with the reset

    // The saved profile is wiped too: the next day starts from the beginning.
    s.answer("забудь всё");
    brain::IntroductionScenario tomorrow(store, Lang::Ru);
    r = tomorrow.start();
    CHECK(tomorrow.step() == Step::AskName);
    CHECK(contains(r.say, "новая игрушка"));
}

void testScenarioEnglishAndSwitching() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.start();
    brain::Reply r = s.answer("my name is Sam");  // a whole English sentence switches language
    CHECK(s.lang() == Lang::En);
    CHECK(contains(r.say, "Your name is Sam?"));
    r = s.answer("yes");
    r = s.answer("Bobo");
    r = s.answer("no");
    CHECK(s.step() == Step::AskToyName);
    r = s.answer("Fluffy");
    r = s.answer("yes");
    CHECK_EQ(s.profile().toyName, std::string("Fluffy"));
    r = s.answer("говори по-русски");
    CHECK(s.lang() == Lang::Ru);
    CHECK(contains(r.say, "Сколько тебе лет?"));

    // Silence twice: re-prompt, then give up politely.
    r = s.noAnswer();
    CHECK(r.expectAnswer);
    r = s.noAnswer();
    CHECK(!r.expectAnswer);
    CHECK(s.step() == Step::AskAge);

    // Three misses on an optional question move on.
    s.answer("банан");
    s.answer("банан");
    r = s.answer("банан");
    CHECK(s.step() == Step::AskColour);

    // Half-way profile resumes where it stopped.
    brain::IntroductionScenario later(store, Lang::En);
    r = later.start();
    CHECK(later.step() == Step::AskAge);
    CHECK(contains(r.say, "Sam"));
}

// The scenario through the real core on the sim board, with the babble voice.
void testThroughCore() {
    sim::SimConfig cfg;
    cfg.virtualTime = true;
    cfg.storageDir = "";
    sim::SimBoard board(cfg);
    sim::MicSource mic(sim::MicMode::Tone, 16000, 440.0f);
    bridge::HalProfileStore store(board.storage);
    brain::IntroductionScenario scenario(store, Lang::Ru);
    sim::ChildRecognizer recognizer(board, nullptr);
    brain::BabbleVoice voice;
    std::vector<std::string> log;
    bridge::LocalBrainLink link(scenario, recognizer, voice, 16000,
                                [&](const char* who, const std::string& t) { log.push_back(std::string(who) + ": " + t); });
    core::CoreConfig cc;
    core::ToyCore core(board.board(), cc, &link);
    core.begin();

    uint64_t played = 0;
    auto run = [&](uint64_t ms) {
        int16_t buf[128];
        for (uint64_t t = 0; t < ms; t += 5) {
            mic.pump(board.mic, board.clock.nowMs());
            core.tick();
            played += board.speaker.drain(buf, 80);
            board.clock.advance(5);
        }
    };
    auto untilIdle = [&]() {
        for (int i = 0; i < 6000 && core.status().mode != core::Mode::Idle; ++i) run(5);
    };
    auto say = [&](const std::string& words) {
        board.childSays.push_back(words);
        board.press(hal::InputKind::SqueezeDown);
        run(700);
        board.press(hal::InputKind::SqueezeUp);
        run(10);
    };

    run(10);
    CHECK(core.status().mode == core::Mode::Speaking);  // the toy opens the conversation
    // The mouth articulates: it opens and closes many times during the greeting.
    float maxOpen = 0.0f;
    int openings = 0;
    bool wasOpen = false;
    for (int i = 0; i < 6000 && core.status().mode == core::Mode::Speaking; ++i) {
        run(5);
        const float m = core.status().mouthOpen;
        maxOpen = std::max(maxOpen, m);
        const bool open = m > 0.3f;
        if (open && !wasOpen) ++openings;
        wasOpen = open;
    }
    CHECK(maxOpen > 0.6f);
    std::printf("  mouth: max %.2f, %d openings\n", maxOpen, openings);
    CHECK(openings > 20);
    run(200);
    CHECK(core.status().mouthOpen == 0.0f);  // closed once the toy is quiet
    untilIdle();
    CHECK(core.status().awaitingAnswer);
    CHECK(played > 16000);  // seconds of speech

    say("Маша");
    untilIdle();
    CHECK(core.status().scene.kind == core::SceneKind::Caption);
    CHECK_EQ(core.status().scene.text, std::string("Маша"));

    // A squeeze interrupts the toy mid-sentence; the answer still counts.
    say("да");
    run(300);
    CHECK(core.status().mode == core::Mode::Speaking);
    say("Пушок");
    untilIdle();
    CHECK(scenario.step() == Step::ConfirmToyName);

    // Physical stop silences the toy and keeps what it learned.
    say("да");
    run(200);
    board.press(hal::InputKind::StopPressed);
    run(20);
    CHECK(core.status().mode == core::Mode::Idle);
    CHECK(!board.speaker.started());
    CHECK_EQ(scenario.profile().toyName, std::string("Пушок"));

    // Nobody answers: the core tells the brain after the timeout.
    say("пять");
    untilIdle();
    CHECK(core.status().scene.kind == core::SceneKind::Number);
    const uint32_t before = core.status().replies;
    run(cc.answerTimeoutMs + 200);
    CHECK(core.status().replies == before + 1);

    say("синий");
    untilIdle();
    CHECK(core.status().scene.kind == core::SceneKind::Colour);
    // The display is blue behind the eyes.
    const auto& f = core.frame();
    const uint16_t corner = f[static_cast<size_t>(120) * 240 + 20];
    CHECK(corner == core::rgb565From(0x1E5BFF));

    say("котики");
    untilIdle();
    CHECK(scenario.step() == Step::Done);
    CHECK(core.status().scene.kind == core::SceneKind::Celebrate);

    std::vector<uint8_t> raw;
    CHECK(board.storage.get("brain.profile", raw));
    const std::string saved(raw.begin(), raw.end());
    CHECK(contains(saved, "child_name=Маша"));
    CHECK(contains(saved, "toy_name=Пушок"));
    CHECK(contains(saved, "colour=blue"));
    CHECK(log.size() >= 12);

    // Every line is kept with an id, so a grown-up can mark any recent one
    // (the online simulator), not only the last.
    const auto& said = link.saidHistory();
    CHECK(said.size() >= 6);
    CHECK_EQ(said.back().id, link.lastSaidId());
    CHECK_EQ(said.back().said.text, link.lastSaid().text);
    for (size_t i = 1; i < said.size(); ++i) CHECK(said[i].id == said[i - 1].id + 1);
    // The greeting came before the name; it is filled in once she gave it.
    CHECK_EQ(said.front().child, std::string("Маша"));
    CHECK_EQ(said.back().child, std::string("Маша"));
    CHECK(link.said(said.front().id) == &said.front());
    CHECK(link.said(0) == nullptr);
    CHECK(link.said(link.lastSaidId() + 1) == nullptr);
    // An early line marked "too hard" goes to the child who heard it then.
    const bridge::SaidRecord* early = nullptr;
    for (const auto& r : said)
        if (r.id != link.lastSaidId()) { early = &r; break; }
    CHECK(early != nullptr);
    if (early) {
        brain::FeedbackBook book;
        const auto n = book.mark(early->said, brain::MarkReason::TooHard, early->child, "", "", early->band, "2026-12-17");
        CHECK(n.has_value());
        if (n) {
            CHECK_EQ(n->line, early->said.text);
            CHECK_EQ(n->child, std::string("Маша"));
        }
    }
}

void testTextRendering() {
    CHECK(core::textWidth(core::FontSize::Large, "Маша") > 40);
    CHECK(core::textWidth(core::FontSize::Small, "Маша") < core::textWidth(core::FontSize::Large, "Маша"));
    const auto lines = core::wrapText(core::FontSize::Small, "Привет! Я твоя новая игрушка.", 100);
    CHECK(lines.size() >= 2);
    std::vector<uint16_t> fb(100 * 40, 0);
    core::drawText(fb, 100, 40, 2, 2, core::FontSize::Large, "Ёж", 0xFFFF);
    int lit = 0;
    for (uint16_t p : fb) lit += p != 0;
    CHECK(lit > 50);
}

}  // namespace

int main() {
    struct {
        const char* name;
        void (*fn)();
    } tests[] = {
        {"text", testText},
        {"guess mood", testGuessMood},
        {"names", testNames},
        {"names with their owners", testNameClaims},
        {"yes/no, age, colour", testYesNoAgeColour},
        {"profile round trip", testProfileRoundTrip},
        {"scenario ru", testScenarioRussian},
        {"scenario: names both ways, corrections", testScenarioNamesBothWays},
        {"scenario: starting over", testScenarioReset},
        {"scenario en and switching", testScenarioEnglishAndSwitching},
        {"scenario through the core", testThroughCore},
        {"text rendering", testTextRendering},
    };
    for (const auto& t : tests) {
        const int before = failures;
        t.fn();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    if (failures) std::printf("%d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
