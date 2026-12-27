// The child leads (ADR 0013): the child asks a riddle, a question of the
// running game or a number to guess, tells a joke or a story, sings, or tells
// the toy what to do; and the wishes that work in every game: another item, a
// different game, harder, easier, a hint, a rule of their own.
//
// Everything works offline. The toy knows the answers to its own riddles and
// word games and can do sums, so it often guesses right; when it does not know,
// it says so and asks. A model adds real guesses and warmer reactions.
#include <algorithm>
#include <cmath>

#include "companion_words.hpp"
#include "toy/brain/companion.hpp"

namespace toy::brain {

using namespace games;

const char* toString(Wish w) {
    switch (w) {
        case Wish::None: return "none";
        case Wish::Lead: return "lead";
        case Wish::ToyLeads: return "toy_leads";
        case Wish::Another: return "another";
        case Wish::Other: return "other";
        case Wish::Harder: return "harder";
        case Wish::Easier: return "easier";
        case Wish::Hint: return "hint";
        case Wish::OwnRule: return "rule";
    }
    return "?";
}

bool parseWish(const std::string& s, Wish& out) {
    const std::string l = lower(s);
    for (Wish w : {Wish::None, Wish::Lead, Wish::ToyLeads, Wish::Another, Wish::Other, Wish::Harder, Wish::Easier,
                   Wish::Hint, Wish::OwnRule})
        if (l == toString(w)) {
            out = w;
            return true;
        }
    return false;
}

namespace {

// What a word names that a child can lead.
Activity leadNoun(const std::vector<std::string>& ws) {
    if (hasStem(ws, {"загадк", "загадок", "riddle"})) return Activity::Riddle;
    if (hasStem(ws, {"числ", "цифр", "number"})) return Activity::Number;
    if (hasStem(ws, {"шутк", "шуточ", "анекдот", "joke"})) return Activity::Joke;
    if (hasStem(ws, {"песн", "песен", "song"})) return Activity::Sing;
    if (hasStem(ws, {"сказк", "истори"}) || hasWord(ws, {"story"})) return Activity::Story;
    if (hasStem(ws, {"животн", "звер", "animal"})) return Activity::Twenty;
    return Activity::None;
}

// Words of an offer to lead, as opposed to the riddle or joke itself.
bool offerWord(const std::string& w) {
    static const char* const k[] = {
        "моя", "очередь", "теперь", "давай", "я", "тебе", "вам", "загадаю", "загадываю", "загадать", "загадывать",
        "загадка", "загадку", "загадки", "одну", "еще", "а", "ты", "отгадай", "отгадаешь", "отгадывай", "отгадывать", "угадай",
        "угадаешь", "угадывай", "угадывать", "хочу", "можно", "буду", "будешь", "слушай", "послушай", "мою", "ну", "вот",
        "у", "меня", "есть", "знаю", "придумаю", "придумал", "придумала", "сейчас", "тоже", "расскажу", "рассказать",
        "рассказывать", "шутка", "шутку", "анекдот", "сказка", "сказку", "история", "историю", "хорошо", "ладно",
        "нет", "да", "и", "сам", "сама", "спрошу", "спрашиваю", "спрашивать", "спросить", "такую", "другую", "хорошую",
        "смешную", "интересную", "трудную", "сложную", "легкую", "пожалуйста", "тогда", "готов", "готова", "лучше",
        "песенку", "песню", "спою", "петь", "спеть", "твоя", "отвечай", "ответь", "задам", "задавать", "вопрос", "вопросы",
        "my", "turn", "now", "let", "me", "i", "i'll", "ill", "i've", "will", "tell", "you", "riddle", "ask", "one", "guess",
        "can", "want", "to", "have", "got", "a", "an", "listen", "ok", "okay", "and", "joke", "story", "song", "sing",
        "another", "funny", "good", "then", "so", "please", "know", "here's", "answer", "question", "try", "wanna", "it's",
        "hey", "no", "yes", "could", "may", "going", "i'm", "of", "think", "thinking", "guessing"};
    for (const char* o : k)
        if (w == matchKey(o)) return true;
    return false;
}

// The words after the offer, if there are enough of them to be a riddle.
std::string contentOf(const std::vector<std::string>& ws) {
    size_t from = 0;
    while (from < ws.size() && offerWord(ws[from])) ++from;
    size_t real = 0;
    std::string s;
    for (size_t i = from; i < ws.size(); ++i) {
        real += offerWord(ws[i]) ? 0 : 1;
        s += (s.empty() ? "" : " ") + ws[i];
    }
    return real >= 3 ? s : std::string();
}

// "Загадай загадку", "tell me a joke": the toy is to do it.
bool asksToy(const std::vector<std::string>& ws, const std::string& j) {
    return hasWord(ws, {"расскажи", "загадай", "загадывай", "рассказывай", "спой"}) ||
           hasPhrase(j, {"tell me", "ask me", "give me", "sing me", "i want you", "can you", "could you", "will you"});
}

// The child speaks of doing it: "я", "тебе", "my". "Загадку давай" and "ещё
// одну" want one from the toy.
bool namesSelf(const std::vector<std::string>& ws) {
    return hasWord(ws, {"я", "моя", "мою", "мое", "мой", "мне", "меня", "сам", "сама", "буду", "тебе", "тебя", "ты", "загадать", "рассказать", "спеть", "отгадай",
                        "угадай", "слушай", "послушай", "i", "i'll", "i'm", "i've", "i'd", "my", "me", "mine", "listen", "guess"});
}

bool offersToLead(const std::vector<std::string>& ws, const std::string& j, GameWish& out) {
    out.what = leadNoun(ws);
    const bool noun = out.what != Activity::None;
    // Asking the toy to do it, naming a game, or saying no, is not an offer.
    if (hasPhrase(j, {"number game", "riddle game"}) || asksToy(ws, j) ||
        hasPhrase(j, {"не буду",
                      "не хочу", "не загадаю", "не расскажу", "не спою", "don't want", "do not want"}))
        return false;

    // The child's own verb.
    const bool ask = hasWord(ws, {"загадаю", "загадываю"}) || hasPhrase(j, {"буду загадывать", "хочу загадать", "можно загадать"});
    const bool say = hasWord(ws, {"спрошу", "спрашиваю", "расскажу", "рассказываю", "спою", "задам"}) ||
                     hasPhrase(j, {"буду спрашивать", "буду задавать", "буду рассказывать", "буду петь", "буду показывать",
                                   "буду говорить", "буду ведущим", "буду ведущей", "хочу рассказать", "можно рассказать",
                                   "хочу спросить", "теперь я показываю", "я покажу", "теперь я пою", "теперь я говорю"});
    const bool thought = !hasWord(ws, {"ты"}) &&
                         hasWord(ws, {"загадал", "загадала", "задумал", "задумала", "придумал", "придумала"});
    const bool enI = hasPhrase(j, {"i'll", "ill", "i will", "let me", "can i", "could i", "may i", "i want to", "i wanna",
                                   "i'm going to", "i have", "i've got", "i got", "i know", "i'm thinking of"});
    const bool enDo = hasPhrase(j, {"ask", "tell", "tell you", "think of", "thinking of", "sing you", "me sing", "have a",
                                    "have an", "got a", "know a", "give you", "ask you"});
    // The roles themselves.
    const bool myTurn = hasPhrase(j, {"моя очередь", "теперь моя", "поменяемся", "меняемся", "my turn", "let's swap",
                                      "let's switch", "swap roles", "now me", "давай теперь я", "давай наоборот"}) ||
                        (ws.size() <= 3 && !ws.empty() && (ws.back() == "я" || ws.back() == "me") &&
                         (ws.size() == 1 || hasWord(ws, {"давай", "теперь", "можно", "let", "now"})));
    const bool youGuess =
        hasPhrase(j, {"ты отгадай", "ты отгадывай", "ты угадай", "ты угадывай", "ты отвечай", "ты ответь", "ты отгадаешь",
                      "ты угадаешь", "ты будешь отгадывать", "ты будешь угадывать", "you guess", "you answer",
                      "you have to guess", "you try to guess"});
    const bool mine = noun && (hasPhrase(j, {"у меня есть", "у меня загадка", "я знаю", "послушай", "моя загадка", "отгадай", "отгадай мою", "угадай мою",
                                             "угадай мое", "мое число", "guess my", "listen to my", "here's a"}) ||
                               (ws.size() <= 3 && hasWord(ws, {"слушай"})));

    // "Давай я расскажу", with nothing named: counts where telling is the game.
    const bool sure = hasWord(ws, {"давай", "теперь", "можно", "хочу", "буду", "тебе", "сам", "сама"});
    const bool vague = (say && sure) || hasPhrase(j, {"now i ask", "i ask you"});
    out.plain = ask || myTurn || youGuess;
    if (!(ask || myTurn || youGuess || mine || vague || (say && (noun || hasWord(ws, {"спою"}))) ||
          (thought && noun) || (enI && enDo && (noun || hasPhrase(j, {"ask you", "ask one", "ask"})))))
        return false;
    // "Спою" names it well enough.
    if (!noun && hasWord(ws, {"спою"})) out.what = Activity::Sing;
    out.content = contentOf(ws);
    return true;
}

// What is left after a refusal: "не хочу загадки, давай города" -> "давай города".
// refused: there was one.
std::string withoutRefused(const std::vector<std::string>& ws, bool& refused) {
    std::string s;
    refused = false;
    bool skip = false;
    for (size_t i = 0; i < ws.size(); ++i) {
        const std::string& w = ws[i];
        const std::string next = i + 1 < ws.size() ? ws[i + 1] : "";
        if ((w == "не" && (next == "хочу" || next == "буду" || next == "надо" || next == "нравится")) ||
            ((w == "don't" || w == "dont") && (next == "want" || next == "like"))) {
            skip = refused = true;
            ++i;
            continue;
        }
        if (w.rfind("надоел", 0) == 0) {
            skip = refused = true;
            continue;
        }
        if (skip && hasWord({w}, {"хочу", "давай", "а", "лучше", "let's", "but", "want", "play"})) skip = false;
        if (!skip) s += w + " ";
    }
    return s;
}

// A number named after "до" / "to" ("от одного до двадцати").
std::optional<int> upperLimit(const std::vector<std::string>& ws) {
    static const std::pair<const char*, int> k[] = {
        {"двенадцати", 12}, {"пятнадцати", 15}, {"двадцати", 20}, {"тридцати", 30}, {"сорока", 40},
        {"пятидесяти", 50}, {"шестидесяти", 60}, {"семидесяти", 70}, {"восьмидесяти", 80}, {"девяноста", 90},
        {"ста", 100}, {"тысячи", 1000}, {"трех", 3}, {"четырех", 4}, {"пяти", 5}, {"hundred", 100}, {"thousand", 1000}};
    for (size_t i = 0; i + 1 < ws.size(); ++i) {
        if (ws[i] != "до" && ws[i] != "to") continue;
        for (size_t n = i + 1; n < ws.size() && n <= i + 2; ++n)
            for (const auto& [name, v] : k)
                if (ws[n] == name) return v;
        const std::string& d = ws[i + 1];
        if (!d.empty() && d.size() <= 4 && std::all_of(d.begin(), d.end(), [](char c) { return c >= '0' && c <= '9'; }))
            return std::stoi(d);
        if (const std::optional<int> n = parseAge(d)) return n;
    }
    return std::nullopt;
}

// How much of a question of ours is in the child's words: 0..1. Words that
// every question has ("что", "это", "наоборот") do not count.
double overlap(const std::vector<std::string>& said, const std::string& question, size_t& found) {
    static const std::vector<const char*> common = {"what's", "что", "это", "кто", "как", "где", "его", "она", "они", "наоборот",
                                                    "лишнее", "the", "what", "who", "but", "can", "has", "opposite", "which",
                                                    "one", "odd", "does", "and", "you", "are", "for", "все"};
    size_t all = 0;
    found = 0;
    for (const auto& w : words(question)) {
        if (toU32(w).size() < 3 && !(w[0] >= '0' && w[0] <= '9')) continue;
        if (std::any_of(common.begin(), common.end(), [&](const char* c) { return w == matchKey(c); })) continue;
        ++all;
        const std::string stem = stemOf(w);
        if (std::any_of(said.begin(), said.end(), [&](const std::string& s) { return s.compare(0, stem.size(), stem) == 0; }))
            ++found;
    }
    return all ? static_cast<double>(found) / static_cast<double>(all) : 0;
}

// "сколько будет два плюс три", "7 - 4": the result as digits, "" if no sum.
std::string sumOf(const std::string& question) {
    std::string s;
    for (char c : question) {
        if (c == '+') s += " плюс ";
        else if (c == '*') s += " умножить ";
        else s += c;
    }
    for (size_t at = s.find(" - "); at != std::string::npos; at = s.find(" - ")) s.replace(at, 3, " минус ");
    std::string left, right;
    int op = 0;
    for (const auto& w : words(s)) {
        const int o = hasWord({w}, {"плюс", "прибавить", "plus", "add"})            ? 1
                      : hasWord({w}, {"минус", "отнять", "вычесть", "minus"})        ? 2
                      : hasWord({w}, {"умножить", "times", "multiplied"})            ? 3
                                                                                     : 0;
        if (o && op) return "";
        if (o) op = o;
        else (op ? right : left) += w + " ";
    }
    // Word by word: "будет два" is a birthday to parseAge ("almost two").
    auto number = [](const std::vector<std::string>& ws, bool last) -> std::optional<int> {
        for (size_t k = 0; k < ws.size(); ++k) {
            const size_t i = last ? ws.size() - 1 - k : k;
            const std::optional<int> n = parseAge(ws[i]);
            if (!n) continue;
            const size_t other = last ? i - 1 : i + 1;  // "двадцать три": both words
            if (other < ws.size()) {
                const std::optional<int> m = parseAge(ws[other]);
                const int tens = last ? m.value_or(0) : *n, ones = last ? *n : m.value_or(0);
                if (m && tens >= 20 && tens % 10 == 0 && ones >= 1 && ones <= 9) return tens + ones;
            }
            return n;
        }
        return std::nullopt;
    };
    const std::optional<int> a = number(words(left), true), b = number(words(right), false);
    if (!op || !a || !b) return "";
    return std::to_string(op == 1 ? *a + *b : op == 2 ? *a - *b : *a * *b);
}

bool isPraise(const std::vector<std::string>& ws) {
    return !hasWord(ws, {"не", "нет", "no", "not"}) &&
           (hasWord(ws, {"правильно", "верно", "точно", "угадал", "угадала", "отгадал", "отгадала", "молодец", "умница", "right",
                         "correct", "exactly", "yep", "yeah"}));
}

}  // namespace

GameWish gameWish(const std::string& utterance) {
    GameWish g;
    const auto ws = words(utterance);
    if (ws.empty()) return g;
    const std::string j = joined(ws);
    const size_t n = ws.size();
    auto with = [&](Wish w) {
        g.wish = w;
        return g;
    };

    // Another item, before "я знаю загадку": "эту загадку я знаю".
    const bool known = hasPhrase(j, {"эту я знаю", "я знаю эту", "я это знаю", "я эту знаю", "эту загадку я знаю", "уже было",
                                     "уже была", "i know this one", "i know that one", "i've heard"});
    if ((known && n <= 6) ||
        (n <= 6 && hasStem(ws, {"друг"}) &&
         hasPhrase(j, {"другую", "другую загадку", "другое число", "другую песенку", "другую песню", "другой вопрос",
                       "другое слово", "другое животное", "другую сказку", "другую шутку"}) &&
         !hasPhrase(j, {"другую игру"})) ||
        (n <= 3 && hasStem(ws, {"следующ", "пропус", "дальше", "skip"})) ||
        (n <= 2 && hasWord(ws, {"next", "pass"})) ||
        (n <= 6 && hasPhrase(j, {"another one", "another riddle", "another number", "another song", "another question",
                                 "different one", "different riddle", "next one", "next question", "new one"})) ||
        (n <= 5 && hasPhrase(j, {"новую загадку", "еще загадку", "еще одну загадку"})))
        return with(Wish::Another);

    GameWish lead;
    if (offersToLead(ws, j, lead)) {
        lead.wish = Wish::Lead;
        return lead;
    }
    if (hasPhrase(j, {"твоя очередь", "теперь ты", "давай ты", "ты загадаешь", "я буду отгадывать", "я буду угадывать", "лучше ты", "ты давай", "ты загадай", "ты загадывай",
                      "ты спрашивай", "ты рассказывай", "ты расскажи", "your turn", "now you", "you ask", "you go", "you tell", "you do it"}) ||
        (n == 1 && hasWord(ws, {"ты", "твоя", "yours", "you"})))
        return with(Wish::ToyLeads);

    // A different game: said, or the one that is running refused by name.
    bool refused = false;
    const std::string rest = withoutRefused(ws, refused);
    if (refused && !hasPhrase(j, {"не хочу играть", "не буду играть", "надоело", "надоела игра"})) {
        const Activity named = activityRequest(utterance, true), instead = activityRequest(rest, true);
        if (named != Activity::None || instead != Activity::None) {
            g.what = instead == Activity::Play || instead == Activity::Stop ? Activity::None : instead;
            return with(Wish::Other);
        }
    }
    if (n <= 7 && (hasPhrase(j, {"другую игру", "другая игра", "в другое", "что-нибудь другое", "что-то другое", "давай другое",
                                 "другое давай", "что нибудь другое", "поменяем игру", "сменим игру", "новую игру", "another game", "different game", "something else",
                                 "new game", "change the game", "i'm bored", "this is boring"}) ||
                   (n <= 4 && hasWord(ws, {"скучно", "boring"}))))
        return with(Wish::Other);

    if (n <= 7 && (hasStem(ws, {"посложн", "потрудн"}) || hasWord(ws, {"сложнее", "труднее", "harder", "tougher"}) ||
                   hasPhrase(j, {"слишком легко", "слишком легкая", "слишком легкое", "слишком просто", "очень легко", "для малышей", "too easy",
                                 "for babies"})))
        return with(Wish::Harder);
    if (n <= 7 && (hasStem(ws, {"полегч", "попрощ"}) || hasWord(ws, {"легче", "проще", "easier", "simpler"}) ||
                   hasPhrase(j, {"слишком сложно", "слишком трудно", "слишком сложная", "слишком трудная", "too hard",
                                 "too difficult"})))
        return with(Wish::Easier);
    if (n <= 6 && asksHint(ws)) return with(Wish::Hint);
    if (hasPhrase(j, {"новое правило", "мое правило", "мои правила", "моим правилам", "другие правила", "давай так", "давай кто", "new rule", "my rule", "my rules",
                      "different rules"}) ||
        (n <= 3 && upperLimit(ws)) ||
        (n <= 7 && upperLimit(ws) && hasWord(ws, {"давай", "от", "можно", "from", "let's", "up", "хочу"})))
        return with(Wish::OwnRule);
    return g;
}

void Companion::setBand(AgeBand band) {
    if (band != childBand_) level_ = 0;  // a new child, or a birthday: start from the age again
    childBand_ = band;
    band_ = static_cast<AgeBand>(std::clamp(static_cast<int>(band) + level_, static_cast<int>(AgeBand::Two),
                                            static_cast<int>(AgeBand::NinePlus)));
}

int Companion::numberTries() const {
    // A range the child made bigger needs more guesses.
    int need = 2;
    for (int m = numberMax(); m > 1; m /= 2) ++need;
    return std::max(rules(band_).numberTries, ownMax_ ? need : 0);
}

bool Companion::takeRange(const std::string& utterance) {
    const std::optional<int> max = upperLimit(words(utterance));
    if (!max || *max < 2 || *max > 1000) return false;
    ownMax_ = *max;
    return true;
}

Companion::Choice Companion::current() const {
    const Game g = choosing() ? lastGame_ : game_;
    return {g, g == Game::Word ? lastWord_ : nullptr};
}

std::optional<CompanionReply> Companion::followWish(const std::string& utterance, const Understanding* u, Lang lang) {
    if (u && u->correct && *u->correct) return std::nullopt;  // a right answer, whatever else it sounds like
    if (activityRequest(utterance) == Activity::Stop && words(utterance).size() <= 5) return std::nullopt;
    GameWish w = gameWish(utterance);
    if (w.wish == Wish::ToyLeads && words(utterance).size() == 1 && !choosing()) w.wish = Wish::None;  // too little
    if (w.wish == Wish::None && u && u->wish != Wish::None && u->intent != Intent::Yes && u->intent != Intent::No &&
        !u->correct) {
        // "Загадай загадку" asks the toy, whatever the model made of it.
        if (const auto ws = words(utterance); u->wish == Wish::Lead && (asksToy(ws, joined(ws)) || !namesSelf(ws))) return std::nullopt;
        w.wish = u->wish;
        w.what = u->activity;
        w.plain = true;
        w.content.clear();
        // The model may call the riddle itself "lead": it is already the child's turn.
        if (game_ == Game::Lead && w.wish == Wish::Lead) return std::nullopt;
    }
    if (w.wish == Wish::None) return std::nullopt;
    // "Летим дальше!", "теперь ты": said inside the child's own make-believe.
    if (game_ == Game::Word && word_ && word_->engine == WordEngine::Story && step_ >= kOwnRoles && w.wish != Wish::Other)
        return std::nullopt;
    if (game_ == Game::Lead) {
        // Words of the child's own riddle or story are not wishes.
        const bool open = leadStep_ == LeadStep::Ask;
        if (open && words(utterance).size() > 6) return std::nullopt;
        if (w.wish == Wish::Hint || w.wish == Wish::Harder || w.wish == Wish::Easier) return std::nullopt;
        if (open && lead_ == LeadKind::Story && w.wish != Wish::ToyLeads && w.wish != Wish::Lead && w.wish != Wish::Other)
            return std::nullopt;
    }
    const bool idle = game_ == Game::None || game_ == Game::Joke || (game_ == Game::Choosing && lastGame_ == Game::None);
    // Turns are already shared in these: "твоя очередь" there is not a swap.
    const bool turns = game_ == Game::Word && word_ &&
                       (word_->engine == WordEngine::Chain || word_->engine == WordEngine::Picnic);
    const bool ruleGame = game_ == Game::Word && word_ && word_->engine == WordEngine::Rule;

    // The words of the toy's lead-in, then the game goes on.
    auto back = [&](Line l) {
        CompanionReply r;
        r.say = line(l, lang) + " " + reminder(lang);
        r.expectAnswer = true;
        r.source = "script";
        return r;
    };

    switch (w.wish) {
        case Wish::None: return std::nullopt;

        case Wish::Lead: return letChildLead(w, utterance, u, lang);

        case Wish::ToyLeads:
            // "Теперь ты загадай загадку": the game named is started as usual.
            // (In twenty questions a bare "теперь ты загадай" means an animal.)
            if (activityRequest(utterance) != Activity::None && game_ != Game::Lead &&
                !(game_ == Game::Word && word_->engine == WordEngine::Guesser && leadNoun(words(utterance)) == Activity::None))
                return std::nullopt;
            if (game_ == Game::Lead || (game_ == Game::AskMore && lastGame_ == Game::Lead)) return toyLeadsAgain(lang);
            if (game_ == Game::Word && word_->engine == WordEngine::Guesser) return toyLeadsAgain(lang);
            if (game_ == Game::AskMore) return start(current(), lang, "");
            // It is the toy's turn already: say the question again.
            if (playing() && !turns && game_ != Game::Song) return back(Line::Okay);
            return std::nullopt;

        case Wish::Another:
            if (idle || turns) return std::nullopt;
            if (game_ == Game::Choosing) return std::nullopt;
            return anotherItem(lang, line(Line::Another, lang) + " ");

        case Wish::Other: {
            if (idle && w.what == Activity::None) return std::nullopt;
            const std::string lead = line(Line::OtherGame, lang) + " ";
            const Choice now = current();
            if (w.what != Activity::None) {
                std::optional<Choice> next;
                if (w.what == Activity::Riddle) next = Choice{Game::Riddle};
                else if (w.what == Activity::Number) next = Choice{Game::Number};
                else if (w.what == Activity::Animal) next = Choice{Game::Animal};
                else if (w.what == Activity::GuessTune) next = Choice{Game::Tune};
                else if (w.what == Activity::Joke) return joke(lang, u);
                else if (w.what == Activity::Sing) {
                    SongRequest req = songRequest(utterance, lang);
                    if (req.ask == SongAsk::None) req.ask = SongAsk::Any;
                    return startSong(req, lang, lead);
                } else if (const WordGame* g = findWordGame(w.what)) {
                    next = Choice{Game::Word, g};
                }
                if (next && (next->game != now.game || next->word != now.word)) return start(*next, lang, lead);
            }
            CompanionReply r;
            r.say = lead + line(Line::WhichGame, lang, {{"games", listChoices(lang, 4, &now)}});
            r.expectAnswer = true;
            r.source = "script";
            game_ = Game::Choosing;
            return r;
        }

        case Wish::Harder:
        case Wish::Easier: {
            if (idle || game_ == Game::Song || talkGame()) return std::nullopt;
            const bool up = w.wish == Wish::Harder;
            const AgeBand was = band_;
            level_ = std::clamp(level_ + (up ? 1 : -1), -1, 1);
            setBand(childBand_);
            if (band_ == was) {
                if (game_ == Game::AskMore) return anotherItem(lang, line(up ? Line::NoHarder : Line::NoEasier, lang) + " ");
                return back(up ? Line::NoHarder : Line::NoEasier);
            }
            ownMax_ = 0;
            return anotherItem(lang, line(up ? Line::Harder : Line::Easier, lang) + " ");
        }

        case Wish::Hint: {
            const std::string sure = t(lang, "Конечно, помогу! ", "Sure, I'll help! ");
            CompanionReply r;
            r.expectAnswer = true;
            if (game_ == Game::Animal) {
                const AnimalPuzzle& ap = animalPuzzles(lang_)[item_];
                if (clue_ + 1 >= static_cast<int>(ap.clues.size())) {
                    r.say = sure + t(lang, "Первая буква — «", "It starts with \"") +
                            capitalised(firstLetter(bareAnswer(ap.answer))) + t(lang, "». Кто это?", "\". Who is it?");
                    return r;
                }
                r.say = sure + ap.clues[++clue_] + t(lang, " Кто это?", " Who is it?");
                return r;
            }
            if (game_ == Game::Number) {
                const int half = numberMax() / 2;
                r.say = sure + (target_ > half ? t(lang, "Моё число больше, чем ", "My number is bigger than ") + std::to_string(half)
                                               : t(lang, "Моё число меньше, чем ", "My number is smaller than ") +
                                                     std::to_string(half + 1)) + "!";
                return r;
            }
            if (game_ != Game::Word) return std::nullopt;  // riddles and tunes have their own clues
            if (word_->engine == WordEngine::Maths) {
                hinted_ = true;
                r.say = sure + sumHint(lang) + question_;
                r.show = CompanionReply::Show::Caption;
                r.caption = sumCaption_;
                return r;
            }
            if (word_->engine == WordEngine::Gap || word_->engine == WordEngine::Transform ||
                word_->engine == WordEngine::Colour) {
                const WordItem& it = wordItems(*word_, lang_)[item_];
                const std::string first = firstLetter(bareAnswer(it.answer));
                if (first.empty() || (first[0] >= '0' && first[0] <= '9')) return std::nullopt;
                r.say = sure + t(lang, "Начинается на «" + first + "». ", "It starts with \"" + first + "\". ") +
                        wordQuestion(lang_);
                if (word_->engine == WordEngine::Colour) {
                    r.show = CompanionReply::Show::Colour;
                    if (const Colour* c = findColour(it.stems.front())) r.rgb = c->rgb;
                } else {
                    r.show = CompanionReply::Show::Caption;
                    r.caption = first + "…";
                }
                return r;
            }
            return std::nullopt;
        }

        case Wish::OwnRule: {
            if (ruleGame || idle) return std::nullopt;
            const Game now = current().game;
            if ((now == Game::Number || (now == Game::Lead && lead_ == LeadKind::Number)) && takeRange(utterance)) {
                if (now == Game::Lead) return startLead(LeadKind::Number, lang);
                return startNumber(lang, line(Line::Okay, lang) + " ");
            }
            if (!playing()) return std::nullopt;
            if (u && !u->reaction.empty()) {
                // Kept for the model, which plays along in its reactions.
                std::u32string rule = toU32(utterance);
                if (rule.size() > 120) rule.resize(120);
                std::u32string all = toU32(ownRules_ + (ownRules_.empty() ? "" : "; ")) + rule;
                if (all.size() > 300) all = rule;
                ownRules_ = toUtf8(all);
                CompanionReply r;
                r.say = u->reaction + (u->reaction.back() == '?' ? "" : " " + reminder(lang));
                r.expectAnswer = true;
                r.source = "llm:" + u->source;
                return r;
            }
            return back(Line::CantPlayThat);
        }
    }
    return std::nullopt;
}

std::optional<CompanionReply> Companion::letChildLead(const GameWish& w, const std::string& utterance,
                                                      const Understanding* u, Lang lang) {
    const Choice now = current();
    const bool idle = now.game == Game::None || now.game == Game::Joke;
    if (game_ == Game::Song && !w.plain && !hasWord(words(utterance), {"давай", "теперь", "можно", "хочу", "let", "i'll"}))
        return std::nullopt;  // sung words
    if (!w.plain && w.what == Activity::None) {
        const bool telling = hasStem(words(utterance), {"расска"});
        const bool tells = now.game == Game::Joke || (now.game == Game::Lead && lead_ != LeadKind::Number) ||
                           (now.game == Game::Word && now.word &&
                            (now.word->engine == WordEngine::Story || now.word->engine == WordEngine::Builder));
        const bool asks = now.game == Game::Riddle || now.game == Game::Animal || now.game == Game::Lead ||
                          (now.game == Game::Word && now.word && !tells);
        if (telling ? !tells : !asks) return std::nullopt;
    }
    // "Давай я буду спрашивать" with nothing running is the game of asking.
    if (now.game == Game::None && w.what == Activity::None &&
        (!w.plain || activityRequest(utterance) == Activity::AskMe)) {
        if (activityRequest(utterance) == Activity::AskMe || !w.plain || words(utterance).size() < 2) return std::nullopt;
    }

    LeadKind kind = LeadKind::Riddle;
    leadWord_ = nullptr;
    switch (w.what) {
        case Activity::Riddle: break;
        case Activity::Number: kind = LeadKind::Number; break;
        case Activity::Joke: kind = LeadKind::Joke; break;
        case Activity::Sing:
        case Activity::GuessTune: kind = LeadKind::Song; break;
        case Activity::Story:
        case Activity::Build:
        case Activity::Pretend: kind = LeadKind::Story; break;
        case Activity::Twenty:
        case Activity::Animal:
            if (const WordGame* g = findWordGame(Activity::Twenty)) return startWord(*g, lang, "");
            break;
        default: {
            const WordGame* g = w.what != Activity::None ? findWordGame(w.what)
                                : now.game == Game::Word ? now.word
                                                         : nullptr;
            if (g) {
                CompanionReply r;
                r.expectAnswer = true;
                switch (g->engine) {
                    case WordEngine::Chain:
                    case WordEngine::Picnic:
                    case WordEngine::Guesser:
                        // Already the child's turn.
                        if (game_ != Game::Word || word_ != g) return startWord(*g, lang, "");
                        r.say = line(Line::YourTurn, lang) + " " + wordQuestion(lang_);
                        return r;
                    case WordEngine::Hider: return startWord(*findWordGame(Activity::Twenty), lang, "");
                    case WordEngine::Story:
                    case WordEngine::Builder: kind = LeadKind::Story; break;
                    case WordEngine::Move:
                    case WordEngine::Freeze: kind = LeadKind::Move; break;
                    default: kind = LeadKind::Question; break;
                }
                leadWord_ = g;
            } else if (now.game == Game::Lead) {
                kind = lead_;
                leadWord_ = lastWord_;
            } else if (now.game == Game::Number) {
                kind = LeadKind::Number;
            } else if (now.game == Game::Animal) {
                return startWord(*findWordGame(Activity::Twenty), lang, "");
            } else if (now.game == Game::Joke && !hasStem(words(utterance), {"загад"})) {
                kind = LeadKind::Joke;
            } else if (now.game == Game::Song || now.game == Game::Tune) {
                kind = LeadKind::Song;
            } else if (idle && !w.plain) {
                return std::nullopt;
            }
        }
    }
    if (kind == LeadKind::Number) takeRange(utterance);
    CompanionReply r = startLead(kind, lang);
    // "Я загадала число": ready already.
    if (kind == LeadKind::Number && hasWord(words(utterance), {"загадал", "загадала", "задумал", "задумала", "придумал",
                                                               "придумала", "thinking"}))
        return leadNumber(t(lang, "готово", "ready"), nullptr, lang);
    // The riddle or the joke came along with the offer.
    if (!w.content.empty() && kind != LeadKind::Number && kind != LeadKind::Song) return leadTurn(w.content, u, lang);
    return r;
}

CompanionReply Companion::startLead(LeadKind kind, Lang lang) {
    game_ = Game::Lead;
    lastGame_ = Game::Lead;
    lang_ = lang;
    lead_ = kind;
    leadStep_ = LeadStep::Ask;
    leadText_.clear();
    leadGuesses_.clear();
    tries_ = 0;
    round_ = 0;
    silences_ = 0;
    static const char* const ids[] = {"game.child_riddle", "game.child_number", "game.child_question", "game.child_joke",
                                      "game.child_story",  "game.child_song",   "game.child_moves"};
    source_ = ids[static_cast<size_t>(kind)];
    return leadPrompt(lang);
}

// "Загадывай, я слушаю!", with more time than usual to remember one.
CompanionReply Companion::leadPrompt(Lang lang) {
    static const Line k[] = {Line::YourRiddle, Line::YourNumber, Line::YourQuestion, Line::YourJoke,
                             Line::YourStory,  Line::YourSong,   Line::YourMove};
    question_ = line(k[static_cast<size_t>(lead_)], lang, {{"max", upTo(lang, numberMax())}});
    CompanionReply r;
    r.say = question_;
    r.expectAnswer = true;
    r.answerWaitMs = 20000;
    return r;
}

CompanionReply Companion::leadDone(Lang lang, const std::string& lead) {
    static const char* const ru[] = {"Загадаешь", "Загадаешь", "Спросишь", "Расскажешь", "Расскажешь", "Споёшь", "Придумаешь"};
    static const char* const en[] = {"Will you ask", "Will you think of", "Will you ask", "Will you tell",
                                     "Will you tell", "Will you sing",    "Will you think of"};
    const size_t k = static_cast<size_t>(lead_);
    game_ = Game::AskMore;
    lastGame_ = Game::Lead;
    CompanionReply r;
    r.say = lead + " " + line(Line::MoreYours, lang, {{"again", t(lang, ru[k], en[k])}});
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Celebrate;
    return r;
}

CompanionReply Companion::toyLeadsAgain(Lang lang) {
    const std::string lead = line(Line::Okay, lang) + " ";
    if (game_ == Game::Word)  // from twenty questions: the toy hides an animal
        return band_ == AgeBand::NinePlus ? startWord(*findWordGame(Activity::AskMe), lang, lead) : startAnimal(lang, lead);
    silences_ = 0;
    switch (lead_) {
        case LeadKind::Number: return startNumber(lang, lead);
        case LeadKind::Joke: return joke(lang, nullptr);
        case LeadKind::Story: return startWord(*findWordGame(Activity::Story), lang, lead);
        case LeadKind::Song: {
            SongRequest any;
            any.ask = SongAsk::Any;
            return startSong(any, lang, lead);
        }
        case LeadKind::Question:
        case LeadKind::Move:
            if (leadWord_) return startWord(*leadWord_, lang, lead);
            break;
        case LeadKind::Riddle: break;
    }
    return startRiddle(lang, lead);
}

CompanionReply Companion::anotherItem(Lang lang, const std::string& lead) {
    const Choice c = current();
    silences_ = 0;
    if (c.game == Game::Lead) {
        CompanionReply r = startLead(lead_, lang);
        r.say = line(Line::Okay, lang) + " " + r.say;
        return r;
    }
    if (c.game == Game::Song) {
        SongRequest any;
        any.ask = SongAsk::Any;
        return startSong(any, lang, lead);
    }
    if (game_ == Game::Word && word_) return nextWordItem(lang, lead);
    return start(c, lang, lead);
}

std::string Companion::knownAnswer(const std::string& question, Lang lang) const {
    const auto said = words(question);
    std::string best;
    double bestShare = 0;
    auto consider = [&](const std::string& ours, const std::string& answer) {
        size_t found = 0;
        const double share = overlap(said, ours, found);
        // One word is enough only when that is all our question has.
        if (share >= 0.6 && (found >= 2 || (share >= 1.0 && said.size() <= 4)) && share > bestShare) {
            bestShare = share;
            best = answer;
        }
    };
    if (lead_ == LeadKind::Riddle || !leadWord_) {
        for (const auto& r : riddles(lang)) {
            const std::string q = r.question;
            consider(q, r.answer);
            // Children often stop after the first line: "сидит дед, во сто шуб одет".
            size_t found = 0;
            const double share = overlap(said, q.substr(0, q.find('.')), found);
            if (share >= 0.7 && found >= 3 && share > bestShare) {
                bestShare = share;
                best = r.answer;
            }
        }
        return best.empty() ? "" : capitalised(best);
    }
    if (const std::string sum = sumOf(question); !sum.empty()) return sum;
    if (leadWord_->engine == WordEngine::Maths) return "";
    for (const auto& it : wordItems(*leadWord_, lang)) {
        std::string answer = it.answer;
        if (leadWord_->engine == WordEngine::Three) {
            std::vector<std::string> three(it.steps.begin(), it.steps.begin() + static_cast<long>(std::min<size_t>(3, it.steps.size())));
            answer = listing(lang, three);
        } else if (leadWord_->engine == WordEngine::Spell && it.steps.size() > 2) {
            answer = it.steps[2];
        }
        consider(it.prompt, answer);
    }
    return best.empty() ? "" : capitalised(best);
}

// The toy's guess at what the child asked, or an honest "не знаю".
CompanionReply Companion::leadGuess(const Understanding* u, Lang lang, const std::string& lead) {
    CompanionReply r;
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Caption;
    r.caption = "?";
    std::string guess = tries_ == 0 ? knownAnswer(leadText_, lang) : std::string();
    const bool ours = !guess.empty();
    if (guess.empty() && u && !u->reaction.empty() &&
        joined(words(leadGuesses_)).find(joined(words(u->reaction))) == std::string::npos)
        guess = u->reaction;
    if (guess.empty()) {
        leadStep_ = LeadStep::Reveal;
        question_ = line(Line::TellAnswer, lang);
        r.say = question_;
        return r;
    }
    ++tries_;
    leadStep_ = LeadStep::Check;
    leadGuesses_ += (leadGuesses_.empty() ? "" : "; ") + guess;
    const char last = guess.back();
    if (ours && last != '.' && last != '!' && last != '?') guess += "!";
    question_ = guess.back() == '?' ? guess : guess + " " + line(Line::IsItRight, lang);
    r.say = lead + question_;
    if (!ours) r.source = "llm:" + u->source;
    return r;
}

std::optional<CompanionReply> Companion::leadQuestion(const std::string& utterance, const Understanding* u, Lang lang) {
    const auto ws = words(utterance);
    // One go of a word game has a few questions; a riddle is asked one by one.
    auto done = [&](const std::string& lead) {
        if (lead_ == LeadKind::Question && ++round_ < std::min(gameRounds(band_), 5)) {
            leadStep_ = LeadStep::Ask;
            leadText_.clear();
            leadGuesses_.clear();
            tries_ = 0;
            question_ = line(Line::AskMeMore, lang);
            CompanionReply r;
            r.say = lead + " " + question_;
            r.expectAnswer = true;
            r.answerWaitMs = 20000;
            r.show = CompanionReply::Show::Celebrate;
            return r;
        }
        return leadDone(lang, lead);
    };
    const bool aside = u && u->intent == Intent::Chat && !u->reaction.empty() && u->reaction.back() != '?';

    if (leadStep_ == LeadStep::Ask) {
        // "Не помню", "забыл": the toy offers one of its own.
        if (ws.size() <= 5 && (givesUp(utterance) || hasStem(ws, {"забыл", "forgot"}) ||
                               hasPhrase(joined(ws), {"не помню", "don't remember", "can't remember"}))) {
            offered_.assign(1, leadWord_ && lead_ == LeadKind::Question ? Choice{Game::Word, leadWord_} : Choice{Game::Riddle});
            game_ = Game::Choosing;
            CompanionReply r;
            r.say = line(Line::ThenMe, lang);
            r.expectAnswer = true;
            r.source = "script";
            return r;
        }
        // "Загадала!", with nothing asked: the child is thinking of something.
        if (lead_ == LeadKind::Riddle && ws.size() <= 3 &&
            hasWord(ws, {"загадал", "загадала", "готово", "готов", "готова", "придумал", "придумала", "ready", "done"}))
            return startWord(*findWordGame(Activity::Twenty), lang, "");
        if (std::all_of(ws.begin(), ws.end(), offerWord)) return leadPrompt(lang);
        if (aside && ws.size() <= 6) return std::nullopt;
        if (!u && asksQuestion(utterance) && hasWord(ws, {"ты", "you"}) && ws.size() <= 5) {  // about the toy, not a riddle
            CompanionReply r;
            r.say = line(Line::DontKnow, lang) + " " + question_;
            r.expectAnswer = true;
            return r;
        }
        leadText_ = utterance;
        return leadGuess(u, lang, "");
    }

    const bool more = hasPhrase(joined(ws), {"думай", "подумай", "еще раз", "попробуй", "попробуй еще", "угадывай", "guess again", "try again",
                                             "think", "keep guessing"});
    if (leadStep_ == LeadStep::Check) {
        const std::optional<bool> yes = isPraise(ws) ? std::optional<bool>(true) : yesOrNo(utterance, u);
        if (yes && *yes) return done(lead_ == LeadKind::Riddle ? line(Line::GotYours, lang) : line(Line::WellDone, lang));
        // "Нет, это огурец" tells the answer; "нет, оно зелёное" is a hint.
        std::string rest;
        for (const auto& w : ws)
            if (!hasWord({w}, {"нет", "не", "неа", "правильно", "неправильно", "неверно", "no", "nope", "wrong", "not"}))
                rest += w + " ";
        const bool told = hasWord(ws, {"это", "it's", "its", "ответ", "answer"});
        const std::string answer = more ? std::string() : guessToSay(rest, told);
        if (!answer.empty() && (told || !yes) && !hasStem(words(answer), {"оно", "он", "она"})) {
            leadStep_ = LeadStep::Reveal;
            return leadQuestion(rest, u && !u->reaction.empty() && u->reaction.back() != '?' ? u : nullptr, lang);
        }
        if (!yes && aside) return std::nullopt;
        if (!yes && !more && words(rest).empty()) {
            CompanionReply r;
            r.say = question_;
            r.expectAnswer = true;
            return r;
        }
        if (!words(rest).empty() && !more) leadText_ += ". " + rest;
        if (tries_ >= 3) {
            leadStep_ = LeadStep::Reveal;
            question_ = line(Line::TellAnswer, lang);
            CompanionReply r;
            r.say = question_;
            r.expectAnswer = true;
            return r;
        }
        return leadGuess(u, lang, t(lang, "Хм! ", "Hmm! "));
    }

    // Reveal: the child tells the answer, or wants one more guess.
    if (!more && hasWord(ws, {"оно", "он", "она"}) && !hasWord(ws, {"это", "ответ"})) {  // one more hint
        leadText_ += ". " + utterance;
        if (tries_ < 3) return leadGuess(u && !u->reaction.empty() && u->reaction.back() == '?' ? u : nullptr, lang, t(lang, "Хм! ", "Hmm! "));
    }
    if (isNonAnswer(utterance) && !givesUp(utterance))
        return done(t(lang, "Хорошо, пусть это будет секрет!", "Okay, let's keep it a secret!"));
    if (u && !u->reaction.empty() && u->reaction.back() == '?' && tries_ < 3 &&
        (more || u->intent == Intent::No || asksHint(ws)))
        return leadGuess(u, lang, "");
    if (givesUp(utterance)) return done(t(lang, "И я не знаю! Вот это загадка! ", "I don't know either! What a mystery! "));
    if (aside && u->intent == Intent::Chat) return std::nullopt;
    if (more || std::all_of(ws.begin(), ws.end(), [](const std::string& w) { return hasWord({w}, {"да", "нет", "yes", "no"}); })) {
        CompanionReply r;
        r.say = question_ = line(Line::TellAnswer, lang);
        r.expectAnswer = true;
        return r;
    }
    if (u && !u->reaction.empty() && u->reaction.back() != '?') return done(u->reaction);
    const std::string answer = guessToSay(utterance, true);
    return done((answer.empty() ? "" : answer + "! ") + line(Line::FooledMe, lang));
}

CompanionReply Companion::numberGuess(Lang lang, const std::string& lead) {
    CompanionReply r;
    r.expectAnswer = true;
    if (low_ > high_) {
        leadStep_ = LeadStep::Reveal;
        question_ = line(Line::MixedUp, lang);
        r.say = lead + question_;
        return r;
    }
    ++tries_;
    leadStep_ = LeadStep::Check;
    target_ = low_ + (high_ - low_) / 2;
    question_ = t(lang, "Это ", "Is it ") + std::to_string(target_) + "?";
    r.say = lead + question_;
    // The first time, say how to help.
    if (tries_ == 1)
        r.say += t(lang, " Скажи «да», «больше» или «меньше».", " Say yes, higher or lower.");
    r.show = CompanionReply::Show::Number;
    r.number = target_;
    return r;
}

std::optional<CompanionReply> Companion::leadNumber(const std::string& utterance, const Understanding* u, Lang lang) {
    const auto ws = words(utterance);
    const std::optional<int> n = parseAge(utterance);
    if (leadStep_ == LeadStep::Ask) {
        if (n && ws.size() <= 4) {  // the secret, said aloud
            CompanionReply r;
            r.say = question_ = line(Line::Secret, lang);
            r.expectAnswer = true;
            return r;
        }
        if (hasStem(ws, {"подожд", "сейчас", "wait"}) || hasPhrase(joined(ws), {"не готов", "не готова", "еще нет", "not yet"})) {
            CompanionReply r;
            r.say = line(Line::TakeYourTime, lang);
            r.expectAnswer = true;
            r.answerWaitMs = 20000;
            return r;
        }
        low_ = 1;
        high_ = numberMax();
        return numberGuess(lang, "");
    }
    if (leadStep_ == LeadStep::Reveal) {
        const std::string said = n ? std::to_string(*n) + "! " : std::string();
        return leadDone(lang, said + line(Line::FooledMe, lang));
    }
    const bool higher = hasStem(ws, {"больш", "побольш", "выше", "higher", "bigger", "more"}),
               lower = hasStem(ws, {"меньш", "поменьш", "ниже", "lower", "smaller", "less"});
    if (higher != lower) {
        if (higher) low_ = target_ + 1;
        else high_ = target_ - 1;
        return numberGuess(lang, "");
    }
    if (n && *n != target_) return leadDone(lang, std::to_string(*n) + "! " + line(Line::FooledMe, lang));
    const std::optional<bool> yes = n || isPraise(ws) ? std::optional<bool>(true) : yesOrNo(utterance, u);
    if (yes && *yes) {
        CompanionReply r = leadDone(lang, t(lang, "Ура! Твоё число — ", "Hooray! Your number is ") + std::to_string(target_) + "!");
        r.caption = std::to_string(target_);
        return r;
    }
    if (!yes && u && u->intent == Intent::Chat && !u->reaction.empty()) return std::nullopt;
    CompanionReply r;
    r.expectAnswer = true;
    r.say = yes ? t(lang, "Больше или меньше?", "Higher or lower?")
                : question_ + t(lang, " Скажи «да», «больше» или «меньше».", " Say yes, higher or lower.");
    r.show = CompanionReply::Show::Number;
    r.number = target_;
    return r;
}

std::optional<CompanionReply> Companion::leadTurn(const std::string& utterance, const Understanding* u, Lang lang) {
    const auto ws = words(utterance);
    const std::string j = joined(ws);
    const std::string react = u ? u->reaction : std::string();
    const bool asks = !react.empty() && react.back() == '?';
    const bool offerOnly = !ws.empty() && std::all_of(ws.begin(), ws.end(), offerWord);
    CompanionReply r;
    r.expectAnswer = true;
    switch (lead_) {
        case LeadKind::Riddle:
        case LeadKind::Question: return leadQuestion(utterance, u, lang);
        case LeadKind::Number: return leadNumber(utterance, u, lang);

        case LeadKind::Joke: {
            if (offerOnly) return leadPrompt(lang);
            // A joke's question, waiting for "не знаю!".
            const bool question = !ws.empty() && hasWord({ws.front()}, {"почему", "зачем", "что", "кто", "как", "где", "знаешь",
                                                                        "why", "what", "who", "how", "where", "when"});
            if (leadStep_ == LeadStep::Ask && question && ws.size() <= 12 && !hasStem(ws, {"потому", "чтобы", "because"}) &&
                j.find(" сказал") == std::string::npos) {
                leadStep_ = LeadStep::Reveal;
                question_ = line(Line::JokeWhy, lang);
                r.say = question_;
                return r;
            }
            return leadDone(lang, react.empty() || asks ? line(Line::Laugh, lang) : react);
        }

        case LeadKind::Story: {
            if (offerOnly && round_ == 0) return leadPrompt(lang);
            const bool over = hasWord({ws.empty() ? std::string() : ws.back()}, {"конец"}) || hasPhrase(j, {"the end", "вот и все", "конец сказки", "that's all"}) ||
                              (ws.size() <= 2 && hasWord(ws, {"все", "done"}));
            if (over || ++round_ >= 15) return leadDone(lang, line(Line::StoryThanks, lang));
            static const char* const ru[] = {"Ух ты!", "Вот это да!", "Ого!", "Как интересно!"};
            static const char* const en[] = {"Wow!", "Oh my!", "Ooh!", "How exciting!"};
            const size_t i = ack_++ % 4;
            question_ = line(Line::AndThen, lang);
            r.say = asks ? react : (react.empty() ? t(lang, ru[i], en[i]) : react) + " " + question_;
            r.answerWaitMs = 20000;
            return r;
        }

        case LeadKind::Song: {
            if (offerOnly && !heardSinging_) return leadPrompt(lang);
            const int named = songNamed(utterance, lang);
            std::string say = named >= 0 ? t(lang, "Я знаю эту песенку! Это ", "I know that song! It's ") +
                                               songs(lang)[static_cast<size_t>(named)].title + "! "
                                         : std::string();
            say += react.empty() || asks ? line(Line::SongThanks, lang) : react;
            return leadDone(lang, say);
        }

        case LeadKind::Move: {
            const std::string say = react.empty() || asks ? line(Line::Imagine, lang) : react;
            if (++round_ >= gameRounds(band_)) return leadDone(lang, say);
            question_ = line(Line::WhatNext, lang);
            r.say = say + " " + question_;
            return r;
        }
    }
    return std::nullopt;
}

}  // namespace toy::brain
