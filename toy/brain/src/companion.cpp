#include "toy/brain/companion.hpp"

#include <algorithm>

#include "toy/brain/nlu.hpp"

namespace toy::brain {

const char* toString(Activity a) {
    switch (a) {
        case Activity::None: return "none";
        case Activity::Joke: return "joke";
        case Activity::Play: return "play";
        case Activity::Riddle: return "riddle";
        case Activity::Number: return "number";
        case Activity::Animal: return "animal";
        case Activity::Stop: return "stop";
    }
    return "?";
}

bool parseActivity(const std::string& s, Activity& out) {
    static const std::pair<const char*, Activity> k[] = {
        {"none", Activity::None},     {"", Activity::None},         {"joke", Activity::Joke},
        {"play", Activity::Play},     {"riddle", Activity::Riddle}, {"number", Activity::Number},
        {"animal", Activity::Animal}, {"stop", Activity::Stop}};
    const std::string l = lower(s);
    for (const auto& [name, v] : k)
        if (l == name) {
            out = v;
            return true;
        }
    return false;
}

namespace {

std::string t(Lang lang, const std::string& ru, const std::string& en) { return lang == Lang::Ru ? ru : en; }

// A line that ends the game and waits for nothing.
CompanionReply said(std::string text) {
    CompanionReply r;
    r.say = std::move(text);
    return r;
}

// Any word starts with any of the stems (stems in any case, ё or е).
bool hasStem(const std::vector<std::string>& ws, std::initializer_list<const char*> stems) {
    for (const auto& w : ws)
        for (const char* s : stems) {
            const std::string k = matchKey(s);
            if (w.compare(0, k.size(), k) == 0) return true;
        }
    return false;
}

bool hasStem(const std::vector<std::string>& ws, const std::vector<const char*>& stems) {
    for (const auto& w : ws)
        for (const char* s : stems) {
            const std::string k = matchKey(s);
            if (w.compare(0, k.size(), k) == 0) return true;
        }
    return false;
}

// " a b c " so phrases can be found with spaces around them.
std::string joined(const std::vector<std::string>& ws) {
    std::string s = " ";
    for (const auto& w : ws) s += w + " ";
    return s;
}

bool hasPhrase(const std::string& j, std::initializer_list<const char*> phrases) {
    for (const char* p : phrases)
        if (j.find(std::string(" ") + matchKey(p) + " ") != std::string::npos) return true;
    return false;
}

bool wantsMore(const std::string& utterance, const Understanding* u) {
    if (u && u->intent == Intent::Yes) return true;
    if (u && u->intent == Intent::No) return false;
    const auto ws = words(utterance);
    if (hasStem(ws, {"ещё", "еще", "давай", "more", "again", "another"})) return true;
    return parseYesNo(utterance) == YesNo::Yes;
}

bool saysNo(const std::string& utterance, const Understanding* u) {
    if (u) return u->intent == Intent::No;
    return parseYesNo(utterance) == YesNo::No;
}

}  // namespace

Activity activityRequest(const std::string& utterance, bool choosing) {
    const auto ws = words(utterance);
    if (ws.empty()) return Activity::None;
    const std::string j = joined(ws);
    if (hasPhrase(j, {"хватит", "стоп", "надоело", "не хочу играть", "не буду играть", "stop", "enough",
                      "stop playing", "no more games"}))
        return Activity::Stop;
    if (hasStem(ws, {"шутк", "шуточ", "анекдот", "пошути", "рассмеши", "joke", "funny"})) return Activity::Joke;
    const bool gameWord = choosing || hasStem(ws, {"игра", "играть", "играем", "поигра", "угад", "загад", "отгад",
                                                   "play", "game", "guess", "think"});
    if (hasStem(ws, {"числ", "цифр", "number"}) && gameWord) return Activity::Number;
    if (hasStem(ws, {"животн", "звер", "зверюш", "animal"}) && gameWord && !hasStem(ws, {"загадк", "riddle"}))
        return Activity::Animal;
    if (hasStem(ws, {"загадк", "загадай", "загадывай", "riddle"})) return Activity::Riddle;
    if (choosing && hasStem(ws, {"загад", "отгад"})) return Activity::Riddle;
    if (hasStem(ws, {"игра", "играть", "играем", "поигра", "игру", "play", "game"})) return Activity::Play;
    return Activity::None;
}

bool givesUp(const std::string& utterance) {
    const std::string j = joined(words(utterance));
    return hasPhrase(j, {"не знаю", "сдаюсь", "сдаюся", "скажи ответ", "какой ответ", "скажи сам", "не могу угадать",
                         "i don't know", "i dont know", "don't know", "dont know", "i give up", "give up",
                         "tell me", "no idea"});
}

const std::vector<Riddle>& riddles(Lang lang) {
    // Russian folk riddles (traditional) and classic English ones.
    static const std::vector<Riddle> ru = {
        {"Зимой и летом одним цветом. Что это?", "ёлка", {"ёлк", "ёлоч", "ель", "ели", "елк"},
         "Она растёт в лесу, а на Новый год её наряжают."},
        {"Сидит дед, во сто шуб одет. Кто его раздевает, тот слёзы проливает. Что это?", "лук", {"лук", "лучок"},
         "Его кладут в суп, и от него иногда плачут."},
        {"Не лает, не кусает, а в дом не пускает. Что это?", "замок", {"замок", "замоч", "замк"},
         "Он висит на двери, и его открывают ключом."},
        {"Висит груша — нельзя скушать. Что это?", "лампочка", {"лампоч", "ламп"},
         "Она светит, когда темно."},
        {"Сто одёжек, и все без застёжек. Что это?", "капуста", {"капуст"}, "Это овощ, из него варят щи."},
        {"Без окон, без дверей полна горница людей. Что это?", "огурец", {"огур", "огуреч"},
         "Он зелёный и растёт на грядке."},
        {"Серенький, маленький, по полу бегает, кота боится. Кто это?", "мышка", {"мыш", "мышк"},
         "Она пищит и любит сыр."},
        {"Красная девица сидит в темнице, а коса на улице. Что это?", "морковка", {"морков", "морко"},
         "Её очень любят зайчики."},
        {"Мягкие лапки, а в лапках царапки. Кто это?", "кошка", {"кош", "кот", "кис"}, "Она говорит «мяу»."},
        {"Бежит, бежит — не выбежит, течёт, течёт — не вытечет. Что это?", "река", {"рек", "речк", "ручей", "ручь"},
         "В ней плавают рыбки."},
    };
    static const std::vector<Riddle> en = {
        {"What has keys but can't open locks?", "a piano", {"piano", "keyboard"}, "You can play music on it."},
        {"What has hands but can't clap?", "a clock", {"clock", "watch"}, "It tells you the time."},
        {"What gets wetter the more it dries?", "a towel", {"towel"}, "You use it after a bath."},
        {"What has a neck but no head?", "a bottle", {"bottle"}, "You can drink from it."},
        {"What can you catch but not throw?", "a cold", {"cold"}, "It makes you sneeze."},
        {"I'm tall when I'm young and short when I'm old. What am I?", "a candle", {"candle"},
         "It has a little flame."},
        {"What has teeth but can't bite?", "a comb", {"comb", "zip"}, "You use it on your hair."},
        {"What has one eye but can't see?", "a needle", {"needle"}, "It is used for sewing."},
        {"What goes up but never comes down?", "your age", {"age"}, "It gets bigger on your birthday."},
        {"What has legs but can't walk?", "a table", {"table", "chair"}, "You eat your dinner at it."},
    };
    return lang == Lang::Ru ? ru : en;
}

const std::vector<AnimalPuzzle>& animalPuzzles(Lang lang) {
    static const std::vector<AnimalPuzzle> ru = {
        {"лиса", {"лис"},
         {"Это животное живёт в лесу.", "У него пушистый рыжий хвост.", "В сказках это животное очень хитрое."}},
        {"заяц", {"зай", "заяц", "зайч"},
         {"Это животное живёт в лесу и быстро бегает.", "Зимой у него белая шубка.",
          "У него длинные уши, и оно любит морковку."}},
        {"слон", {"слон"},
         {"Это животное очень-очень большое.", "Оно живёт в Африке и в Индии.", "У него длинный хобот."}},
        {"корова", {"коров"},
         {"Это животное живёт на ферме.", "Оно большое и ест траву.", "Оно даёт молоко и говорит «му-у»."}},
        {"лягушка", {"лягуш", "жаб", "лягух"},
         {"Это животное живёт у пруда.", "Оно зелёное и хорошо прыгает.", "Оно говорит «ква-ква»."}},
        {"медведь", {"медвед", "мишк", "миша"},
         {"Это животное живёт в лесу.", "Оно большое и косолапое.", "Оно спит всю зиму и любит мёд."}},
    };
    static const std::vector<AnimalPuzzle> en = {
        {"a fox", {"fox"},
         {"This animal lives in the woods.", "It has a fluffy orange tail.", "In stories it is very sly."}},
        {"a rabbit", {"rabbit", "bunny", "hare"},
         {"This animal hops very fast.", "It has a fluffy little tail.", "It has long ears and loves carrots."}},
        {"an elephant", {"elephant"},
         {"This animal is very, very big.", "It lives in Africa and Asia.", "It has a long trunk."}},
        {"a cow", {"cow"},
         {"This animal lives on a farm.", "It is big and eats grass.", "It gives us milk and says moo."}},
        {"a frog", {"frog", "toad"},
         {"This animal lives near a pond.", "It is green and jumps very well.", "It says ribbit."}},
        {"a bear", {"bear", "teddy"},
         {"This animal lives in the forest.", "It is big and furry.", "It sleeps all winter and loves honey."}},
    };
    return lang == Lang::Ru ? ru : en;
}

const std::vector<const char*>& jokes(Lang lang) {
    static const std::vector<const char*> ru = {
        "Почему слон не играет в прятки? Потому что его везде видно!",
        "Почему рыбки не играют в футбол? Они боятся сетки!",
        "Что сказал ноль восьмёрке? Классный поясок!",
        "Почему жираф никогда не теряется? Он всё видит издалека!",
        "Почему улитка никуда не спешит? Она и так всегда дома!",
        "Зачем кенгуру рюкзак? У кенгуру уже есть карман!",
        "Почему облачко не грустит? После дождика всегда бывает радуга!",
    };
    static const std::vector<const char*> en = {
        "What do you call a sleeping dinosaur? A dino-snore!",
        "Why did the teddy bear say no to dessert? It was already stuffed!",
        "What do you call a bear with no teeth? A gummy bear!",
        "Why are fish so clever? They live in schools!",
        "What did zero say to eight? Nice belt!",
        "Why do cows wear bells? Because their horns don't work!",
        "Why did the cookie go to the doctor? It felt crummy!",
    };
    return lang == Lang::Ru ? ru : en;
}

uint32_t Companion::next(uint32_t n) {
    // xorshift32: small, seedable, the same on every platform.
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return n ? rng_ % n : 0;
}

size_t Companion::pick(size_t count, std::vector<size_t>& used) {
    if (used.size() >= count) used.clear();
    size_t i = next(static_cast<uint32_t>(count));
    while (std::find(used.begin(), used.end(), i) != used.end()) i = (i + 1) % count;
    used.push_back(i);
    return i;
}

std::string Companion::offer(Lang lang) {
    game_ = Game::Choosing;
    silences_ = 0;
    return t(lang, "Хочешь, расскажу шутку? Или поиграем: я знаю загадки, «угадай число» и «угадай животное».",
             "Want to hear a joke? Or let's play: I know riddles, guess the number and guess the animal.");
}

GameState Companion::state() const {
    GameState s;
    switch (game_) {
        case Game::Riddle: {
            const Riddle& r = riddles(lang_)[item_];
            s = {"riddle", r.question, r.answer};
            break;
        }
        case Game::Number:
            s = {"number", t(lang_, "Угадай число от одного до десяти.", "Guess my number from one to ten."),
                 std::to_string(target_)};
            break;
        case Game::Animal: {
            const AnimalPuzzle& a = animalPuzzles(lang_)[item_];
            std::string clues;
            for (int i = 0; i <= clue_ && i < static_cast<int>(a.clues.size()); ++i) clues += std::string(a.clues[i]) + " ";
            s = {"animal", clues + t(lang_, "Кто это?", "Who is it?"), a.answer};
            break;
        }
        case Game::AskMore: s = {"more", "", ""}; break;
        case Game::Choosing: s = {"choosing", "", ""}; break;
        default: break;
    }
    return s;
}

std::string Companion::reminder(Lang lang) const {
    switch (game_) {
        case Game::Riddle: return t(lang, "А загадка такая: ", "Back to the riddle: ") + riddles(lang_)[item_].question;
        case Game::Number: return t(lang, "А какое у меня число?", "So, what's my number?");
        case Game::Animal: return t(lang, "А кто же это, как думаешь?", "So, who do you think it is?");
        default: return "";
    }
}

CompanionReply Companion::startRiddle(Lang lang, const std::string& lead) {
    game_ = Game::Riddle;
    lastGame_ = Game::Riddle;
    lang_ = lang;
    item_ = pick(riddles(lang).size(), usedRiddles_);
    tries_ = 0;
    CompanionReply r;
    r.say = lead + t(lang, "Слушай загадку. ", "Here's a riddle. ") + riddles(lang)[item_].question;
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Caption;
    r.caption = t(lang, "Загадка", "Riddle");
    return r;
}

CompanionReply Companion::startNumber(Lang lang, const std::string& lead) {
    game_ = Game::Number;
    lastGame_ = Game::Number;
    lang_ = lang;
    target_ = 1 + static_cast<int>(next(10));
    tries_ = 0;
    CompanionReply r;
    // Present tense on purpose: Russian past tense would give the toy a gender.
    r.say = lead + t(lang, "У меня в голове число от одного до десяти. Угадай, какое!",
                     "I'm thinking of a number from one to ten. Guess which one!");
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Caption;
    r.caption = "1 - 10";
    return r;
}

CompanionReply Companion::startAnimal(Lang lang, const std::string& lead) {
    game_ = Game::Animal;
    lastGame_ = Game::Animal;
    lang_ = lang;
    item_ = pick(animalPuzzles(lang).size(), usedAnimals_);
    clue_ = 0;
    CompanionReply r;
    r.say = lead + t(lang, "Угадай, кто это. ", "Guess who it is. ") + animalPuzzles(lang)[item_].clues[0];
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Caption;
    r.caption = "?";
    return r;
}

CompanionReply Companion::start(Game g, Lang lang, const std::string& lead) {
    silences_ = 0;
    switch (g) {
        case Game::Number: return startNumber(lang, lead);
        case Game::Animal: return startAnimal(lang, lead);
        case Game::Joke: return joke(lang, nullptr);
        default: return startRiddle(lang, lead);
    }
}

CompanionReply Companion::askMore(Lang lang, const std::string& lead, Game again) {
    game_ = Game::AskMore;
    lastGame_ = again;
    CompanionReply r;
    r.say = lead + (again == Game::Joke ? t(lang, "Рассказать ещё?", "Want another one?")
                                        : t(lang, "Сыграем ещё?", "Shall we play again?"));
    r.expectAnswer = true;
    return r;
}

CompanionReply Companion::joke(Lang lang, const Understanding* u) {
    std::string text;
    // A fresh joke from the LLM (already cleaned by the safety filter), else one of ours.
    // A model's joke must be a whole one: a question with its answer, not a
    // question left hanging ("…Хочешь ещё?").
    if (u && u->activity == Activity::Joke && !u->reaction.empty() && u->reaction.back() != '?' &&
        u->reaction.find('?') != std::string::npos)
        text = u->reaction;
    else text = jokes(lang)[pick(jokes(lang).size(), usedJokes_)];
    CompanionReply r = askMore(lang, text + " ", Game::Joke);
    r.show = CompanionReply::Show::Celebrate;
    r.caption = t(lang, "Ха-ха!", "Ha-ha!");
    return r;
}

std::optional<CompanionReply> Companion::turn(const std::string& utterance, const Understanding* u, Lang lang,
                                              const std::string& childName) {
    silences_ = 0;
    const bool choosing = game_ == Game::Choosing || game_ == Game::AskMore;
    // With an LLM, it names the activity; without one, keywords do.
    Activity a = u ? u->activity : activityRequest(utterance, choosing);
    if (u && a == Activity::None && choosing) a = activityRequest(utterance, true);
    // A guess is not a request for the same game again ("пять" in the number
    // game, "это волк" when guessing animals): models sometimes repeat it.
    if ((a == Activity::Riddle && game_ == Game::Riddle) || (a == Activity::Number && game_ == Game::Number) ||
        (a == Activity::Animal && game_ == Game::Animal) || (a == Activity::Play && playing()))
        a = Activity::None;
    const std::string well = childName.empty() ? t(lang, "Молодец!", "Well done!")
                                               : t(lang, "Молодец, " + childName + "!", "Well done, " + childName + "!");

    switch (a) {
        case Activity::Stop:
            if (game_ == Game::None) return std::nullopt;
            game_ = Game::None;
            return said(t(lang, "Хорошо, поиграем в другой раз!", "Okay, let's play another time!"));
        case Activity::Joke: return joke(lang, u);
        case Activity::Riddle: return startRiddle(lang, "");
        case Activity::Number: return startNumber(lang, "");
        case Activity::Animal: return startAnimal(lang, "");
        case Activity::Play:
            if (game_ == Game::Riddle || game_ == Game::Number || game_ == Game::Animal) break;  // already playing
            {
                CompanionReply r;
                r.say = t(lang, "Давай! Я знаю загадки, «угадай число» и «угадай животное». Во что поиграем?",
                          "Yes, let's! I know riddles, guess the number and guess the animal. Which one?");
                r.expectAnswer = true;
                game_ = Game::Choosing;
                return r;
            }
        case Activity::None: break;
    }

    const auto ws = words(utterance);
    switch (game_) {
        case Game::None:
        case Game::Joke: return std::nullopt;

        case Game::Choosing:
            if (wantsMore(utterance, u)) {
                static const Game games[] = {Game::Riddle, Game::Number, Game::Animal};
                return start(games[next(3)], lang, "");
            }
            game_ = Game::None;
            if (saysNo(utterance, u))
                return said(t(lang, "Хорошо! Захочешь поиграть — скажи.", "Okay! Tell me when you want to play."));
            return std::nullopt;  // something else: free talk

        case Game::AskMore:
            if (wantsMore(utterance, u)) return start(lastGame_, lang, "");
            game_ = Game::None;
            if (saysNo(utterance, u))
                return said(t(lang, "Хорошо! Захочешь ещё — скажи.", "Okay! Just tell me if you want more."));
            return std::nullopt;

        case Game::Riddle: {
            const Riddle& rd = riddles(lang_)[item_];
            const bool right = (u && u->correct) ? *u->correct : hasStem(ws, rd.stems);
            if (right) {
                CompanionReply r = askMore(lang, t(lang, "Правильно! Это ", "Right! It's ") + rd.answer + "! " + well + " ",
                                           Game::Riddle);
                r.show = CompanionReply::Show::Celebrate;
                r.caption = rd.answer;
                return r;
            }
            // Talking about something else: let free talk answer, keep the riddle.
            if (u && !u->correct && !givesUp(utterance) && u->intent == Intent::Chat) return std::nullopt;
            if (givesUp(utterance) || ++tries_ >= 2)
                return askMore(lang, t(lang, "Это ", "It's ") + rd.answer + "! " +
                                         t(lang, "Хорошая загадка, правда? ", "A tricky one, wasn't it? "),
                               Game::Riddle);
            CompanionReply r;
            r.say = t(lang, "Не совсем. Подсказка: ", "Not quite. Here's a hint: ") + rd.hint +
                    t(lang, " Попробуй ещё!", " Try again!");
            r.expectAnswer = true;
            return r;
        }

        case Game::Number: {
            std::optional<int> n = parseAge(utterance);
            if (!n || *n < 1 || *n > 10) {
                if (givesUp(utterance)) {
                    CompanionReply r = askMore(lang, t(lang, "Это было число ", "It was ") + std::to_string(target_) + "! ",
                                               Game::Number);
                    r.show = CompanionReply::Show::Number;
                    r.number = target_;
                    return r;
                }
                if (u && u->intent == Intent::Chat) return std::nullopt;
                CompanionReply r;
                r.say = t(lang, "Назови число от одного до десяти!", "Say a number from one to ten!");
                r.expectAnswer = true;
                return r;
            }
            ++tries_;
            CompanionReply r;
            r.show = CompanionReply::Show::Number;
            r.number = *n;
            if (*n == target_) {
                r = askMore(lang, t(lang, "Да! Это ", "Yes! It's ") + std::to_string(target_) + "! " + well + " ",
                            Game::Number);
                r.show = CompanionReply::Show::Celebrate;
                r.caption = std::to_string(target_);
                return r;
            }
            if (tries_ >= 5) {
                r = askMore(lang, t(lang, "Это было число ", "It was ") + std::to_string(target_) + "! ", Game::Number);
                r.show = CompanionReply::Show::Number;
                r.number = target_;
                return r;
            }
            r.say = *n < target_ ? t(lang, "Больше!", "Higher!") : t(lang, "Меньше!", "Lower!");
            r.caption = *n < target_ ? t(lang, "больше", "higher") : t(lang, "меньше", "lower");
            r.expectAnswer = true;
            return r;
        }

        case Game::Animal: {
            const AnimalPuzzle& ap = animalPuzzles(lang_)[item_];
            const bool right = (u && u->correct) ? *u->correct : hasStem(ws, ap.stems);
            if (right) {
                CompanionReply r = askMore(lang, t(lang, "Да! Это ", "Yes! It's ") + ap.answer + "! " + well + " ",
                                           Game::Animal);
                r.show = CompanionReply::Show::Celebrate;
                r.caption = ap.answer;
                return r;
            }
            if (u && !u->correct && !givesUp(utterance) && u->intent == Intent::Chat) return std::nullopt;
            ++clue_;
            if (givesUp(utterance) || clue_ >= static_cast<int>(ap.clues.size()))
                return askMore(lang, t(lang, "Это ", "It's ") + ap.answer + "! ", Game::Animal);
            CompanionReply r;
            r.say = t(lang, "Нет. Вот ещё подсказка: ", "No. Here's another clue: ") + ap.clues[clue_] +
                    t(lang, " Кто это?", " Who is it?");
            r.expectAnswer = true;
            return r;
        }
    }
    return std::nullopt;
}

std::optional<CompanionReply> Companion::noAnswer(Lang lang) {
    if (game_ == Game::None || game_ == Game::Joke) return std::nullopt;
    if (++silences_ >= 2) {
        game_ = Game::None;
        silences_ = 0;
        return said(t(lang, "Ладно, поиграем потом. Сожми мне лапку, когда захочешь.",
                                "Okay, let's play later. Squeeze my paw whenever you like."));
    }
    CompanionReply r;
    r.expectAnswer = true;
    const GameState s = state();
    if (game_ == Game::AskMore) r.say = t(lang, "Ты тут? Ещё разок?", "Are you there? One more?");
    else if (game_ == Game::Choosing) r.say = t(lang, "Ты тут? Во что поиграем?", "Are you there? What shall we play?");
    else r.say = t(lang, "Ты тут? ", "Are you there? ") + s.question;
    return r;
}

}  // namespace toy::brain
