// Homework with sums (ADR 0021): a sum said or written is read right, hints
// lead to the answer without saying it, and the toy only tells when it may.
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "toy/brain/companion.hpp"
#include "toy/brain/homework.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/llm.hpp"

using namespace toy;
using brain::AgeBand;
using brain::Companion;
using brain::Exercise;
using brain::hearExercise;
using brain::Lang;
using brain::parseWorkAnswer;
using brain::Practice;
using brain::Ratio;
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

std::string answerKey(const std::optional<brain::WorkAnswer>& a) {
    if (!a) return "";
    return std::to_string(a->value.n) + (a->value.d == 1 ? "" : "/" + std::to_string(a->value.d)) +
           (a->remainder ? "r" + std::to_string(*a->remainder) : "");
}

void testHearing() {
    const struct { const char* said; const char* key; const char* answer; } k[] = {
        {"семь умножить на четыре", "7x4", ""}, {"семь на четыре", "7x4", ""}, {"семью восемь", "7x8", ""}, {"дважды два", "2x2", ""},
        {"7 × 4", "7x4", ""}, {"7*4=28", "7x4", "28"}, {"7x4", "7x4", ""}, {"7 х 4 = ?", "7x4", ""},
        {"сорок семь плюс тридцать восемь", "47+38", ""}, {"47+38", "47+38", ""}, {"к семи прибавить четыре", "7+4", ""},
        {"сложить пять и шесть", "5+6", ""}, {"из двенадцати вычесть пять", "12-5", ""}, {"вычесть пять из двенадцати", "12-5", ""},
        {"от 15 отнять 8", "15-8", ""}, {"52-17", "52-17", ""}, {"52 – 17 = 35", "52-17", "35"},
        {"двадцать восемь разделить на четыре", "28:4", ""}, {"28:4", "28:4", ""}, {"28 ÷ 4", "28:4", ""}, {"28/7", "28:7", ""},
        {"раздели 28 на 4", "28:4", ""}, {"двадцать восемь на четыре разделить", "28:4", ""}, {"умножь 7 на 6", "7x6", ""},
        {"триста сорок семь плюс двести восемьдесят пять", "347+285", ""}, {"7 яблок плюс 3 яблока", "7+3", ""},
        {"семь на четыре двадцать восемь", "7x4", "28"}, {"семь умножить на четыре будет двадцать восемь", "7x4", "28"},
        {"у меня пример семь на четыре, получилось двадцать семь", "7x4", "27"},
        {"семь на четыре, ой нет, семь на пять", "7x5", ""}, {"29 разделить на 7 будет 4, остаток 1", "29:7", "4r1"},
        {"три четвёртых минус одна четвёртая", "3/4-1/4", ""}, {"3/4 + 1/4", "3/4+1/4", ""}, {"половина плюс четверть", "1/2+1/4", ""},
        {"две пятых плюс одна пятая будет три пятых", "2/5+1/5", "3/5"}, {"½ + ¼", "1/2+1/4", ""},
        {"seven times four", "7x4", ""}, {"twenty-eight divided by four", "28:4", ""}, {"take 5 away", "", ""},
        {"subtract five from twelve", "12-5", ""}, {"fifteen take away eight", "15-8", ""}, {"add 4 and 9", "4+9", ""},
        {"one half plus one third", "1/2+1/3", ""}, {"three quarters minus a quarter", "3/4-1/4", ""},
        {"multiply 6 by 7", "6x7", ""}, {"a hundred and five plus twenty", "105+20", ""},
        // Not a sum.
        {"у меня три кота", "", ""}, {"пять плюс три минус два", "", ""}, {"семь четыре", "", ""}, {"3,5 + 2", "", ""},
        {"2000 плюс 5", "", ""}, {"я пошёл на улицу", "", ""}, {"мне семь лет", "", ""}, {"расскажи про мою семью", "", ""}};
    for (const auto& c : k) {
        const auto h = hearExercise(c.said);
        const std::string got = h.exercise && !h.decimals ? h.exercise->key() : "";
        if (got != c.key || answerKey(h.answer) != c.answer) {
            std::fprintf(stderr, "  FAIL \"%s\": %s = %s\n", c.said, got.c_str(), answerKey(h.answer).c_str());
            ++failures;
        }
    }
    CHECK(hearExercise("пять плюс три минус два").several);
    CHECK(hearExercise("семь четыре").noSign);
    CHECK(hearExercise("3,5 + 2").decimals);
    CHECK(hearExercise("2000 плюс 5").tooBig);

    const struct { const char* said; const char* want; } a[] = {
        {"двадцать восемь", "28"}, {"семь, остаток три", "7r3"}, {"семь и три в остатке", "7r3"}, {"seven remainder three", "7r3"},
        {"семь без остатка", "7r0"}, {"три четверти", "3/4"}, {"половина", "1/2"}, {"одна вторая", "1/2"}, {"5/6", "5/6"},
        {"семь двадцать четвёртых", "7/24"}, {"одна целая и одна четвёртая", "5/4"}, {"one and a quarter", "5/4"},
        {"нет, не 27, 28", "28"}, {"двадцать семь или двадцать восемь", ""}, {"не знаю", ""}};
    for (const auto& c : a)
        if (answerKey(parseWorkAnswer(c.said)) != c.want) {
            std::fprintf(stderr, "  FAIL \"%s\": %s\n", c.said, answerKey(parseWorkAnswer(c.said)).c_str());
            ++failures;
        }
}

void testHelpAsked() {
    for (const char* s : {"помоги с домашкой", "помоги мне сделать домашнее задание по математике", "давай делать уроки", "не могу решить пример",
                          "у меня не получается пример", "я не понимаю дроби", "помоги с математикой", "help me with my homework",
                          "I'm stuck on my maths", "can you help me with a sum", "нам задали домашку", "проверь мою домашку"}) {
        if (!brain::asksHomeworkHelp(s)) {
            std::fprintf(stderr, "  FAIL not help: %s\n", s);
            ++failures;
        }
        CHECK(brain::activityRequest(s) == brain::Activity::Homework);
    }
    for (const char* s : {"я сделал домашку", "мне задали таблицу умножения, давай посчитаем", "давай посчитаем", "ненавижу домашку", "помоги маме",
                          "I finished my homework", "help me find my cat", "we went there last summer", "например", "let's do some sums", "давай решать примеры"})
        if (brain::asksHomeworkHelp(s)) {
            std::fprintf(stderr, "  FAIL help: %s\n", s);
            ++failures;
        }
}

// Hints for every kind of sum: neither says the answer, and the similar sum is
// a real one of the same kind.
void testHints() {
    std::vector<Exercise> all;
    for (int a = 0; a <= 120; a += a < 25 ? 1 : 7)
        for (int b = 0; b <= 120; b += b < 25 ? 1 : 7)
            for (const char op : {'+', '-', 'x', ':'}) all.push_back({op, {a, 1}, {b, 1}});
    for (const auto& [a, b] : {std::pair{347, 285}, {1000, 1}, {900, 300}, {640, 8}, {999, 999}, {250, 1000}})
        for (const char op : {'+', '-', 'x', ':'}) all.push_back({op, {a, 1}, {b, 1}});
    for (int d = 2; d <= 12; ++d)
        for (int e = 2; e <= 12; ++e)
            for (const char op : {'+', '-', 'x', ':'}) all.push_back({op, {d - 1, d}, {1, e}});
    uint32_t seed = 1;
    const auto next = [&seed](uint32_t n) { return (seed = seed * 1103515245u + 12345u, (seed >> 8) % n); };
    int told = 0, alone = 0, seen = 0;
    for (const auto& e : all) {
        if (!e.possible()) continue;
        ++seen;
        const auto back = Exercise::parse(e.key());
        CHECK(back && back->key() == e.key());
        for (const Lang l : {Lang::Ru, Lang::En}) {
            const std::string idea = e.idea(l), almost = e.almost(l);
            CHECK(!idea.empty() && !almost.empty() && !e.say(l).empty() && !e.sayAnswer(l).empty());
            for (const std::string& hint : {idea, almost}) {
                // The answer can be a number of the sum itself, or a step's.
                const Ratio v = e.value();
                if (e.whole() && !e.remainder() && v.n > 20 && !v.equals(e.a) && !v.equals(e.b) && brain::saysNumber(hint, v)) {
                    if (told++ < 5) std::fprintf(stderr, "  FAIL %s tells %s: %s\n", e.key().c_str(), e.sayAnswer(l).c_str(), hint.c_str());
                }
            }
            // What the toy says can be heard again.
            const auto heard = hearExercise(e.say(l));
            if (!(heard.exercise && heard.exercise->key() == e.key())) {
                std::fprintf(stderr, "  FAIL said %s\n", e.say(l).c_str());
                ++failures;
            }
            const auto w = parseWorkAnswer(e.sayAnswer(l));
            if (e.value().d <= 100 && (l == Lang::Ru || e.value().d <= 12) && !(w && e.right(*w))) {
                std::fprintf(stderr, "  FAIL answer %s = %s\n", e.key().c_str(), e.sayAnswer(l).c_str());
                ++failures;
            }
        }
        if (const auto s = e.similar(next)) {
            CHECK(s->possible() && s->op == e.op && !s->same(e) && !s->value().equals(e.value()) && s->whole() == e.whole());
            CHECK((s->remainder() != 0) == (e.remainder() != 0));
        } else {
            ++alone;
        }
    }
    CHECK(told == 0);
    CHECK(seen > 3000 && alone * 20 < seen);
}

struct Talk {
    Practice p;
    Companion c{7};
    Lang lang = Lang::Ru;
    explicit Talk(AgeBand band = AgeBand::SevenEight) {
        c.setBand(band);
        c.setPractice(&p, kDay);
    }
    std::string say(const std::string& s, const Understanding* u = nullptr) {
        const auto r = c.turn(s, u, lang, "Маша");
        return r ? r->say : "";
    }
};

void testLadder() {
    Talk t;
    CHECK(contains(t.say("помоги с домашкой"), "Скажи пример"));
    CHECK(contains(t.say("семь на четыре"), "7 умножить на 4"));
    CHECK(t.c.state().kind == "homework" && t.c.state().answer.empty());
    CHECK(contains(t.say("27"), "27? Нужно побольше. Это 4 раза по 7"));
    CHECK(contains(t.say("не знаю"), "похожий пример"));
    CHECK(contains(t.say("не знаю"), "3 раза по 7 будет 21"));
    const std::string told = t.say("не знаю");
    CHECK(contains(told, "будет 28") && contains(told, "твоя очередь"));
    CHECK(t.p.hard.size() == 1 && t.p.hard[0].sum.key() == "7x4");
    // The similar one is checked too, and then the next sum is asked for.
    const auto own = hearExercise(t.c.state().question).exercise;
    CHECK(own && !own->same({'x', {7, 1}, {4, 1}}));
    if (own) CHECK(contains(t.say(std::to_string(own->value().n)), "Какой пример следующий"));
    // Alone, and asked for the answer at once: a hint first, then the answer.
    t.say("47 + 38");
    CHECK(contains(t.say("скажи ответ"), "Сначала подсказка"));
    CHECK(contains(t.say("ну скажи ответ"), "85"));
    CHECK(contains(t.say("хватит"), "на сегодня всё") && !t.c.playing());
}

void testChecking() {
    Talk t;
    CHECK(contains(t.say("проверь: семь на восемь пятьдесят шесть"), "Правильно, 56"));
    CHECK(t.p.hard.empty() && t.p.months.size() == 1 && t.p.months[0].alone == 1);
    CHECK(contains(t.say("27 плюс 15 будет 43"), "Нужно поменьше"));
    CHECK(contains(t.say("27 плюс 10 будет 37"), "Верно, 37! А дальше"));
    CHECK(contains(t.say("42"), "Правильно, 42"));
    // A misheard sum is said again and nothing is noted.
    const size_t noted = t.p.hard.size();
    t.say("семь на пять");
    CHECK(contains(t.say("нет, семь на девять"), "7 умножить на 9"));
    CHECK(contains(t.say("не так"), "Какой пример следующий"));
    CHECK(t.p.hard.size() == noted);
    // Remainders, one part after the other or together.
    t.say("29 разделить на 7");
    CHECK(contains(t.say("четыре"), "какой остаток"));
    CHECK(contains(t.say("один"), "Правильно, 4, остаток 1"));
    t.say("29 разделить на 7");
    CHECK(contains(t.say("4 остаток 2"), "Проверь остаток"));
    CHECK(contains(t.say("4 остаток 1"), "Правильно"));
    t.say("одна четвёртая плюс одна четвёртая");
    CHECK(contains(t.say("две четвёртых"), "то же самое, что одна вторая"));
    CHECK(contains(t.say("у Пети было пять яблок, а у Маши на три больше, сколько у них"), "задача"));
    CHECK(contains(t.say("6 разделить на 0"), "делить нельзя"));
}

void testNoAnswers() {
    Talk t;
    t.p.tellAnswers = false;
    t.say("помоги с домашкой");
    t.say("47 плюс 38");
    std::string all;
    for (int i = 0; i < 4; ++i) all += t.say(i % 2 ? "скажи ответ" : "не знаю");
    CHECK(!contains(all, "85") && contains(all, "взрослым"));
    CHECK(t.p.hard.empty());  // or the sums game would tell it tomorrow
    t.say("хватит");
    CHECK(!contains(t.say("сколько будет 47 плюс 38?"), "85") && t.c.state().kind == "homework");
    // Saved and read back; on by default.
    Practice back;
    const std::string line = t.p.serialize();
    CHECK(contains(line, "homework=hints\n") && back.tellAnswers && back.read("homework", "hints") && !back.tellAnswers);
    CHECK(!contains(Practice{}.serialize(), "homework"));
    // Nor does the sums game answer it.
    t.say("хватит");
    t.say("давай посчитаем");
    CHECK(!contains(t.say("сколько будет 347 плюс 138?"), "485"));
}

void testJustAsked() {
    Understanding chat;
    chat.intent = brain::Intent::Chat;
    for (const AgeBand band : {AgeBand::FiveSix, AgeBand::SevenEight}) {
        Talk t(band);
        CHECK(contains(t.say("сколько будет семь на восемь?"), "56") && !t.c.playing());
        chat.reaction = "Это будет пятьдесят четыре!";  // a model that got it wrong
        CHECK(contains(t.say("сколько будет семь на восемь?", &chat), "56"));
        chat.reaction = "Пятьдесят шесть! Ух ты!";
        CHECK(t.say("сколько будет семь на восемь?", &chat).empty());  // its own words are used
    }
    // Before school a call for help is the sums game, as before.
    Talk young(AgeBand::FiveSix);
    young.say("помоги с домашкой");
    CHECK(young.c.state().kind == "maths");
}

void testWithModel() {
    Talk t;
    Understanding u;
    u.activity = brain::Activity::Homework;
    CHECK(contains(t.say("что-то у меня с заданием", &u), "Скажи пример"));
    u = {};
    u.intent = brain::Intent::Answer;
    u.correct = true;  // a model's word is not enough
    t.say("семь на четыре", &u);
    CHECK(contains(t.say("двадцать семь", &u), "побольше"));
    u = {};
    u.intent = brain::Intent::Chat;
    u.reaction = "Кот — это здорово!";
    CHECK(contains(t.say("а у меня кот на тетрадке", &u), "Кот — это здорово! Сколько будет 7 умножить на 4?"));
    u.reaction = "Там двадцать восемь.";  // never passed on
    CHECK(!contains(t.say("а кот знает", &u), "восемь"));
    // Other subjects are the model's, or an honest no.
    Talk o;
    u.reaction = "Давай почитаем вместе!";
    CHECK(o.say("помоги с домашкой по русскому", &u).empty() || !o.c.playing());
    CHECK(contains(o.say("помоги с домашкой по русскому"), "только примеры"));
}

void testLeaving() {
    Talk t;
    t.say("помоги с домашкой");
    t.say("семь на четыре");
    CHECK(contains(t.c.noAnswer(Lang::Ru)->say, "Не спеши"));
    const auto later = t.c.noAnswer(Lang::Ru);
    CHECK(later && !later->expectAnswer && t.c.playing());
    // Switched off in the middle, and on again.
    const std::string saved = t.c.checkpoint();
    Companion again(3);
    again.setBand(AgeBand::SevenEight);
    CHECK(again.restore(saved) && again.checkpoint() == saved);
    const auto r = again.turn("двадцать восемь", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "Правильно, 28"));
    std::string broken = saved;
    broken.replace(broken.find("work=7x4"), 8, "work=7:0");
    CHECK(!again.restore(broken));
    // A game is a wish like any other.
    t.say("давай поиграем в загадки");
    CHECK(t.c.state().kind == "riddle");
    // Homework is help, not a game: no offer names it.
    for (uint32_t seed = 1; seed < 200; ++seed) {
        Companion c(seed);
        c.setBand(AgeBand::NinePlus);
        CHECK(!contains(c.offer(Lang::Ru), "домашк"));
    }
}

// Through the whole brain, as a child at home meets it.
void testAtHome() {
    brain::ChildProfile p;
    p.childName = "Маша";
    p.toyName = "Бублик";
    p.age = 8;
    p.ageSet = kDay;
    p.introduced = true;
    brain::MemoryProfileStore store;
    store.save(p.serialize());
    brain::IntroductionScenario s(store, Lang::Ru);
    s.setClock([] { return kDay + "T16:00"; });
    s.start();
    auto say = [&](const std::string& t) { return s.answer(t, nullptr).say; };
    CHECK(contains(say("помоги с домашкой по математике"), "Скажи пример"));
    CHECK(contains(say("мне задали семь умножить на четыре"), "7 умножить на 4"));
    CHECK(contains(say("повтори"), "7 умножить на 4"));
    CHECK(contains(say("не понимаю"), "4 раза по 7"));
    CHECK(contains(say("спасибо"), "7 умножить на 4"));
    CHECK(contains(say("двадцать восемь"), "Правильно, 28"));
    std::string stored;
    store.load(stored);
    const auto now = brain::ChildProfile::parse(stored);
    CHECK(now.age == 8 && now.childName == "Маша" && now.practice.months.size() == 1 && now.memories.empty());
}

}  // namespace

int main() {
    const struct { const char* name; void (*run)(); } tests[] = {
        {"hearing", testHearing},   {"help asked", testHelpAsked}, {"hints", testHints},          {"ladder", testLadder},
        {"checking", testChecking}, {"no answers", testNoAnswers}, {"just asked", testJustAsked}, {"with a model", testWithModel},
        {"leaving", testLeaving},   {"at home", testAtHome}};
    for (const auto& t : tests) {
        const int before = failures;
        t.run();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    return failures ? 1 : 0;
}
