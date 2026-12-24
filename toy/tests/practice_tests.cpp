// Maths practice that remembers (ADR 0018): numbers heard right, results noted
// only when they are known, hard sums back after 1, 3, 7, 14 and 30 days, and
// nothing kept below seven or when a grown-up switched it off.
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "toy/brain/companion.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/llm.hpp"
#include "toy/brain/nlu.hpp"
#include "toy/brain/practice.hpp"

using namespace toy;
using brain::addDays;
using brain::AgeBand;
using brain::ChildProfile;
using brain::Companion;
using brain::Lang;
using brain::Practice;
using brain::Sum;
using brain::SumOutcome;
using brain::Understanding;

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

const std::string kDay = "2026-12-24";

void testNumbers() {
    constexpr int none = -99999;
    const struct { const char* said; int want; } k[] = {
        {"сто двадцать", 120}, {"сто сорок четыре", 144}, {"двести", 200}, {"триста пять", 305}, {"сто", 100},
        {"двадцать восемь", 28}, {"это будет двадцать восемь", 28}, {"144", 144}, {"20 8", 28}, {"ноль", 0},
        {"минус пять", -5}, {"minus five", -5}, {"ну семь... нет, восемь", 8}, {"восемь, не семь", 8},
        {"seven, no, eight", 8}, {"три плюс четыре будет семь", 7}, {"семь, потому что три плюс четыре", 7},
        {"семью восемь пятьдесят шесть", 56}, {"семь умножить на четыре двадцать восемь", 28},
        {"двенадцать минус девять это три", 3}, {"seven times four is twenty eight", 28}, {"twenty-eight", 28},
        {"one hundred and twenty", 120}, {"two hundred five", 205}, {"a hundred", 100}, {"мне кажется, тринадцать", 13},
        {"почти семь", 7}, {"that's a hard one", none}, {"три четверти", none}, {"одна вторая", none},
        {"семь или восемь", none}, {"seven or eight", none}, {"семь умножить на четыре", none}, {"не семь", none},
        {"не знаю", none}, {"", none}, {"сколько будет двенадцать минус девять", none}, {"99999999999999", none}};
    for (const auto& c : k) {
        const int got = brain::parseNumberAnswer(c.said).value_or(none);
        if (got != c.want) {
            std::fprintf(stderr, "  FAIL \"%s\": %d, wanted %d\n", c.said, got, c.want);
            ++failures;
        }
    }
    // Every number up to 100 in words, as the sums can ask for it.
    const char* unit[] = {"", "один", "два", "три", "четыре", "пять", "шесть", "семь", "восемь", "девять"};
    const char* ten[] = {"", "", "двадцать", "тридцать", "сорок", "пятьдесят", "шестьдесят", "семьдесят", "восемьдесят", "девяносто"};
    for (int n = 20; n < 100; ++n)
        CHECK(brain::parseNumberAnswer(std::string(ten[n / 10]) + " " + unit[n % 10]) == n);
}

void testDays() {
    CHECK(addDays("2026-12-24", 0) == "2026-12-24");
    CHECK(addDays("2026-12-24", 7) == "2026-12-31");
    CHECK(addDays("2026-12-24", 14) == "2027-01-07");
    CHECK(addDays("2028-02-28", 1) == "2028-02-29");
    CHECK(addDays("2027-02-28", 1) == "2027-03-01");
    CHECK(addDays("2027-03-01", -1) == "2027-02-28");
    CHECK(addDays("soon", 1).empty() && addDays("", 1).empty() && addDays("2026-13-01", 1).empty());
}

const auto any = [](const Sum&) { return true; };

void testSchedule() {
    Practice p;
    const Sum s{'x', 7, 4};
    p.record(s, SumOutcome::Alone, kDay);
    CHECK(p.hard.empty() && p.months.size() == 1 && p.months[0].alone == 1);  // an easy one is only counted
    p.record(s, SumOutcome::Told, kDay);
    CHECK(p.hard.size() == 1 && !p.due(kDay, any));
    std::string day = kDay;
    for (const int gap : {1, 3, 7, 14, 30}) {
        CHECK(!p.due(addDays(day, gap - 1), any));
        day = addDays(day, gap);
        CHECK(p.due(day, any) && p.due(day, any)->same({'x', 4, 7}));
        p.record({'x', 4, 7}, SumOutcome::Alone, day);  // the other way round is the same sum
    }
    CHECK(p.hard.empty());  // five times alone: learnt

    // Too soon changes nothing; a slip starts again from tomorrow.
    p.record(s, SumOutcome::Helped, kDay);
    p.record(s, SumOutcome::Alone, kDay);
    CHECK(p.hard.size() == 1 && p.hard[0].stage == 0);
    p.record(s, SumOutcome::Alone, "2026-12-25");
    CHECK(p.hard[0].stage == 1 && p.hard[0].due == "2026-12-28");
    p.record(s, SumOutcome::Told, "2026-12-28");
    CHECK(p.hard[0].stage == 0 && p.hard[0].due == "2026-12-29");

    // 12-9 is not 9-12, no day means no note, and off means off.
    CHECK(!(Sum{'-', 12, 9}).same({'-', 9, 12}));
    Practice q;
    q.record(s, SumOutcome::Told, "");
    q.on = false;
    q.record(s, SumOutcome::Told, kDay);
    CHECK(q.hard.empty() && q.months.empty());

    // Never more than the limit.
    for (int a = 1; a < 100; ++a) p.record({'+', a, 1}, SumOutcome::Told, kDay);
    CHECK(p.hard.size() == Practice::kMaxHard);
}

void testExpiry() {
    Practice p;
    p.record({'+', 8, 5}, SumOutcome::Told, "2026-01-10");
    p.record({'+', 8, 6}, SumOutcome::Told, "2026-12-01");
    CHECK(!p.expire("2026-12-24"));
    CHECK(p.expire("2027-01-11"));
    CHECK(p.hard.size() == 1 && p.months.size() == 1 && p.months[0].month == "2026-12");
    CHECK(!p.expire("2027-11-30") && p.expire("2027-12-02") && p.hard.empty() && p.months.empty());
}

void testStorage() {
    ChildProfile a;
    a.practice.record({'x', 7, 4}, SumOutcome::Told, kDay);
    a.practice.record({'-', 12, 9}, SumOutcome::Helped, kDay);
    a.practice.on = false;
    const std::string text = a.serialize();
    CHECK(contains(text, "practice=0\nsum=7x4|0|2026-12-25|2026-12-24\n"));
    CHECK(contains(text, "maths=2026-12|x|0|0|1\nmaths=2026-12|-|0|1|0\n"));
    CHECK(ChildProfile::parse(text).serialize() == text);
    CHECK(!contains(ChildProfile{}.serialize(), "practice"));
    // Broken values are dropped, never misread.
    const ChildProfile b = ChildProfile::parse(
        "sum=7x|0|2026-12-25|2026-12-24\nsum=7x4|9|2026-12-25|2026-12-24\nsum=7x4|0|soon|2026-12-24\nsum=5-9|0|2026-12-25|2026-12-24\n"
        "sum=7x4\nsum=\nmaths=2026-12|x|-1|0|0\nmaths=2026-13|x|1|0|0\nmaths=2026-12|?|1|0|0\nmaths=|||\nmaths=2026-12|x|1|2\n");
    CHECK(b.practice.hard.empty() && b.practice.months.empty() && b.practice.on);
}

// A toy in one child's hands, on a given day.
struct Toy {
    brain::MemoryProfileStore store, talk;
    std::unique_ptr<brain::IntroductionScenario> s;
    std::string now;

    explicit Toy(int age, const std::string& at = "2026-12-24T16:00", bool on = true) {
        ChildProfile p;
        p.childName = "Маша";
        p.toyName = "Бобо";
        p.age = age;
        p.ageSet = at.substr(0, 10);
        p.colourId = "blue";
        p.animal = "коты";
        p.introduced = true;
        p.practice.on = on;
        store.save(p.serialize());
        restart(at);
    }
    void restart(const std::string& at) {
        now = at;
        s = std::make_unique<brain::IntroductionScenario>(store, Lang::Ru);
        s->setClock([this] { return now; });
        s->setTalkStore(&talk);
        s->setSeed(5);
        s->start();
    }
    std::string say(const std::string& text, const Understanding* u = nullptr) { return s->answer(text, u).say; }
    Practice saved() {
        std::string text;
        store.load(text);
        return ChildProfile::parse(text).practice;
    }
    std::string answer() const { return s->context().gameAnswer; }
};

void testInTheGame() {
    Toy toy(7);
    std::string r = toy.say("давай посчитаем");
    CHECK(contains(r, "Сколько будет"));
    const std::string hard = toy.s->context().gameQuestion;
    // Not a number, a doubtful one and the model's word alone are no results.
    toy.say("семь или восемь");
    Understanding yes;
    yes.correct = true;
    r = toy.say("ага", &yes);
    CHECK(!contains(r, "Правильно") && toy.saved().months.empty());
    // The toy says back what it heard.
    r = toy.say("девяносто девять");
    CHECK(contains(r, "99? Чуть меньше!") && toy.saved().months.empty());
    toy.say("девяносто восемь");
    CHECK(toy.saved().hard.size() == 1 && toy.saved().months.size() == 1 && toy.saved().months[0].told == 1);

    // "I said so": misheard, not a mistake.
    toy.say("девяносто девять");
    r = toy.say("я же сказала " + toy.answer());
    CHECK(contains(r, "Правильно") && toy.saved().hard.size() == 1);
    // After a hint it is help.
    r = toy.say("подскажи");
    CHECK(contains(r, "Конечно, помогу") && !contains(r, "Ответ"));
    toy.say(toy.answer());
    CHECK(toy.saved().hard.size() == 2);
    toy.say("хватит");

    // The next day it comes back as the second sum, also after a restart in between.
    toy.restart("2026-12-25T16:00");
    toy.say("давай посчитаем");
    r = toy.say(toy.answer());
    CHECK(contains(r, "Этот пример мы уже встречали. " + hard));
    toy.restart("2026-12-25T16:05");
    CHECK(toy.s->context().gameQuestion == hard);
    r = toy.say(toy.answer());
    CHECK(contains(r, "А раньше было трудно."));
    const Practice p = toy.saved();
    CHECK(p.hard.size() == 2 && (p.hard[0].stage == 1 || p.hard[1].stage == 1));

    // The notes stay here: a model sees the last exchanges, as ever, not the results.
    toy.say("хватит");
    const std::string sent = brain::userMessage(toy.s->context(), "привет");
    CHECK(!contains(sent, "sum=") && !contains(sent, "maths=") && !contains(sent, "2026-12|"));
}

void testWhoIsNoted() {
    for (const int age : {5, 6}) {
        Toy little(age);
        little.say("давай посчитаем");
        for (int i = 0; i < 6; ++i) little.say("не знаю");
        CHECK(little.saved().hard.empty() && little.saved().months.empty());
    }
    Toy off(8, "2026-12-24T16:00", false);
    off.say("давай посчитаем");
    for (int i = 0; i < 4; ++i) off.say("не знаю");
    CHECK(off.saved().hard.empty() && off.saved().months.empty() && !off.saved().on);
    off.s->reset();
    CHECK(!off.saved().on);  // "start over" does not switch it on again
}

void testEveryAge() {
    // Months of play: at most every other sum is an old one, the old ones fit
    // the band, and bigger sums only come once the small ones go well.
    for (const AgeBand band : {AgeBand::SevenEight, AgeBand::NinePlus}) {
        Practice p;
        bool tables = false;
        std::string day = "2026-01-01";
        for (int d = 0; d < 200; ++d, day = addDays(day, 1)) {
            Companion c(static_cast<uint32_t>(d + 1));
            c.setBand(band);
            c.setPractice(&p, day);
            const bool ready = p.readyForMore();
            auto r = c.turn("давай посчитаем", nullptr, Lang::Ru, "");
            int old = 0, asked = 0;
            for (int i = 0; i < 20 && r && c.playing(); ++i) {
                ++asked;
                old += contains(r->say, "уже встречали") ? 1 : 0;
                const bool times = contains(c.state().question, "умножить");
                tables = tables || times;
                if (band == AgeBand::SevenEight && !ready && !p.readyForMore()) CHECK(!times);
                // Every fifth sum is too hard.
                r = c.turn((d + i) % 5 ? c.state().answer : "не знаю", nullptr, Lang::Ru, "");
            }
            CHECK(asked == 6 && old <= 3);
        }
        CHECK(tables);
        CHECK(p.hard.size() <= Practice::kMaxHard);
    }
}

void testHints() {
    // A hint never says the answer.
    for (uint32_t seed = 1; seed < 200; ++seed)
        for (const Lang lang : {Lang::Ru, Lang::En}) {
            Companion c(seed);
            c.setBand(seed % 2 ? AgeBand::SevenEight : AgeBand::NinePlus);
            c.turn(lang == Lang::Ru ? "давай посчитаем" : "let's do some sums", nullptr, lang, "");
            const auto r = c.turn(lang == Lang::Ru ? "подскажи" : "give me a hint", nullptr, lang, "");
            CHECK(r && contains(r->say, c.state().question));
            const auto q = r ? r->say.find(c.state().question) : 0;
            const std::string hint = r ? " " + r->say.substr(0, q) : "";
            const std::string a = " " + c.state().answer;
            CHECK(!contains(hint, a + ".") || contains(hint, "ибавь") || contains(hint, "тними") || contains(hint, "add") ||
                  contains(hint, "take away"));
        }
}

// The child's own sum in the middle of the game is answered, not judged; and
// "больше не играем" ends a game, also when a model only chats about it.
void testAskedInBetween() {
    Understanding talk;
    talk.intent = brain::Intent::Chat;
    talk.reaction = "Хорошо!";
    for (const Understanding* u : {static_cast<const Understanding*>(nullptr), static_cast<const Understanding*>(&talk)}) {
        for (const auto& [said, want] : {std::pair{"а сколько будет семь на восемь?", "56!"}, {"сколько будет семь умножить на восемь", "56!"},
                                         {"сколько будет сто плюс двадцать?", "120!"}}) {
            Companion c(5);
            c.setBand(AgeBand::SevenEight);
            c.turn("давай посчитаем", nullptr, Lang::Ru, "");
            const std::string question = c.state().question;
            const auto r = c.turn(said, u, Lang::Ru, "");
            CHECK(r && contains(r->say, want) && contains(r->say, question) && c.playing());
        }
        for (const char* said : {"всё, больше не играем", "хватит играть", "не хочу больше играть"}) {
            Companion c(5);
            c.setBand(AgeBand::SevenEight);
            c.turn("давай понарошку", nullptr, Lang::Ru, "");
            CHECK(c.playing());
            c.turn(said, u, Lang::Ru, "");
            CHECK(!c.playing());
        }
    }
}

// Asked for by name, the times tables come at once; and pretend play keeps the
// parts the child gave out.
void testAsAsked() {
    Companion c(5);
    c.setBand(AgeBand::SevenEight);
    const auto r = c.turn("мне задали таблицу умножения, давай посчитаем", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "умножить"));

    // "Enough lessons" stops, though the model already offers a riddle.
    Understanding eager;
    eager.activity = brain::Activity::Riddle;
    eager.wish = brain::Wish::Other;
    eager.reaction = "Хочешь загадку?";
    c.turn("всё, хватит уроков", &eager, Lang::Ru, "");
    CHECK(!c.playing());

    Understanding u;
    u.activity = brain::Activity::Pretend;
    u.reaction = "Есть, капитан! Куда летим?";
    Companion p(5);
    p.setBand(AgeBand::SevenEight);
    auto s = p.turn("давай понарошку: я капитан корабля, а ты мой помощник", &u, Lang::Ru, "");
    CHECK(s && s->say == u.reaction && p.state().kind == "pretend");
    u.activity = brain::Activity::None;
    u.reaction = "Вижу красную планету!";
    s = p.turn("полетели на Марс", &u, Lang::Ru, "");
    CHECK(s && s->say == u.reaction && p.state().kind == "pretend");
    for (int i = 0; i < 12; ++i) p.turn("летим дальше", &u, Lang::Ru, "");
    CHECK(!p.playing());
}

}  // namespace

int main() {
    const struct { const char* name; void (*run)(); } tests[] = {
        {"numbers", testNumbers},      {"days", testDays},           {"schedule", testSchedule},
        {"expiry", testExpiry},        {"storage", testStorage},     {"in the game", testInTheGame},
        {"who is noted", testWhoIsNoted}, {"every age", testEveryAge}, {"hints", testHints},
        {"asked in between", testAskedInBetween},
        {"as asked", testAsAsked}};
    for (const auto& t : tests) {
        const int before = failures;
        t.run();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    return failures ? 1 : 0;
}
