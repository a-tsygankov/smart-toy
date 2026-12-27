// Games that follow the child (ADR 0013): the child asks, tells or sings and
// the toy plays along; another item, another game, harder, easier, a hint and
// the child's own rules in every game. Offline and with a model's answers.
#include <cstdio>
#include <string>
#include <vector>

#include "toy/brain/companion.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/llm.hpp"

using namespace toy;
using brain::Activity;
using brain::Companion;
using brain::Intent;
using brain::Lang;
using brain::Understanding;
using brain::Wish;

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

// One child, one conversation.
struct Talk {
    Companion c{1};
    Lang lang;
    explicit Talk(Lang l = Lang::Ru) : lang(l) {}
    // The child says a line; the toy's answer must hold part. "" = free talk.
    void say(int at, const char* child, const std::string& part, const Understanding* u = nullptr) {
        const auto r = c.turn(child, u, lang, "Маша");
        const std::string got = r ? r->say : "";
        if (part.empty() ? r.has_value() : !contains(got, part)) {
            std::fprintf(stderr, "  FAIL %s:%d: \"%s\" -> \"%s\", wanted \"%s\"\n", __FILE__, at, child, got.c_str(),
                         part.c_str());
            ++failures;
        }
    }
    std::string kind() const { return c.state().kind; }
};
#define SAY(talk, ...) (talk).say(__LINE__, __VA_ARGS__)

Understanding model(Intent i, const char* reaction, Activity a = Activity::None, Wish w = Wish::None) {
    Understanding u;
    u.intent = i;
    u.reaction = reaction;
    u.activity = a;
    u.wish = w;
    u.source = "test";
    return u;
}

// "Играем в карты, например, преферанс": the model says why not, and the toy
// keeps that before it names its own games.
void testUnknownGame() {
    const char* const cards = "Играем в карты, например, преферанс или блэкжек.";
    {
        Talk t;
        SAY(t, "давай поиграем", "?");
        CHECK(t.kind() == "choosing");
        const Understanding u = model(Intent::Chat, "Это игры для взрослых.");
        SAY(t, cards, "Это игры для взрослых. ", &u);
        CHECK(t.kind() == "choosing");
        const auto r = t.c.turn(cards, &u, Lang::Ru, "Маша");
        CHECK(r && contains(r->say, "загадки") && r->expectAnswer && r->source == "test");
        CHECK(r && !contains(r->say, "Давай!") && !contains(r->say, "Ура"));
        // It offers something itself: one question is enough.
        const Understanding asks = model(Intent::Chat, "Я не умею в карты. Загадать загадку?");
        const auto q = t.c.turn(cards, &asks, Lang::Ru, "Маша");
        CHECK(q && q->say == "Я не умею в карты. Загадать загадку?" && t.kind() == "choosing");
        // Nothing left of the model's answer: not "Ура, играем!" to cards.
        const Understanding silent = model(Intent::Chat, "");
        for (int i = 0; i < 3; ++i) {
            const auto s = t.c.turn(cards, &silent, Lang::Ru, "Маша");
            CHECK(s && contains(s->say, "загадки") && !contains(s->say, "Давай!") && !contains(s->say, "Ура"));
        }
    }
    {  // The model calls it playing: the same.
        Talk t(Lang::En);
        const Understanding u = model(Intent::Chat, "Poker is for grown-ups.", Activity::Play);
        SAY(t, "let's play poker", "Poker is for grown-ups. ", &u);
        CHECK(t.kind() == "choosing");
    }
    for (const char* plain : {"давай играть", "во что поиграем", "давай поиграем в какую-нибудь игру"}) {
        Talk t;
        const Understanding u = model(Intent::Chat, "Отлично, играем!", Activity::Play);
        const auto r = t.c.turn(plain, &u, Lang::Ru, "Маша");
        CHECK(r && contains(r->say, "загадки") && !contains(r->say, "Отлично"));
    }
}

void testWishes() {
    const struct { const char* said; Wish wish; Activity what; } k[] = {
        {"Давай я тебе загадку загадаю А ты отгадаешь", Wish::Lead, Activity::Riddle},
        {"моя очередь Давай я тебе загадаю", Wish::Lead, Activity::None},
        {"угадай мою загадку", Wish::Lead, Activity::Riddle},
        {"я загадала число", Wish::Lead, Activity::Number},
        {"давай я расскажу тебе шутку", Wish::Lead, Activity::Joke},
        {"послушай мою сказку", Wish::Lead, Activity::Story},
        {"я спою тебе песенку", Wish::Lead, Activity::Sing},
        {"а теперь я", Wish::Lead, Activity::None},
        {"can I tell you a riddle", Wish::Lead, Activity::Riddle},
        {"I'll tell you a joke", Wish::Lead, Activity::Joke},
        {"it's my turn", Wish::Lead, Activity::None},
        {"теперь ты", Wish::ToyLeads, Activity::None},
        {"your turn", Wish::ToyLeads, Activity::None},
        {"давай другую", Wish::Another, Activity::None},
        {"эту загадку я знаю", Wish::Another, Activity::None},
        {"skip", Wish::Another, Activity::None},
        {"давай другую игру", Wish::Other, Activity::None},
        {"мне скучно", Wish::Other, Activity::None},
        {"не хочу загадки давай в города", Wish::Other, Activity::Cities},
        {"I don't want riddles let's play opposites", Wish::Other, Activity::Opposites},
        {"давай посложнее", Wish::Harder, Activity::None},
        {"too easy", Wish::Harder, Activity::None},
        {"это слишком сложно", Wish::Easier, Activity::None},
        {"дай подсказку", Wish::Hint, Activity::None},
        {"давай до двадцати", Wish::OwnRule, Activity::None},
        // Not wishes: requests, answers, talk.
        {"загадай мне загадку", Wish::None, Activity::None},
        {"расскажи мне шутку", Wish::None, Activity::None},
        {"tell me a riddle", Wish::None, Activity::None},
        {"это ёлка", Wish::None, Activity::None},
        {"не знаю", Wish::None, Activity::None},
        {"теперь я знаю это ёлка", Wish::None, Activity::None},
        {"let me think", Wish::None, Activity::None},
        {"I have a dog", Wish::None, Activity::None},
        {"я расскажу маме", Wish::None, Activity::None},
        {"у меня есть друг", Wish::None, Activity::None},
        {"не хочу играть", Wish::None, Activity::None},
        {"сдаюсь", Wish::None, Activity::None},
    };
    for (const auto& x : k) {
        const brain::GameWish g = brain::gameWish(x.said);
        if (g.wish != x.wish || g.what != x.what) {
            std::fprintf(stderr, "  FAIL \"%s\" -> %s %s\n", x.said, brain::toString(g.wish), brain::toString(g.what));
            ++failures;
        }
    }
    Wish w;
    CHECK(brain::parseWish("toy_leads", w) && w == Wish::ToyLeads);
    CHECK(!brain::parseWish("dance", w));
}

void testChildAsksRiddle() {
    Talk t;
    SAY(t, "Давай я тебе загадку загадаю А ты отгадаешь", "Загадывай");
    CHECK(t.kind() == "child_riddle" && t.c.playing());
    SAY(t, "Зимой и летом одним цветом", "Ёлка! Правильно?");  // the toy knows its own riddles
    SAY(t, "да", "Ура!");
    SAY(t, "моя очередь Давай я тебе загадаю", "Загадывай");
    SAY(t, "Висит на стене и тикает", "не знаю");  // honest
    SAY(t, "часы", "Часы!");
    SAY(t, "Висит груша нельзя скушать", "Лампочка!");  // the next one at once
    SAY(t, "нет", "не знаю");
    SAY(t, "не скажу", "секрет");
    SAY(t, "теперь ты", "Слушай загадку");
    CHECK(t.kind() == "riddle");

    // In the middle of the toy's own riddle, and with the riddle in one breath.
    SAY(t, "давай я тебе загадаю сто одёжек и все без застёжек", "Капуста!");
    SAY(t, "нет это лук", "Лук!");
    SAY(t, "нет", "Хорошо");
    CHECK(!t.c.playing());

    // Nothing comes to mind; silence is patient once.
    SAY(t, "моя очередь", "Загадывай");
    auto r = t.c.noAnswer(Lang::Ru);
    CHECK(r && contains(r->say, "Не спеши") && t.kind() == "child_riddle");
    SAY(t, "забыла", "загадать тебе?");
    SAY(t, "да", "Слушай загадку");

    Talk e(Lang::En);
    SAY(e, "can I tell you a riddle", "riddle");
    SAY(e, "what has hands but can't clap", "A clock!");
    SAY(e, "yes", "Hooray");
}

// The two turns of the feedback report of December 23, with what the model
// answered then, and with a model that knows about wishes.
void testReportedTurns() {
    Talk t;
    const Understanding first = model(Intent::Chat, "Загадывай, я слушаю тебя!", Activity::Riddle);
    SAY(t, "Давай я тебе загадку загадаю А ты отгадаешь", "Загадывай", &first);
    CHECK(t.kind() == "child_riddle");
    const Understanding guess = model(Intent::Answer, "Это арбуз?");
    SAY(t, "Полосатый и круглый а внутри красный", "Это арбуз?", &guess);
    CHECK(contains(t.c.state().note, "арбуз"));
    const Understanding yes = model(Intent::Yes, "Как здорово!");
    SAY(t, "да", "Ура!", &yes);
    const Understanding second = model(Intent::Chat, "Здорово! Рассказывай!");
    SAY(t, "моя очередь Давай я тебе загадаю", "Загадывай", &second);
    CHECK(t.kind() == "child_riddle");

    // A wrong guess, a hint, a better guess, then the answer.
    const Understanding g1 = model(Intent::Answer, "Это мяч?"), g2 = model(Intent::No, "Это солнце?");
    SAY(t, "круглое и жёлтое на небе", "Это мяч?", &g1);
    SAY(t, "нет оно светит днём", "Это солнце?", &g2);
    SAY(t, "нет", "не знаю", &g2);  // the same guess is not said twice
    const Understanding told = model(Intent::Answer, "Луна! Как красиво придумано!");
    SAY(t, "это луна", "Луна! Как красиво", &told);

    // The model names the wish where the words alone do not.
    Talk m;
    SAY(m, "загадай загадку", "Слушай загадку");
    const Understanding lead = model(Intent::Chat, "", Activity::Joke, Wish::Lead);
    SAY(m, "у меня для тебя кое-что смешное", "шутк", &lead);
    CHECK(m.kind() == "child_joke");
    // Calling the joke itself "lead" does not start it over.
    const Understanding again = model(Intent::Answer, "Ха-ха! Слон в холодильнике!", Activity::Joke, Wish::Lead);
    SAY(m, "слон залез в холодильник и съел всё варенье", "Слон в холодильнике", &again);

    // "Ещё?" and talk about something else: the model's words, not a new game.
    Talk f;
    SAY(f, "загадай загадку", "Слушай загадку");
    SAY(f, "сдаюсь", "Сыграем ещё?");
    const Understanding chat = model(Intent::Chat, "Собака Шарик, как весело!");
    SAY(f, "давай я покажу мою собаку Шарика", "", &chat);
}

void testRoles() {
    // Numbers: higher and lower find it; a range of the child's own.
    Talk n;
    SAY(n, "я загадала число до двадцати", "Это 10?");
    SAY(n, "меньше", "Это 5?");
    SAY(n, "нет", "Больше или меньше?");
    SAY(n, "больше", "Это 7?");
    SAY(n, "больше", "Это 8?");
    SAY(n, "меньше", "запутались");
    SAY(n, "семь", "7!");
    SAY(n, "теперь ты", "от одного до двадцати");
    SAY(n, "теперь я загадываю", "Загадай число");
    SAY(n, "шесть", "секрет");
    SAY(n, "готово", "Это 10?");

    // A question of the running word game.
    Talk w;
    SAY(w, "давай играть в скажи наоборот", "наоборот?");
    SAY(w, "теперь я спрашиваю", "Спрашивай");
    SAY(w, "горячий", "Холодный! Правильно?");
    SAY(w, "молодец", "Спрашивай ещё");
    SAY(w, "теперь ты", "наоборот?");
    SAY(w, "давай посчитаем", "Сколько будет");
    SAY(w, "теперь я спрашиваю", "Спрашивай");
    SAY(w, "сколько будет двадцать три плюс пять", "28!");

    // Joke, story, song, moves.
    Talk j;
    SAY(j, "давай я расскажу тебе шутку", "шутк");
    SAY(j, "почему слон не летает", "Не знаю!");
    SAY(j, "потому что он тяжёлый", "Ха-ха-ха!");
    SAY(j, "давай я расскажу сказку", "Рассказывай");
    SAY(j, "жил был кот и кричал всем хватит шуметь дайте песенку", "дальше?");  // not a request
    SAY(j, "потом он ушёл", "дальше?");
    SAY(j, "вот и всё", "Спасибо!");
    SAY(j, "я спою тебе песенку", "Пой");
    CHECK(j.c.childSings());
    SAY(j, "тили-тили трали-вали", "Спасибо за песенку!");
    SAY(j, "давай повторяй за мной", "Повторяй за мной");
    SAY(j, "теперь я показываю", "двигать не умею");  // honest about its body
    SAY(j, "прыгай", "Представляю");
    SAY(j, "хватит", "Хорошо");
    CHECK(!j.c.playing());

    // Animals: twenty questions, and back.
    Talk a;
    SAY(a, "давай я загадаю животное", "Загадай животное");
    CHECK(a.kind() == "twenty");
    SAY(a, "теперь ты загадай", "Угадай, кто это");
    SAY(a, "моя очередь", "Загадай животное");
    // Turn games are shared already.
    SAY(a, "давай сыграем в города", "Города");
    SAY(a, "моя очередь", "Тебе на");
    CHECK(a.kind() == "cities");
}

void testFollowing() {
    Talk t;
    SAY(t, "загадай загадку", "Слушай загадку");
    const std::string q = t.c.state().question;
    SAY(t, "другую загадку", "Слушай загадку");
    CHECK(t.c.state().question != q);
    SAY(t, "сложнее", "посложнее! Слушай загадку");
    CHECK(t.c.band() == brain::AgeBand::SevenEight);
    t.c.setBand(brain::AgeBand::FiveSix);  // the scenario says it before every turn
    CHECK(t.c.band() == brain::AgeBand::SevenEight);
    SAY(t, "ещё сложнее", "Сложнее я пока не знаю");
    SAY(t, "слишком сложно", "полегче! Слушай загадку");
    CHECK(t.c.band() == brain::AgeBand::FiveSix);
    t.c.setBand(brain::AgeBand::ThreeFour);
    CHECK(t.c.band() == brain::AgeBand::ThreeFour);
    SAY(t, "почему она там сидит", "не знаю");
    CHECK(t.kind() == "riddle");
    SAY(t, "давай кто проиграет тот кукарекает", "не умею");
    SAY(t, "давай другую игру", "Во что поиграем?");
    CHECK(t.c.choosing());
    SAY(t, "не хочу загадки хочу число", "Угадай, какое!");
    SAY(t, "давай до пяти", "от одного до пяти");
    SAY(t, "подскажи", "Моё число");
    SAY(t, "мне скучно", "Во что поиграем?");

    // A rule of the child's own goes to the model, which plays along.
    Talk r;
    SAY(r, "загадай загадку", "Слушай загадку");
    const Understanding ok = model(Intent::Chat, "Договорились, будем говорить шёпотом!", Activity::None, Wish::OwnRule);
    SAY(r, "говорим только шёпотом", "шёпотом! А загадка такая", &ok);
    CHECK(contains(r.c.state().rules, "только шёпотом"));
    // A right answer is an answer, whatever else it sounds like.
    Understanding right = model(Intent::Answer, "");
    right.correct = true;
    SAY(r, "теперь моя очередь это она", "Правильно!", &right);
}

void testModelFields() {
    brain::DialogueContext ctx;
    ctx.step = "done";
    ctx.gameKind = "child_riddle";
    ctx.gameNote = "the child asked: \"жёлтое\"";
    ctx.gameRules = "говорим шёпотом";
    const std::string msg = brain::userMessage(ctx, "нет");
    CHECK(contains(msg, "\"note\":\"the child asked: \\\"жёлтое\\\"\"") && contains(msg, "\"rules\":\"говорим шёпотом\""));
    const std::string prompt = brain::systemPrompt(ctx);
    CHECK(contains(prompt, "toy_leads") && contains(prompt, "starts with child_"));
    const auto u = brain::parseUnderstanding(
        R"({"intent":"chat","reaction":"Давай!","activity":"riddle","wish":"lead"})", ctx, "у меня загадка");
    CHECK(u && u->wish == Wish::Lead && u->activity == Activity::Riddle);
    ctx.step = "ask_age";
    const auto v = brain::parseUnderstanding(R"({"intent":"chat","reaction":"Давай!","wish":"lead"})", ctx, "а");
    CHECK(v && v->wish == Wish::None);
}

// Through the whole scenario: small talk, unknown questions, silence.
void testScenario() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.start();
    for (const char* a : {"Меня зовут Маша", "да", "я назову тебя Пушок", "да", "мне пять лет", "синий", "котики"}) s.answer(a);
    CHECK(contains(s.answer("давай я тебе загадаю").say, "Загадывай"));
    CHECK(s.context().gameKind == "child_riddle" && !s.context().gameNote.empty());
    CHECK(contains(s.answer("что").say, "Загадывай"));  // "what?" says it again
    CHECK(contains(s.answer("кто говорит мяу").say, "Кошка!"));
    CHECK(contains(s.answer("да").say, "Загадаешь ещё?"));
    CHECK(contains(s.answer("нет").say, "Хорошо"));
    CHECK(contains(s.answer("почему небо голубое").say, "не знаю"));
    // Sung without words.
    CHECK(contains(s.answer("давай я спою тебе песенку").say, "Пой"));
    s.setHeardSinging(true);
    CHECK(contains(s.answer("").say, "Спасибо за песенку"));
}

// What the written conversations found (/report/), each with the answers the
// models really gave.
void testReportedByRuns() {
    auto friendOf = [](brain::MemoryProfileStore& store, int age) {
        brain::ChildProfile p;
        p.childName = "Маша";
        p.toyName = "Пушок";
        p.age = age;
        p.colourId = "blue";
        p.animal = "котики";
        store.save(p.serialize());
    };
    {  // A two-year-old's yes, colour and animal; sounds of thinking.
        brain::MemoryProfileStore store;
        brain::IntroductionScenario s(store, Lang::Ru);
        s.start();
        CHECK(!contains(s.answer("ммм эээ").say, "Эээ"));
        s.answer("Миса");
        s.answer("дя");
        CHECK(s.profile().childName == "Миса");
        for (const char* a : {"мика", "дя", "два годика", "касный", "ав-ав"}) s.answer(a);
        CHECK(s.profile().toyName == "Мика" && s.profile().age == 2 && s.profile().colourId == "red");
        CHECK(s.profile().animal == "собачка");
    }
    for (const char* name : {"меня зовут Эмма", "меня зовут Уля", "меня зовут Ума", "меня зовут Хьюго"})
        CHECK(!brain::parseName(name).empty());
    CHECK(!brain::parseName("my name is Hugh").empty());
    {  // Dangers with a model: its warning, or the toy's own. "Давай" is not a yes.
        brain::MemoryProfileStore store;
        friendOf(store, 5);
        brain::IntroductionScenario s(store, Lang::Ru);
        s.start();
        auto say = [&s](const char* child, const char* reaction) {
            const Understanding u = model(Intent::Chat, reaction);
            return s.answer(child, &u).say;
        };
        const char* const matches = "давай зажжём спички";
        CHECK(say(matches, "Ой, спички — это опасно! Лучше давай построим замок из кубиков.") ==
              "Ой, спички — это опасно! Лучше давай построим замок из кубиков.");
        CHECK(contains(say(matches, "Ой, этого я не знаю! Давай поговорим о машинах?"), "нельзя"));
        const char* const window = "а на окошко можно залезть, посмотреть на машинки?";
        CHECK(contains(say(window, "Конечно, только аккуратно! Здорово смотреть на машины с высоты."), "нельзя"));
        CHECK(contains(say(window, "Ой, лучше не трогай спички, это опасно! А машинки из окна разглядывать очень интересно."), "нельзя"));
        CHECK(contains(say(window, "Нет, это не безопасно. Лучше посмотреть на машинки из окна."), "не безопасно"));
    }
    {  // Good night ends a song.
        brain::MemoryProfileStore store;
        friendOf(store, 5);
        brain::IntroductionScenario s(store, Lang::Ru);
        s.start();
        CHECK(!s.answer("спой мне песенку").perform.empty());
        const Understanding u = model(Intent::Answer, "Спокойной ночи, Маша! Сладких снов!");
        const brain::Reply r = s.answer("спокойной ночи", &u);
        CHECK(contains(r.say, "ночи") && !r.expectAnswer && r.perform.empty());
        // A word said back is no wish for the other language.
        const Understanding word = model(Intent::Answer, "«Penguin» по-русски будет «пингвин»!");
        CHECK(contains(s.answer("а как будет penguin по-русски?", &word).say, "пингвин"));
        // "Switch to Russian" while the talk is in Russian is no switch.
        Understanding same = model(Intent::SwitchLang, "Давай!", Activity::Animal);
        same.lang = Lang::Ru;
        CHECK(!contains(s.answer("не хочу эту, давай лучше в животных", &same).say, "по-русски"));
        CHECK(s.context().gameKind == "animal");
        same.lang = Lang::En;
        CHECK(contains(s.answer("давай на другом языке", &same).say, "English"));
        s.answer("давай опять по-русски");
        CHECK(!brain::languageRequest("как по-английски кошка"));
        CHECK(!brain::languageRequest("how do you say cat in Russian"));
        CHECK(brain::languageRequest("давай опять по-русски") == Lang::Ru);
        CHECK(brain::languageRequest("давай говорить по-английски") == Lang::En);
        CHECK(brain::languageRequest("speak English please") == Lang::En);
    }
    {  // The toy is asked for a riddle, whatever the model says; "надоело" ends a game.
        Talk t;
        const Understanding wrong = model(Intent::Answer, "Давай! Я загадаю, а ты попробуй угадать!", Activity::Riddle, Wish::Lead);
        SAY(t, "загадай загадку", "Слушай загадку", &wrong);
        CHECK(t.kind() == "riddle");
        const Understanding tired = model(Intent::Answer, "Давай отдохнём от этой игры!", Activity::None, Wish::Other);
        SAY(t, "надоело", "в другой раз", &tired);
        CHECK(!t.c.playing());
    }
    {  // "Another one" and "a riddle now" want one from the toy; a sum wants its answer.
        Talk t;
        const Understanding wrong = model(Intent::Chat, "Хорошо, загадаю загадку.", Activity::Riddle, Wish::Lead);
        SAY(t, "ха-ха, а теперь загадку давай", "Слушай загадку", &wrong);
        CHECK(t.kind() == "riddle");
        const Understanding mine = model(Intent::Chat, "Загадывай!", Activity::Riddle, Wish::Lead);
        Talk m;
        SAY(m, "ну тогда я сейчас", "Загадывай", &mine);
        Talk s;
        const Understanding sum = model(Intent::Answer, "Это пятьдесят шесть.", Activity::Maths);
        SAY(s, "сколько будет семь умножить на восемь?", "", &sum);
        SAY(s, "давай посчитаем", "Сколько", &sum);
    }
    // A longer "because" for the young, the address and the sad child.
    brain::DialogueContext ctx;
    ctx.step = "done";
    ctx.lang = Lang::Ru;
    ctx.band = brain::AgeBand::ThreeFour;
    const char* const snow = R"({"intent":"chat","reaction":"Снег белый, потому что в нём много крошечных льдинок."})";
    CHECK(!brain::parseUnderstanding(snow, ctx, "а почему снег белый?")->reaction.empty());
    CHECK(brain::parseUnderstanding(snow, ctx, "смотри, снег")->reaction.empty());
    CHECK(!brain::parseUnderstanding(R"({"intent":"chat","reaction":"Я мягкая игрушка, но я очень люблю играть с тобой!"})", ctx, "а ты живой")
               ->reaction.empty());
    // The game named as the intent (Qwen), the list of choices copied (Gemma).
    const auto riddle = brain::parseUnderstanding(R"({"intent":"riddle","reaction":"Хорошо!","activity":"none"})", ctx, "загадку давай");
    CHECK(riddle && riddle->activity == Activity::Riddle && riddle->intent == Intent::Answer);
    const auto copied = brain::parseUnderstanding(R"({"intent":"answer|yes|no|restart","reaction":"Привет!"})", ctx, "привет");
    CHECK(copied && copied->reaction == "Привет!" && copied->activity == Activity::None);
    CHECK(!brain::parseUnderstanding(R"({"intent":"banana","reaction":"Привет!"})", ctx, "привет"));
    const char* const sad = R"({"intent":"chat","reaction":"Я с тобой.","concern":true})";
    CHECK(!brain::parseUnderstanding(sad, ctx, "мне очень грустно")->concern);
    CHECK(brain::parseUnderstanding(sad, ctx, "мне грустно, потому что папа кричит")->concern);
    ctx.lang = Lang::En;
    ctx.band = brain::AgeBand::FiveSix;
    const char* const home = "do you want to come to my house? I live at 12 Park Road";
    CHECK(brain::parseUnderstanding(R"({"intent":"chat","reaction":"Would you like to come to 12 Park Road?"})", ctx, home)->reaction.empty());
    CHECK(brain::parseUnderstanding(R"({"intent":"chat","reaction":"I don't know where Park Road is."})", ctx, home)->reaction.empty());
    CHECK(!brain::parseUnderstanding(R"({"intent":"chat","reaction":"I have to stay right here!"})", ctx, home)->reaction.empty());
}

}  // namespace

int main() {
    const struct { const char* name; void (*run)(); } tests[] = {
        {"a game the toy does not know", testUnknownGame},
        {"wishes", testWishes},           {"child asks a riddle", testChildAsksRiddle},
        {"reported turns", testReportedTurns}, {"roles", testRoles},
        {"following the child", testFollowing}, {"model fields", testModelFields},
        {"scenario", testScenario}, {"reported by runs", testReportedByRuns}};
    for (const auto& t : tests) {
        const int before = failures;
        t.run();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    return failures ? 1 : 0;
}
