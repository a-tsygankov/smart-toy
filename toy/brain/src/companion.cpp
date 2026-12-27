#include "toy/brain/companion.hpp"

#include <algorithm>

#include "toy/brain/nlu.hpp"
#include "toy/brain/safety.hpp"
#include "companion_words.hpp"

namespace toy::brain {

using namespace games;

const char* toString(Activity a) {
    switch (a) {
        case Activity::None: return "none";
        case Activity::Joke: return "joke";
        case Activity::Play: return "play";
        case Activity::Riddle: return "riddle";
        case Activity::Number: return "number";
        case Activity::Animal: return "animal";
        case Activity::Stop: return "stop";
        case Activity::Eat: return "eat";
        case Activity::Silly: return "silly";
        case Activity::Rhyme: return "rhyme";
        case Activity::Babies: return "babies";
        case Activity::Opposites: return "opposites";
        case Activity::Diminutive: return "diminutive";
        case Activity::Plural: return "plural";
        case Activity::Colour: return "colour";
        case Activity::Story: return "story";
        case Activity::Pretend: return "pretend";
        case Activity::Choose: return "choose";
        case Activity::WhatIf: return "whatif";
        case Activity::Build: return "build";
        case Activity::Chain: return "chain";
        case Activity::Cities: return "cities";
        case Activity::Three: return "three";
        case Activity::Picnic: return "picnic";
        case Activity::Odd: return "odd";
        case Activity::Quiz: return "quiz";
        case Activity::Sounds: return "sounds";
        case Activity::Maths: return "maths";
        case Activity::Sing: return "sing";
        case Activity::GuessTune: return "guess_tune";
        case Activity::Twenty: return "twenty";
        case Activity::AskMe: return "askme";
        case Activity::Rule: return "rule";
        case Activity::Spell: return "spell";
        case Activity::ShowMe: return "showme";
        case Activity::Copy: return "copy";
        case Activity::Freeze: return "freeze";
        case Activity::Homework: return "homework";
    }
    return "?";
}

bool parseActivity(const std::string& s, Activity& out) {
    static const std::pair<const char*, Activity> k[] = {
        {"none", Activity::None},     {"", Activity::None},         {"joke", Activity::Joke},
        {"play", Activity::Play},     {"riddle", Activity::Riddle}, {"number", Activity::Number},
        {"animal", Activity::Animal}, {"stop", Activity::Stop},     {"eat", Activity::Eat},
        {"silly", Activity::Silly},   {"rhyme", Activity::Rhyme},   {"babies", Activity::Babies},
        {"opposites", Activity::Opposites}, {"diminutive", Activity::Diminutive}, {"plural", Activity::Plural},
        {"colour", Activity::Colour}, {"color", Activity::Colour},   {"story", Activity::Story},
        {"pretend", Activity::Pretend}, {"choose", Activity::Choose}, {"whatif", Activity::WhatIf},
        {"what_if", Activity::WhatIf}, {"build", Activity::Build},  {"chain", Activity::Chain},
        {"cities", Activity::Cities}, {"three", Activity::Three},   {"picnic", Activity::Picnic},
        {"odd", Activity::Odd},       {"quiz", Activity::Quiz},     {"sounds", Activity::Sounds},
        {"maths", Activity::Maths},   {"math", Activity::Maths},
        {"sing", Activity::Sing},     {"guess_tune", Activity::GuessTune},
        {"twenty", Activity::Twenty},
        {"askme", Activity::AskMe},   {"ask_me", Activity::AskMe}, {"rule", Activity::Rule},
        {"spell", Activity::Spell},   {"spelling", Activity::Spell}, {"showme", Activity::ShowMe},
        {"show_me", Activity::ShowMe}, {"copy", Activity::Copy},    {"freeze", Activity::Freeze},
        {"homework", Activity::Homework}};
    const std::string l = lower(s);
    for (const auto& [name, v] : k)
        if (l == name) {
            out = v;
            return true;
        }
    return false;
}


namespace {
// "Больше не играем": said about playing itself, so plain also in a longer line.
bool endsPlaying(const std::string& j) {
    return hasPhrase(j, {"больше не играем", "не играем больше", "хватит играть", "больше не хочу играть", "не хочу больше играть",
                         "закончим игру", "заканчиваем игру", "конец игры", "игра окончена", "stop playing", "no more games",
                         "no more playing", "done playing", "game over"});
}

// "Я капитан, а ты мой помощник", "you're the shopkeeper and I'm buying".
bool givesRoles(const std::string& utterance) {
    const auto ws = words(utterance);
    return hasWord(ws, {"я", "i", "i'm", "i'll"}) && hasWord(ws, {"ты", "you", "you're", "you'll"});
}

// "А сколько будет семь на восемь?" Read by the homework rules (homework.hpp).
std::optional<Exercise> askedSum(const std::string& utterance) {
    if (!asksResult(utterance)) return std::nullopt;
    const auto h = hearExercise(utterance);
    return h.exercise && h.exercise->possible() ? h.exercise : std::nullopt;
}

bool asksSum(const std::string& utterance) {
    if (askedSum(utterance)) return true;
    const auto ws = words(utterance);
    return hasPhrase(joined(ws), {"сколько будет", "how much is", "what is", "what's"}) &&
           hasWord(ws, {"плюс", "минус", "умножить", "разделить", "прибавить", "отнять", "plus", "minus", "times", "divided"});
}
}  // namespace

Activity activityRequest(const std::string& utterance, bool choosing) {
    const auto ws = words(utterance);
    if (ws.empty()) return Activity::None;
    const std::string j = joined(ws);
    if (hasPhrase(j, {"хватит", "стоп", "надоело", "не хочу играть", "не буду играть", "stop", "enough"}) ||
        endsPlaying(j))
        return Activity::Stop;
    if (hasStem(ws, {"шутк", "шуточ", "анекдот", "пошути", "рассмеши", "joke", "funny"})) return Activity::Joke;
    switch (songRequest(utterance, Lang::Ru).ask) {
        case SongAsk::None: break;
        case SongAsk::GuessTune: return Activity::GuessTune;
        default: return Activity::Sing;
    }
    const bool gameWord = choosing || hasStem(ws, {"игра", "играть", "играем", "поигра", "угад", "загад", "отгад",
                                                   "play", "game", "guess", "think"});
    // Twenty questions both ways, the secret rule and spelling: before the
    // animal game ("я загадаю животное" is the child thinking of one).
    if (hasPhrase(j, {"двадцать вопросов", "20 вопросов", "twenty questions", "20 questions"}) ||
        hasPhrase(j, {"я загадаю", "я загадал", "я загадала", "угадай кого я", "угадай что я", "i'll think of",
                      "i will think of", "guess what i'm thinking", "guess my animal"}))
        return Activity::Twenty;
    if (hasPhrase(j, {"я буду спрашивать", "я буду задавать", "я буду угадывать", "ты загадывай", "спроси и угадай",
                      "let me ask", "i'll ask", "i will ask", "let me guess", "ask and guess", "you think of"}))
        return Activity::AskMe;
    if (hasPhrase(j, {"тайное правило", "секретное правило", "угадай правило", "secret rule", "hidden rule",
                      "guess the rule"}) ||
        ((gameWord || choosing) && hasStem(ws, {"правил"})))
        return Activity::Rule;
    if (hasPhrase(j, {"как пишется", "как пишутся"}) || hasStem(ws, {"правописан", "орфограф", "spelling", "spell"}))
        return Activity::Spell;
    // Movement games (phase 5).
    if (hasPhrase(j, {"покажи носик", "где носик", "части тела", "show me your nose", "body parts"}))
        return Activity::ShowMe;
    if (hasPhrase(j, {"повторяй за мной", "делай как я", "copy me", "simon says", "follow me"})) return Activity::Copy;
    if (hasStem(ws, {"замри", "freeze"}) || hasPhrase(j, {"морская фигура", "musical statues"})) return Activity::Freeze;
    // Baby animals before "guess the animal": "поиграем в детёнышей животных".
    if (hasStem(ws, {"детеныш", "детёныш", "малыш"}) && (gameWord || hasStem(ws, {"чей", "чьи", "животн"})))
        return Activity::Babies;
    if (hasPhrase(j, {"baby animals", "animal babies"})) return Activity::Babies;
    if (hasStem(ws, {"числ", "цифр", "number"}) && gameWord) return Activity::Number;
    if (hasStem(ws, {"животн", "звер", "зверюш", "animal"}) && gameWord && !hasStem(ws, {"загадк", "riddle"}))
        return Activity::Animal;
    if (hasStem(ws, {"загадк", "загадай", "загадывай", "riddle"}) || hasPhrase(j, {"буду отгадывать"})) return Activity::Riddle;
    if (choosing && hasStem(ws, {"загад", "отгад"})) return Activity::Riddle;
    // Stories, pretend play and open questions (phase 2).
    if (hasStem(ws, {"сочин", "придума", "make", "invent"}) && hasStem(ws, {"сказк", "истори", "story", "stories"}))
        return Activity::Build;
    if (hasStem(ws, {"сказк", "story", "stories"})) return Activity::Story;
    if (hasStem(ws, {"понарошк", "pretend"}) ||
        hasPhrase(j, {"в доктора", "в больницу", "в магазин", "в космос", "play doctor", "play doctors", "play shop",
                      "play shops", "to space"}))
        return Activity::Pretend;
    if (hasPhrase(j, {"would you rather"}) || ((gameWord || choosing) && hasPhrase(j, {"что лучше", "что выберешь"})))
        return Activity::Choose;
    if (hasStem(ws, {"фантазир", "пофантазир", "imagine"}) ||
        ((gameWord || choosing) && hasPhrase(j, {"что было бы", "what if"})))
        return Activity::WhatIf;
    if (asksHomeworkHelp(utterance) && !otherSubject(utterance)) return Activity::Homework;
    // Odd one out, quiz, sounds and maths (phase 4).
    if (hasStem(ws, {"лишн"}) || hasPhrase(j, {"odd one out"})) return Activity::Odd;
    if (hasStem(ws, {"викторин", "quiz"})) return Activity::Quiz;
    if (hasPhrase(j, {"слово на звук", "слова на звук", "на какой звук", "words on a sound", "sound game"}))
        return Activity::Sounds;
    if (hasStem(ws, {"посчита", "считать", "считалк", "математ", "примеры", "maths", "math", "sums", "arithmetic"}))
        return Activity::Maths;
    // Chains, lists and categories (phase 3).
    if (hasStem(ws, {"цепочк"}) || hasPhrase(j, {"word chain", "animal chain", "chain game"})) return Activity::Chain;
    if (hasPhrase(j, {"в города", "play cities", "cities game", "game of cities"}) ||
        ((gameWord || choosing) && hasStem(ws, {"города", "cities"})))
        return Activity::Cities;
    if (hasPhrase(j, {"назови три", "назови трех", "name three"})) return Activity::Three;
    if (hasStem(ws, {"picnic", "пикник"}) || hasPhrase(j, {"беру в поход", "беру с собой в поход"}) ||
        ((gameWord || choosing) && hasPhrase(j, {"в поход"})))
        return Activity::Picnic;
    // Word games: names that are clear alone, or with a game word.
    if (hasStem(ws, {"съедоб", "несъедоб", "edible"}) || (gameWord && hasStem(ws, {"eat", "еда", "едят"})))
        return Activity::Eat;
    if (hasStem(ws, {"небывал", "небылиц"}) || hasPhrase(j, {"бывает не бывает", "true or silly", "silly or true"}) ||
        (gameWord && hasStem(ws, {"бывает", "silly"})))
        return Activity::Silly;
    if (hasStem(ws, {"доскажи", "словечк", "рифм", "стишок", "стишк", "rhyme", "rhyming"})) return Activity::Rhyme;
    if (hasStem(ws, {"наоборот", "противополож", "opposite"})) return Activity::Opposites;
    if (hasStem(ws, {"ласково"})) return Activity::Diminutive;
    if (hasPhrase(j, {"один много", "one and many", "one many"}) || hasStem(ws, {"plural"})) return Activity::Plural;
    if (gameWord && hasStem(ws, {"цвет", "colour", "color"})) return Activity::Colour;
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
    // Russian folk riddles (traditional) and classic English ones, then
    // "who says…" riddles for the youngest and harder ones for school age.
    // Add new ones at the end: marks refer to the position.
    static const std::vector<Riddle> ru = {
        {"Зимой и летом одним цветом. Что это?", "ёлка", {"ёлк", "ёлоч", "ель", "ели", "елк"},
         "Она растёт в лесу, а на Новый год её наряжают.", 4},
        {"Сидит дед, во сто шуб одет. Кто его раздевает, тот слёзы проливает. Что это?", "лук", {"лук", "лучок"},
         "Его кладут в суп, и от него иногда плачут.", 5},
        {"Не лает, не кусает, а в дом не пускает. Что это?", "замок", {"замок", "замоч", "замк"},
         "Он висит на двери, и его открывают ключом.", 5},
        {"Висит груша — нельзя скушать. Что это?", "лампочка", {"лампоч", "ламп"},
         "Она светит, когда темно.", 4},
        {"Сто одёжек, и все без застёжек. Что это?", "капуста", {"капуст"}, "Это овощ, из него варят щи.", 5},
        {"Без окон, без дверей полна горница людей. Что это?", "огурец", {"огур", "огуреч"},
         "Он зелёный и растёт на грядке.", 5},
        {"Серенький, маленький, по полу бегает, кота боится. Кто это?", "мышка", {"мыш", "мышк"},
         "Она пищит и любит сыр.", 3},
        {"Красная девица сидит в темнице, а коса на улице. Что это?", "морковка", {"морков", "морко"},
         "Её очень любят зайчики.", 4},
        {"Мягкие лапки, а в лапках царапки. Кто это?", "кошка", {"кош", "кот", "кис"}, "Она говорит «мяу».", 3},
        {"Бежит, бежит — не выбежит, течёт, течёт — не вытечет. Что это?", "река", {"рек", "речк", "ручей", "ручь"},
         "В ней плавают рыбки.", 5},
        {"Кто говорит «мяу»?", "кошка", {"кош", "кот", "кис"}, "Она мягкая и пушистая.", 2, 4},
        {"Кто говорит «гав-гав»?", "собачка", {"соба", "пёс", "пес", "щен"}, "Она виляет хвостиком.", 2, 4},
        {"Кто говорит «му-у»?", "корова", {"коров"}, "Она даёт молоко.", 2, 4},
        {"Кто говорит «кря-кря»?", "уточка", {"утк", "уточ", "утя"}, "Она плавает в пруду.", 2, 4},
        {"Что можно увидеть с закрытыми глазами?", "сон", {"сон", "сны", "снов"},
         "Это бывает ночью, когда ты спишь.", 7},
        {"Чем больше из неё берёшь, тем больше она становится. Что это?", "яма", {"ям"},
         "Её копают лопатой.", 7},
        {"Что принадлежит тебе, а другие пользуются этим чаще, чем ты?", "имя", {"имя", "имени"},
         "Так тебя зовут.", 8},
    };
    static const std::vector<Riddle> en = {
        {"What has keys but can't open locks?", "a piano", {"piano", "keyboard"}, "You can play music on it.", 6},
        {"What has hands but can't clap?", "a clock", {"clock", "watch"}, "It tells you the time.", 5},
        {"What gets wetter the more it dries?", "a towel", {"towel"}, "You use it after a bath.", 6},
        {"What has a neck but no head?", "a bottle", {"bottle"}, "You can drink from it.", 6},
        {"What can you catch but not throw?", "a cold", {"cold"}, "It makes you sneeze.", 7},
        {"I'm tall when I'm young and short when I'm old. What am I?", "a candle", {"candle"},
         "It has a little flame.", 7},
        {"What has teeth but can't bite?", "a comb", {"comb", "zip"}, "You use it on your hair.", 6},
        {"What has one eye but can't see?", "a needle", {"needle"}, "It is used for sewing.", 7},
        {"What goes up but never comes down?", "your age", {"age"}, "It gets bigger on your birthday.", 7},
        {"What has legs but can't walk?", "a table", {"table", "chair"}, "You eat your dinner at it.", 4},
        {"Who says meow?", "a cat", {"cat", "kitt", "puss"}, "It is soft and fluffy.", 2, 4},
        {"Who says woof?", "a dog", {"dog", "pupp", "doggy"}, "It wags its tail.", 2, 4},
        {"Who says moo?", "a cow", {"cow"}, "It gives us milk.", 2, 4},
        {"Who says quack?", "a duck", {"duck"}, "It swims in the pond.", 2, 4},
        {"What is yellow and shines in the sky in the daytime?", "the sun", {"sun"}, "It makes the day warm.", 3, 6},
        {"What has to be broken before you can use it?", "an egg", {"egg"}, "A chicken lays it.", 7},
        {"The more you take, the more you leave behind. What are they?", "footsteps", {"footstep", "step"},
         "You make them when you walk.", 8},
        {"What can travel around the world while staying in a corner?", "a stamp", {"stamp"},
         "You stick it on a letter.", 9},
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

const std::vector<Joke>& jokes(Lang lang) {
    // Add new ones at the end: marks refer to the position.
    static const std::vector<Joke> ru = {
        {"Почему слон не играет в прятки? Потому что его везде видно!", 4},
        {"Почему рыбки не играют в футбол? Они боятся сетки!", 6},
        {"Что сказал ноль восьмёрке? Классный поясок!", 6},
        {"Почему жираф никогда не теряется? Он всё видит издалека!", 4},
        {"Почему улитка никуда не спешит? Она и так всегда дома!", 5},
        {"Зачем кенгуру рюкзак? У кенгуру уже есть карман!", 5},
        {"Почему облачко не грустит? После дождика всегда бывает радуга!", 4},
        {"Кошка сказала «кря-кря»! Ой, нет! «Кря-кря» говорит уточка!", 2, 4},
        {"Корова сказала «гав»! Нет-нет, корова говорит «му-у»!", 2, 4},
        {"Я надену шапку на ножку! Ой, шапку надевают на голову!", 2, 4},
        {"Какой месяц самый короткий? Май, в нём всего три буквы!", 7},
        {"Почему учебник математики грустный? У него столько задач!", 8},
    };
    static const std::vector<Joke> en = {
        {"What do you call a sleeping dinosaur? A dino-snore!", 6},
        {"Why did the teddy bear say no to dessert? It was already stuffed!", 7},
        {"What do you call a bear with no teeth? A gummy bear!", 6},
        {"Why are fish so clever? They live in schools!", 6},
        {"What did zero say to eight? Nice belt!", 6},
        {"Why do cows wear bells? Because their horns don't work!", 7},
        {"Why did the cookie go to the doctor? It felt crummy!", 8},
        {"The cat says quack! No, no, the duck says quack!", 2, 4},
        {"The cow says woof! No, the cow says moo!", 2, 4},
        {"I'll put my hat on my foot! Oops, hats go on heads!", 2, 4},
        {"What sound does a train make when it sneezes? Ah-choo-choo!", 4},
        {"Why do bees hum? They forgot the words!", 5},
        {"Why was the math book sad? It had too many problems!", 8},
    };
    return lang == Lang::Ru ? ru : en;
}

bool fits(AgeBand band, int minAge, int maxAge) {
    const BandRules& r = rules(band);
    return minAge <= r.maxAge && maxAge >= r.minAge;
}

std::string Companion::line(Line l, Lang lang, const Slots& slots) const {
    if (wording_) return wording_->say(l, lang, slots);
    Wording plain;
    return plain.say(l, lang, slots);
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

size_t Companion::pickItem(const char* kind, Lang lang, size_t count, const std::vector<std::pair<int, int>>& ages,
                           std::vector<size_t>& used) {
    // Fitting and not marked; else not marked; else anything.
    std::vector<size_t> ok, unmarked;
    for (size_t i = 0; i < count; ++i) {
        if (blocked_.count(itemId(kind, lang, i))) continue;
        unmarked.push_back(i);
        if (fits(band_, ages[i].first, ages[i].second)) ok.push_back(i);
    }
    if (ok.empty()) ok = unmarked;
    if (ok.empty()) return pick(count, used);
    std::vector<size_t> fresh;
    for (size_t i : ok)
        if (std::find(used.begin(), used.end(), i) == used.end()) fresh.push_back(i);
    if (fresh.empty()) {
        used.clear();
        fresh = ok;
    }
    if (level_ > 0) {
        // "Посложнее": first the ones that were too hard to offer before.
        std::vector<size_t> hard;
        for (size_t i : fresh)
            if (!fits(childBand_, ages[i].first, ages[i].second)) hard.push_back(i);
        if (!hard.empty()) fresh = hard;
    }
    const size_t i = fresh[next(static_cast<uint32_t>(fresh.size()))];
    used.push_back(i);
    return i;
}

std::vector<Companion::Choice> Companion::choices(Lang lang) const {
    std::vector<Choice> v{{Game::Riddle}};
    for (const auto& g : wordGames())
        if (fits(band_, g.minAge, g.maxAge) && (!wordItems(g, lang).empty() || g.engine == WordEngine::Maths))
            v.push_back({Game::Word, &g});
    v.push_back({Game::Number});
    v.push_back({Game::Animal});
    if (band_ != AgeBand::Two) v.push_back({Game::Tune});  // songs.hpp
    return v;
}

std::string Companion::choiceName(const Choice& c, Lang lang) const {
    switch (c.game) {
        case Game::Word: return t(lang, c.word->nameRu, c.word->nameEn);
        case Game::Number: return t(lang, "«угадай число»", "guess the number");
        case Game::Animal: return t(lang, "«угадай животное»", "guess the animal");
        case Game::Tune: return t(lang, "«угадай мелодию»", "guess the tune");
        default: return t(lang, "загадки", "riddles");
    }
}

// Riddles and n-1 other games that suit the band, picked at random; they
// become offered_, so a plain "да" starts one of them.
std::string Companion::listChoices(Lang lang, size_t n, const Choice* without) {
    std::vector<Choice> rest = choices(lang);
    if (without && rest.size() > 1)
        rest.erase(std::remove_if(rest.begin(), rest.end(),
                                  [&](const Choice& c) { return c.game == without->game && c.word == without->word; }),
                   rest.end());
    offered_.assign(1, rest.front());
    rest.erase(rest.begin());
    // Hard sums are waiting: sums are one of the games named. Only named.
    if (n > 2 && dueSum())
        for (auto it = rest.begin(); it != rest.end(); ++it)
            if (it->word && it->word->engine == WordEngine::Maths) {
                offered_.push_back(*it);
                rest.erase(it);
                break;
            }
    while (offered_.size() < n && !rest.empty()) {
        const size_t i = next(static_cast<uint32_t>(rest.size()));
        offered_.push_back(rest[i]);
        rest.erase(rest.begin() + static_cast<long>(i));
    }
    std::string s;
    for (size_t i = 0; i < offered_.size(); ++i) {
        if (i) s += i + 1 == offered_.size() ? t(lang, " и ", " and ") : ", ";
        s += choiceName(offered_[i], lang);
    }
    return s;
}

std::string Companion::offer(Lang lang) {
    game_ = Game::Choosing;
    silences_ = 0;
    // The youngest get a short, simple offer: riddles or one other game.
    if (band_ == AgeBand::Two || band_ == AgeBand::ThreeFour) {
        std::string names = listChoices(lang, 2);
        const size_t cut = names.find(t(lang, " и ", " and "));
        if (cut != std::string::npos)
            names = names.substr(0, cut) + t(lang, " или в ", " or ") + names.substr(cut + (lang == Lang::Ru ? 4 : 5));
        return line(Line::OfferYoung, lang, {{"games", names}});
    }
    return line(Line::Offer, lang, {{"games", listChoices(lang, 3)}});
}

std::string Companion::offerSong(Lang lang, SongAsk song) {
    game_ = Game::Choosing;
    silences_ = 0;
    lastSong_ = {};
    lastSong_.ask = song;
    offered_.assign(1, {Game::Song});
    return line(song == SongAsk::Lullaby ? Line::OfferLullaby : Line::OfferBirthday, lang);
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
            s = {"number",
                 t(lang_, "Угадай число от одного до " + upTo(lang_, numberMax()) + ".",
                   "Guess my number from one to " + upTo(lang_, numberMax()) + "."),
                 std::to_string(target_)};
            break;
        case Game::Animal: {
            const AnimalPuzzle& a = animalPuzzles(lang_)[item_];
            std::string clues;
            for (int i = firstClue_; i <= clue_ && i < static_cast<int>(a.clues.size()); ++i)
                clues += std::string(a.clues[i]) + " ";
            s = {"animal", clues + t(lang_, "Кто это?", "Who is it?"), a.answer};
            break;
        }
        case Game::Word: {
            if (word_->engine == WordEngine::Homework) {  // the answer is never sent to a model
                s = {word_->id, question_, ""};
                break;
            }
            if (word_->engine == WordEngine::Maths) {
                s = {word_->id, question_, std::to_string(target_)};
                break;
            }
            const WordItem& it = wordItems(*word_, lang_)[item_];
            const std::string answer =
                word_->engine == WordEngine::Chain
                    ? t(lang_, std::string(word_->id) == std::string("cities") ? "город" : "животное",
                        std::string(word_->id) == std::string("cities") ? "a city" : "an animal") +
                          t(lang_, " на букву «" + letter_ + "», которого ещё не называли",
                            " starting with \"" + letter_ + "\", not said yet")
                : word_->engine == WordEngine::Three  ? t(lang_, "три слова: ", "three words: ") + it.answer
                : word_->engine == WordEngine::Picnic ? std::string()
                : talkGame() || word_->engine == WordEngine::Guesser || word_->engine == WordEngine::Move ||
                          word_->engine == WordEngine::Freeze
                      ? std::string()
                                       : word_->engine == WordEngine::YesNo ? (it.yes ? "yes" : "no")
                                                                            : std::string(it.answer);
            s = {word_->id, wordQuestion(lang_), answer};
            if (word_->engine == WordEngine::Story && step_ >= kOwnRoles) {
                s.question.clear();
                s.note = "the child chose who is who (see recent): the reaction speaks as the toy's role, moves the play on "
                         "with one small idea and may end with a short question";
            }
            break;
        }
        case Game::Song: {
            const Song& sg = songs(lang_)[song_];
            const std::vector<Note> line = songLine(sg, line_);
            std::vector<Note> gap;
            for (const Note& n : line)
                if (n.gap) gap.push_back(n);
            s = {"song", sg.title + std::string(": ") + lyrics(line, true), echo_ ? lyrics(line) : lyrics(gap)};
            break;
        }
        case Game::Tune: {
            const Song& sg = songs(lang_)[song_];
            s = {"tune", t(lang_, "Угадай, что за песенка.", "Guess which song this is."), sg.title};
            break;
        }
        case Game::Lead: {
            static const char* const kinds[] = {"child_riddle", "child_number", "child_question", "child_joke",
                                                "child_story",  "child_song",   "child_moves"};
            s.kind = kinds[static_cast<size_t>(lead_)];
            s.question = question_;
            if (lead_ == LeadKind::Riddle || lead_ == LeadKind::Question) {
                const std::string about = lead_ == LeadKind::Question && leadWord_
                                              ? std::string(" of the game ") + leadWord_->nameEn
                                              : std::string();
                s.note = leadStep_ == LeadStep::Ask
                             ? "the child asks the toy a " +
                                   std::string(lead_ == LeadKind::Riddle ? "riddle" : "question") + about +
                                   " now: the reaction is the toy's guess"
                         : leadStep_ == LeadStep::Check
                             ? "the child asked: \"" + leadText_ + "\"; the toy already guessed: " + leadGuesses_ +
                                   "; if that was wrong and the child did not tell the answer, the reaction is another guess"
                             : "the child asked: \"" + leadText_ +
                                   "\"; the toy gave up and the child tells the answer now: the reaction is about that answer";
            } else if (lead_ == LeadKind::Number) {
                s.note = "the toy guesses the child's secret number itself: the reaction is empty";
            } else {
                s.note = lead_ == LeadKind::Joke    ? "the child tells the toy a joke: the reaction laughs at it"
                         : lead_ == LeadKind::Story ? "the child tells the toy a story, part by part"
                         : lead_ == LeadKind::Song  ? "the child sings to the toy: praise it, never judge it"
                                                    : "the child tells the toy what to do; it cannot move, so it "
                                                      "pretends in words";
            }
            break;
        }
        case Game::AskMore: s = {"more", "", ""}; break;
        case Game::Choosing: s = {"choosing", "", ""}; break;
        default: break;
    }
    if (playing()) s.rules = ownRules_;
    return s;
}

std::string Companion::reminder(Lang lang) const {
    switch (game_) {
        case Game::Riddle: return t(lang, "А загадка такая: ", "Back to the riddle: ") + riddles(lang_)[item_].question;
        case Game::Number: return t(lang, "А какое у меня число?", "So, what's my number?");
        case Game::Animal: return t(lang, "А кто же это, как думаешь?", "So, who do you think it is?");
        case Game::Word:
            if (homeworking()) return question_;
            return t(lang, "А теперь вернёмся к игре. ", "Back to our game. ") + wordQuestion(lang_);
        case Game::Song: return t(lang, "Поём дальше!", "Let's keep singing!");
        case Game::Lead: return question_;
        case Game::Tune: return t(lang, "А что за песенка, как думаешь?", "So, which song do you think it is?");
        default: return "";
    }
}

CompanionReply Companion::startRiddle(Lang lang, const std::string& lead) {
    game_ = Game::Riddle;
    lastGame_ = Game::Riddle;
    lang_ = lang;
    std::vector<std::pair<int, int>> ages;
    for (const auto& rd : riddles(lang)) ages.emplace_back(rd.minAge, rd.maxAge);
    item_ = pickItem("riddle", lang, riddles(lang).size(), ages, usedRiddles_);
    source_ = itemId("riddle", lang, item_);
    tries_ = 0;
    CompanionReply r;
    r.say = lead + t(lang, "Слушай загадку. ", "Here's a riddle. ") + riddles(lang)[item_].question;
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Caption;
    r.caption = t(lang, "Загадка", "Riddle");
    return r;
}

// The clues of a riddle, each clearer than the one before. The second one
// depends on the age: the youngest choose between two answers, five to eight
// get the first letter, older children only the number of letters.
std::string Companion::riddleClue(size_t n) const {
    const auto& all = riddles(lang_);
    const Riddle& rd = all[item_];
    if (n == 0) return rd.hint;
    const std::string bare = bareAnswer(rd.answer);
    if (band_ == AgeBand::Two || band_ == AgeBand::ThreeFour) {
        // Another answer of the same age, the same one each time it is said.
        for (size_t i = 1; i < all.size(); ++i) {
            const Riddle& o = all[(item_ + i) % all.size()];
            if (std::string(o.answer) == rd.answer || !fits(band_, o.minAge, o.maxAge)) continue;
            const bool first = item_ % 2 == 0;
            const std::string a = first ? rd.answer : o.answer, b = first ? o.answer : rd.answer;
            return t(lang_, "Это " + a + " или " + b + "?", "Is it " + a + " or " + b + "?");
        }
    }
    if (band_ == AgeBand::NinePlus) {
        const size_t letters = toU32(bare).size();
        return t(lang_, "В этом слове " + std::to_string(letters) + " " + ruLetters(letters) + ".",
                 "The word has " + std::to_string(letters) + " letters.");
    }
    return t(lang_, "Первая буква — «" + capitalised(firstLetter(bare)) + "».",
             "It starts with " + capitalised(firstLetter(bare)) + ".");
}

// A riddle listens to the guess: it says the child's word back with something
// kind, then helps with a clearer clue, and tells the answer only when the
// clues are used up or the child asks for it. tries_ counts the clues given.
std::optional<CompanionReply> Companion::riddleTurn(const std::string& utterance, const Understanding* u, Lang lang,
                                                    const Well& well) {
    constexpr int kClues = 2;
    const Riddle& rd = riddles(lang_)[item_];
    const auto ws = words(utterance);
    const bool young = band_ == AgeBand::Two;
    const std::string guess = guessToSay(utterance, u && u->correct);
    // A plain right word counts even when the model misjudged it ("котик" for
    // "кошка"); in a longer sentence the model's word is taken.
    const bool right = u && u->correct ? *u->correct || (!guess.empty() && hasStem(words(guess), rd.stems))
                                       : hasStem(ws, rd.stems);
    if (right) {
        const bool other = !guess.empty() && matchKey(guess) != matchKey(bareAnswer(rd.answer));
        std::string say = other ? guess + "? " : "";
        say += line(Line::Right, lang) + t(lang, " Это ", " It's ");
        say += std::string(rd.answer) + "! ";
        if (!young)
            say += tries_ == 0 ? t(lang, "С первого раза! ", "On the first try! ")
                               : t(lang, "Подумали и отгадали! ", "You kept thinking and got it! ");
        CompanionReply r = askMore(lang, say + well() + " ", Game::Riddle);
        r.show = CompanionReply::Show::Celebrate;
        r.caption = rd.answer;
        return r;
    }

    const bool hint = asksHint(ws), stuck = givesUp(utterance);
    // Talking about something else: let free talk answer, keep the riddle.
    if (u && !u->correct && !stuck && !hint && u->intent == Intent::Chat) return std::nullopt;

    // What the child said comes first: the model's own words about the guess,
    // unless they give the answer away; else the guess said back with praise.
    std::string lead;
    if (hint) {
        lead = t(lang, "Конечно, помогу! ", "Sure, I'll help! ");
    } else if (stuck) {
        lead = t(lang, "Ничего страшного! ", "That's all right! ");
    } else if (u && u->correct && !u->reaction.empty() && u->reaction.back() != '?' &&
               !hasStem(words(u->reaction), rd.stems)) {
        lead = u->reaction + " ";
    } else if (!guess.empty()) {
        static const char* const kRu[] = {"Хорошая догадка!", "Интересная мысль!", "Здорово придумано!"};
        static const char* const kEn[] = {"Good guess!", "What a nice idea!", "Good thinking!"};
        const size_t i = ack_++ % 3;
        lead = guess + "? " + (young ? t(lang, "Почти!", "Almost!") : t(lang, kRu[i], kEn[i])) + " " +
               (young ? "" : t(lang, "Но тут другой ответ. ", "But it's something else. "));
    } else {
        lead = t(lang, "Давай подумаем вместе! ", "Let's think together! ");
    }

    if (hint || (!wantsAnswer(utterance) && tries_ < kClues)) {
        const int clue = std::min(tries_, kClues - 1);
        tries_ = std::min(tries_ + 1, kClues);
        CompanionReply r;
        r.say = lead + t(lang, "Подсказка: ", "Here's a hint: ") + riddleClue(static_cast<size_t>(clue));
        r.expectAnswer = true;
        return r;
    }
    if (stuck) lead.clear();
    return askMore(lang, lead + t(lang, "Это ", "It's ") + rd.answer + "! " +
                             (young ? "" : t(lang, "Загадка хитрая, а думать с тобой весело! ",
                                             "That was a tricky one, and thinking with you is fun! ")),
                   Game::Riddle);
}

CompanionReply Companion::startNumber(Lang lang, const std::string& lead) {
    game_ = Game::Number;
    lastGame_ = Game::Number;
    lang_ = lang;
    target_ = 1 + static_cast<int>(next(static_cast<uint32_t>(numberMax())));
    tries_ = 0;
    source_ = "game.number";
    CompanionReply r;
    // Present tense on purpose: Russian past tense would give the toy a gender.
    r.say = lead + t(lang, "У меня в голове число от одного до " + upTo(lang, numberMax()) + ". Угадай, какое!",
                     "I'm thinking of a number from one to " + upTo(lang, numberMax()) + ". Guess which one!");
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Caption;
    r.caption = "1 - " + std::to_string(numberMax());
    return r;
}

CompanionReply Companion::startAnimal(Lang lang, const std::string& lead) {
    game_ = Game::Animal;
    lastGame_ = Game::Animal;
    lang_ = lang;
    std::vector<std::pair<int, int>> ages(animalPuzzles(lang).size(), {2, 99});
    item_ = pickItem("animal", lang, ages.size(), ages, usedAnimals_);
    source_ = itemId("animal", lang, item_);
    // Clues go from hardest to easiest; younger children get only the easiest.
    const int n = static_cast<int>(animalPuzzles(lang)[item_].clues.size());
    firstClue_ = std::max(0, n - rules(band_).animalClues);
    clue_ = firstClue_;
    CompanionReply r;
    r.say = lead + t(lang, "Угадай, кто это. ", "Guess who it is. ") + animalPuzzles(lang)[item_].clues[clue_];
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
        case Game::Song: return startSong(lastSong_, lang, lead);
        case Game::Tune: return startTune(lang, lead);
        default: return startRiddle(lang, lead);
    }
}

CompanionReply Companion::start(const Choice& c, Lang lang, const std::string& lead) {
    if (c.game == Game::Word && c.word) {
        silences_ = 0;
        return startWord(*c.word, lang, lead);
    }
    return start(c.game, lang, lead);
}

bool Companion::talkGame() const {
    return word_ && (word_->engine == WordEngine::Story || word_->engine == WordEngine::Open ||
                     word_->engine == WordEngine::Builder);
}

std::string Companion::wordQuestion(Lang lang) const {
    if (word_->engine == WordEngine::Maths || word_->engine == WordEngine::Homework) return question_;
    const WordItem& it = wordItems(*word_, lang)[item_];
    switch (word_->engine) {
        case WordEngine::Story:
            if (step_ >= kOwnRoles) return t(lang, "Что мы делаем дальше?", "What do we do next?");
            return step_ < static_cast<int>(it.steps.size()) ? std::string(it.steps[step_]) : std::string(it.prompt);
        case WordEngine::Builder: return t(lang, "А что было дальше?", "What happened next?");
        case WordEngine::Open: return step_ == 0 ? std::string(it.prompt) : t(lang, "А почему?", "Why?");
        case WordEngine::Chain:
            return t(lang, std::string("Тебе на «") + letter_ + "».", "Your letter is \"" + letter_ + "\".");
        case WordEngine::Picnic: return t(lang, "Твоя очередь!", "Your turn!");
        case WordEngine::Maths:
        case WordEngine::Homework: return question_;
        case WordEngine::Guesser: return question_;
        case WordEngine::Hider: return t(lang, "Задавай вопрос!", "Ask me a question!");
        case WordEngine::Rule: return t(lang, "А что возьмёшь ты?", "What would you take?");
        default: break;
    }
    std::string q = it.prompt;
    if (word_->engine == WordEngine::YesNo) q += std::string(" ") + t(lang, word_->askRu, word_->askEn);
    return q;
}

CompanionReply Companion::startWord(const WordGame& g, Lang lang, const std::string& lead) {
    if (g.engine == WordEngine::Homework) return startHomework(lang, lead);
    // A game with no items in this language («назови ласково» in English).
    if (wordItems(g, lang).empty() && g.engine != WordEngine::Maths) {
        const WordGame* other = findWordGame(Activity::Opposites);
        return startWord(*other, lang,
                         lead + t(lang, "Эта игра есть только по-английски. Давай лучше скажем наоборот! ",
                                  "That game is only in Russian. Let's do opposites instead! "));
    }
    game_ = Game::Word;
    lastGame_ = Game::Word;
    word_ = lastWord_ = &g;
    lang_ = lang;
    round_ = 0;
    sumsAsked_.clear();
    danceSong_ = false;
    std::string intro = t(lang, g.introRu, g.introEn);
    if (std::string(g.id) == "copy" && band_ != AgeBand::Two && band_ != AgeBand::ThreeFour)
        intro += t(lang, " Но только если я скажу «пожалуйста»!", " But only if I say please!");
    return nextWordItem(lang, lead + intro + " ");
}

CompanionReply Companion::nextWordItem(Lang lang, const std::string& lead) {
    if (word_->engine == WordEngine::Maths) {
        makeSum(lang_);
        tries_ = 0;
        source_ = "game.maths";
        CompanionReply r;
        r.expectAnswer = true;
        r.say = lead + (again_ ? t(lang, "Этот пример мы уже встречали. ", "We've seen this one before. ") : "") + question_;
        r.show = CompanionReply::Show::Caption;
        r.caption = sumCaption_;
        return r;
    }
    const auto& items = wordItems(*word_, lang_);
    if (usedWords_.size() < wordGames().size()) usedWords_.resize(wordGames().size());
    const size_t gi = static_cast<size_t>(word_ - wordGames().data());
    std::vector<std::pair<int, int>> ages;
    for (const auto& it : items) ages.emplace_back(it.minAge, it.maxAge);
    item_ = pickItem(word_->id, lang_, items.size(), ages, usedWords_[gi]);
    source_ = itemId(word_->id, lang_, item_);
    tries_ = 0;
    step_ = 0;
    if (word_->engine == WordEngine::Move) return moveItem(lang, lead);
    if (word_->engine == WordEngine::Freeze) return freezeItem(lang, lead);
    if (word_->engine == WordEngine::Guesser) {
        alive_.clear();
        for (size_t i = 0; i < items.size(); ++i)
            if (!blocked_.count(itemId(word_->id, lang_, i))) alive_.push_back(i);
        asked_ = 0;
        source_ = std::string("game.") + word_->id;
        return guesserNext(lang, lead);
    }
    CompanionReply r;
    r.expectAnswer = true;
    if (word_->engine == WordEngine::Rule) {
        r.say = lead + items[item_].prompt + " " + wordQuestion(lang_);
        r.show = CompanionReply::Show::Caption;
        r.caption = "?";
        return r;
    }
    if (word_->engine == WordEngine::Chain) {
        said_.clear();
        const std::string w = items[item_].prompt;
        said_.insert(matchKey(w));
        letter_ = chainLetter(w);
        r.say = lead + capitalised(w) + ". " + wordQuestion(lang_);
        r.show = CompanionReply::Show::Caption;
        r.caption = letter_ + "…";
        return r;
    }
    if (word_->engine == WordEngine::Picnic) {
        list_.assign(1, items[item_].prompt);
        r.say = lead + t(lang, "Я беру в поход ", "I'm taking ") + list_.front() + ". " +
                t(lang, "Повтори и добавь своё!", "Say it and add one more thing!");
        return r;
    }
    if (word_->engine == WordEngine::Three) said_.clear();
    if (word_->engine == WordEngine::Story || word_->engine == WordEngine::Builder) {
        r.say = lead + items[item_].prompt + " " + wordQuestion(lang_);
        return r;  // the face, not a caption: it is telling a story
    }
    r.say = lead + wordQuestion(lang_);
    if (word_->engine == WordEngine::Open) return r;
    if (word_->engine == WordEngine::Colour) {
        r.show = CompanionReply::Show::Colour;
        if (const Colour* c = findColour(items[item_].stems.front())) r.rgb = c->rgb;
    } else {
        r.show = CompanionReply::Show::Caption;
        r.caption = word_->engine == WordEngine::YesNo  ? t(lang, "да или нет?", "yes or no?")
                    : word_->engine == WordEngine::Spell ? std::string(items[item_].spec)
                    : word_->engine == WordEngine::Hider ? std::string("0 / 20")
                                                         : std::string("?");
    }
    return r;
}

std::optional<CompanionReply> Companion::playWord(const std::string& utterance, const Understanding* u, Lang lang,
                                                  const Well& well) {
    if (talkGame()) return playTalk(utterance, u, lang, well);
    if (word_->engine == WordEngine::Chain) return playChain(utterance, u, lang, well);
    if (word_->engine == WordEngine::Three) return playThree(utterance, u, lang, well);
    if (word_->engine == WordEngine::Picnic) return playPicnic(utterance, u, lang, well);
    if (word_->engine == WordEngine::Letter) return playLetter(utterance, u, lang, well);
    if (word_->engine == WordEngine::Maths) return playMaths(utterance, u, lang, well);
    if (word_->engine == WordEngine::Guesser) return playGuesser(utterance, u, lang, well);
    if (word_->engine == WordEngine::Hider) return playHider(utterance, u, lang, well);
    if (word_->engine == WordEngine::Rule) return playRule(utterance, u, lang, well);
    if (word_->engine == WordEngine::Spell) return playSpell(utterance, u, lang, well);
    if (word_->engine == WordEngine::Move || word_->engine == WordEngine::Freeze) return playMove(u, lang, well);
    const WordGame& g = *word_;
    const WordItem& it = wordItems(g, lang_)[item_];
    const auto ws = words(utterance);
    const bool young = band_ == AgeBand::Two || band_ == AgeBand::ThreeFour;
    const size_t fitting = [&] {
        size_t n = 0;
        for (const auto& i : wordItems(g, lang_)) n += fits(band_, i.minAge, i.maxAge) ? 1 : 0;
        return std::max<size_t>(n, 1);
    }();

    // After an item: the next one, or the end of this go and "ещё?".
    auto advance = [&](const std::string& lead) {
        ++round_;
        if (round_ >= static_cast<int>(std::min<size_t>(gameRounds(band_), fitting))) {
            CompanionReply r =
                askMore(lang, lead + " " + line(Line::FunGame, lang) + " " + well() + " ", Game::Word);
            r.show = CompanionReply::Show::Celebrate;
            r.caption = t(lang, "Ура!", "Yay!");
            return r;
        }
        return nextWordItem(lang, lead + " ");
    };

    if (givesUp(utterance)) {
        if (g.engine == WordEngine::YesNo) return advance(it.answer);
        return advance(t(lang, "Это «", "It's \"") + it.answer + t(lang, "».", "\"."));
    }

    if (g.engine == WordEngine::YesNo) {
        std::optional<bool> said;
        if (hasAny(ws, g.noWords)) said = false;
        else if (hasAny(ws, g.yesWords)) said = true;
        else if (u && (u->intent == Intent::Yes || u->intent == Intent::No)) said = u->intent == Intent::Yes;
        else if (const YesNo yn = parseYesNo(utterance); yn != YesNo::Unclear) said = yn == YesNo::Yes;
        else if (u && u->correct) said = *u->correct == it.yes;
        if (!said) {
            if (u && u->intent == Intent::Chat) return std::nullopt;  // free talk; the game waits
            if (++tries_ >= 2) return advance(it.answer);
            CompanionReply r;
            r.say = t(lang, "Скажи «да» или «нет»! ", "Just say yes or no! ") + wordQuestion(lang_);
            r.expectAnswer = true;
            return r;
        }
        if (*said == it.yes) return advance(line(Line::Right, lang) + " " + it.answer);
        // Never "wrong" to the young: just the answer, kindly.
        return advance((young ? t(lang, "Хм! ", "Hmm! ") : t(lang, "А вот и нет! ", "Not quite! ")) + it.answer);
    }

    bool right = false;
    if (g.engine == WordEngine::Colour) {
        const Colour* c = parseColour(utterance);
        right = c && it.stems.front() == std::string(c->id);
    } else if (!it.stems.empty()) {
        right = hasStem(ws, it.stems);
    } else {  // a number ("8"): compare the child's number
        const std::optional<int> n = parseAge(utterance);
        right = n && std::to_string(*n) == it.answer;
    }
    if (!right && u && u->correct && *u->correct) right = true;
    if (right) return advance(t(lang, "Да, «", "Yes, \"") + it.answer + t(lang, "»! ", "\"! ") +
                              line(Line::ThatsRight, lang));
    if (u && !u->correct && u->intent == Intent::Chat) return std::nullopt;
    // The young get the word at once; older children one hint first.
    if (young || tries_ >= 1) {
        const std::string said = g.engine == WordEngine::Colour
                                     ? t(lang, "Это ", "It's ") + std::string(it.answer) + "!"
                                     : t(lang, "Там слово «", "The word is \"") + it.answer + t(lang, "».", "\".");
        return advance((young ? line(Line::GoodTry, lang) + " " : std::string()) + said);
    }
    ++tries_;
    CompanionReply r;
    if (it.stems.empty() && g.engine == WordEngine::Transform)
        r.say = t(lang, "Не совсем. Подумай ещё! ", "Not quite. Have another think! ") + wordQuestion(lang_);
    else
        r.say = t(lang, "Почти! Подсказка: начинается на «", "Almost! It starts with \"") + firstLetter(it.answer) +
                t(lang, "». ", "\". ") + wordQuestion(lang_);
    r.expectAnswer = true;
    r.show = word_->engine == WordEngine::Colour ? CompanionReply::Show::Colour : CompanionReply::Show::Caption;
    if (r.show == CompanionReply::Show::Colour) {
        if (const Colour* c = findColour(it.stems.front())) r.rgb = c->rgb;
    } else {
        r.caption = firstLetter(it.answer) + "…";
    }
    return r;
}

std::optional<CompanionReply> Companion::playTalk(const std::string& utterance, const Understanding* u, Lang lang,
                                                  const Well& well) {
    const WordItem& it = wordItems(*word_, lang_)[item_];
    const bool gaveUp = givesUp(utterance);
    // "Я капитан, а ты мой помощник": the toy plays that part, not a story of its own.
    if (word_->engine == WordEngine::Story && step_ >= kOwnRoles) {
        CompanionReply r;
        r.expectAnswer = true;
        r.say = u && !u->reaction.empty() ? u->reaction
                                          : t(lang, "Здорово придумано! ", "Great idea! ") + wordQuestion(lang_);
        if (++step_ >= kOwnRoles + 12) game_ = Game::None;  // by now it is talk
        return r;
    }
    // The model's words about what the child said, if it has some (no
    // question: the toy asks its own next question).
    const std::string react =
        (u && !u->reaction.empty() && u->reaction.back() != '?' && !gaveUp) ? u->reaction : std::string();
    auto ack = [&] {
        static const char* const ru[] = {"Интересно!", "Вот это да!", "Здорово придумано!", "Хорошая мысль!", "Ух ты!"};
        static const char* const en[] = {"Interesting!", "Wow!", "Great idea!", "Good thinking!", "Ooh!"};
        const size_t i = ack_++ % 5;
        return t(lang, ru[i], en[i]);
    };
    const std::string heard = gaveUp ? t(lang, "Ничего!", "That's okay!") : (react.empty() ? ack() : react);
    const int steps = static_cast<int>(it.steps.size());
    CompanionReply r;
    r.expectAnswer = true;

    switch (word_->engine) {
        case WordEngine::Story:
            if (++step_ < steps) {
                r.say = heard + " " + wordQuestion(lang_);
                return r;
            }
            r = askMore(lang, heard + " " + it.answer + " ", Game::Word);
            r.show = CompanionReply::Show::Celebrate;
            r.caption = t(lang, "Конец", "The end");
            return r;

        case WordEngine::Open: {
            // From seven: "А почему?" once, unless the child already said why.
            const bool older = band_ == AgeBand::SevenEight || band_ == AgeBand::NinePlus;
            if (older && step_ == 0 && !gaveUp && !hasStem(words(utterance), {"потому", "because", "since"})) {
                step_ = 1;
                r.say = heard + " " + wordQuestion(lang_);
                return r;
            }
            ++round_;
            const std::string said = heard + " " + it.answer;
            if (round_ >= std::min(gameRounds(band_), 3)) {
                r = askMore(lang, said + " " + well() + " ", Game::Word);
                r.show = CompanionReply::Show::Celebrate;
                return r;
            }
            return nextWordItem(lang, said + " ");
        }

        default: {  // Builder: the child's sentence, then the toy's, then "дальше?"
            const int turns = std::min(steps, band_ == AgeBand::FiveSix ? 3 : 4);
            const std::string toy = react.empty() ? ack() + " " + it.steps[std::min(step_, steps - 1)] : react;
            if (++step_ < turns) {
                r.say = toy + " " + wordQuestion(lang_);
                return r;
            }
            r = askMore(lang, toy + " " + it.answer + " " + t(lang, "Какая сказка получилась! ", "What a story! "),
                        Game::Word);
            r.show = CompanionReply::Show::Celebrate;
            r.caption = t(lang, "Конец", "The end");
            return r;
        }
    }
}

std::string Companion::chainWord(const std::string& letter) {
    const auto& items = wordItems(*word_, lang_);
    std::vector<size_t> fresh;
    for (size_t i = 0; i < items.size(); ++i) {
        const std::string k = matchKey(items[i].prompt);
        if (firstKeyLetter(k) == letter && !said_.count(k) && !blocked_.count(itemId(word_->id, lang_, i)))
            fresh.push_back(i);
    }
    if (fresh.empty()) return "";
    return items[fresh[next(static_cast<uint32_t>(fresh.size()))]].prompt;
}

std::optional<CompanionReply> Companion::playChain(const std::string& utterance, const Understanding* u, Lang lang,
                                                   const Well& well) {
    const auto& items = wordItems(*word_, lang_);
    const auto ws = words(utterance);
    CompanionReply r;
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Caption;
    r.caption = letter_ + "…";
    auto end = [&](const std::string& lead) {
        CompanionReply e = askMore(lang, lead + " " + well() + " ", Game::Word);
        e.show = CompanionReply::Show::Celebrate;
        return e;
    };
    if (givesUp(utterance)) {
        const std::string w = chainWord(letter_);
        return end(w.empty() ? t(lang, "Ничего! На эту букву и правда трудно.", "That's okay! That letter is tricky.")
                             : t(lang, "Можно было сказать «" + w + "». Здорово поиграли!",
                                 "You could say \"" + w + "\". That was fun!"));
    }
    // The child's word: a known one said anywhere (the longest, for "нижний
    // новгород"), else the first word that is not a filler.
    const std::string j = joined(ws);
    std::string word;
    bool known = false;
    for (const auto& it : items) {
        std::string k;
        for (const auto& w : words(it.prompt)) k += (k.empty() ? "" : " ") + w;
        if (j.find(" " + k + " ") != std::string::npos && k.size() > word.size()) {
            word = k;
            known = true;
        }
    }
    if (!known)
        for (const auto& w : ws)
            if (!filler(w)) {
                word = w;
                break;
            }
    if (word.empty()) {
        if (u && u->intent == Intent::Chat) return std::nullopt;
        r.say = t(lang, "Назови слово на букву «" + letter_ + "»!", "Say a word starting with \"" + letter_ + "\"!");
        return r;
    }
    const bool modelSaysNo = u && u->correct && !*u->correct;
    if (firstKeyLetter(word) != letter_ && !(u && u->correct && *u->correct)) {
        if (u && u->intent == Intent::Chat) return std::nullopt;
        if (++tries_ >= 2) return playChain("не знаю", nullptr, lang, well);
        r.say = t(lang, "Нужно на букву «" + letter_ + "»! Попробуй ещё.",
                  "It has to start with \"" + letter_ + "\"! Try again.");
        return r;
    }
    if (said_.count(matchKey(word))) {
        r.say = t(lang, "Такое уже было! Давай другое на «" + letter_ + "».",
                  "We've had that one! Another one with \"" + letter_ + "\"?");
        return r;
    }
    // Offline an unknown word is taken on trust; a model can say it is not
    // an animal or a city.
    if (!known && modelSaysNo) {
        r.say = t(lang, "Хм, такого я не знаю. Давай другое на «" + letter_ + "».",
                  "Hmm, I don't know that one. Another one with \"" + letter_ + "\"?");
        return r;
    }
    said_.insert(matchKey(word));
    tries_ = 0;
    ++round_;
    const std::string mine = chainWord(chainLetter(word));
    if (mine.empty())
        return end(t(lang, "Ой, я больше не знаю слов на «" + chainLetter(word) + "»! Сдаюсь, твоя победа!",
                     "Oh, I don't know any more with \"" + chainLetter(word) + "\"! I give up, you win!"));
    if (round_ >= gameRounds(band_))
        return end(t(lang, "Отлично! Ух, какая длинная цепочка получилась!", "Great! What a long chain we made!"));
    said_.insert(matchKey(mine));
    letter_ = chainLetter(mine);
    r.say = t(lang, "Отлично! ", "Great! ") + capitalised(mine) + ". " + wordQuestion(lang_);
    r.caption = letter_ + "…";
    return r;
}

std::optional<CompanionReply> Companion::playThree(const std::string& utterance, const Understanding* u, Lang lang,
                                                   const Well& well) {
    const WordItem& it = wordItems(*word_, lang_)[item_];
    const auto ws = words(utterance);
    const std::string j = joined(ws);
    for (const char* w : it.steps) {
        const auto parts = words(w);
        const bool found = parts.size() > 1 ? j.find(" " + matchKey(w) + " ") != std::string::npos
                                            : hasStem(ws, {stemOf(w).c_str()});
        if (found) said_.insert(stemOf(w));
    }
    // Three words of the category the child did not say, for the toy's turn.
    auto mine = [&] {
        std::vector<std::string> v;
        for (size_t k = 0; k < it.steps.size() && v.size() < 3; ++k) {
            const size_t i = (k * 7 + item_ + static_cast<size_t>(round_)) % it.steps.size();
            if (!said_.count(stemOf(it.steps[i])) &&
                std::find(v.begin(), v.end(), std::string(it.steps[i])) == v.end())
                v.push_back(it.steps[i]);
        }
        return listing(lang, v);
    };
    auto advance = [&](const std::string& lead) {
        ++round_;
        if (round_ >= std::min(gameRounds(band_), 4)) {
            CompanionReply e = askMore(lang, lead + " " + well() + " ", Game::Word);
            e.show = CompanionReply::Show::Celebrate;
            return e;
        }
        return nextWordItem(lang, lead + " ");
    };
    if (givesUp(utterance)) return advance(t(lang, "Например: ", "For example: ") + mine() + ".");
    const bool modelYes = u && u->correct && *u->correct;
    if (said_.size() >= 3 || modelYes)
        return advance(t(lang, "Здорово! А я назову: ", "Great! And mine are: ") + mine() + ".");
    if (said_.empty() && u && u->intent == Intent::Chat) return std::nullopt;
    if (++tries_ < 2) {
        CompanionReply r;
        r.expectAnswer = true;
        r.say = said_.empty() ? t(lang, "Хм, не то. ", "Hmm, not quite. ") + it.prompt
                              : t(lang, "Есть! Назови ещё!", "Yes! Name some more!");
        return r;
    }
    return advance((said_.empty() ? t(lang, "Ничего! Например: ", "That's okay! For example: ")
                                  : t(lang, "Хорошо! А я ещё знаю: ", "Good! I also know: ")) +
                   mine() + ".");
}

std::string Companion::picnicList(Lang lang) const {
    return listing(lang, list_);
}

std::optional<CompanionReply> Companion::playPicnic(const std::string& utterance, const Understanding* u, Lang lang,
                                                    const Well& well) {
    // A word aside is not a thing to pack.
    if (u && u->intent == Intent::Chat && !u->reaction.empty()) return std::nullopt;
    const auto& items = wordItems(*word_, lang_);
    const auto ws = words(utterance);
    const int most = band_ == AgeBand::Two || band_ == AgeBand::ThreeFour ? 3
                     : band_ == AgeBand::FiveSix                          ? 4
                     : band_ == AgeBand::SevenEight                       ? 6
                                                                          : 8;
    auto lastWordStem = [](const std::string& thing) {
        const auto p = words(thing);
        return p.empty() ? std::string() : stemOf(p.back());
    };
    CompanionReply r;
    r.expectAnswer = true;
    if (givesUp(utterance)) {
        CompanionReply e = askMore(lang, t(lang, "Ничего! Мы взяли: ", "That's okay! We packed: ") + picnicList(lang) +
                                             ". " + t(lang, "Хороший получился поход! ", "What a picnic! "),
                                   Game::Word);
        return e;
    }
    // What was left out, and the new thing: the last word that is not a
    // filler and not something already packed.
    std::vector<std::string> missing;
    for (const auto& thing : list_)
        if (!hasStem(ws, {lastWordStem(thing).c_str()})) missing.push_back(thing);
    std::string added;
    for (auto w = ws.rbegin(); w != ws.rend(); ++w) {
        if (filler(*w)) continue;
        bool packed = false;
        for (const auto& thing : list_)
            if (w->compare(0, lastWordStem(thing).size(), lastWordStem(thing)) == 0) packed = true;
        if (!packed) {
            added = *w;
            break;
        }
    }
    if (added.empty()) {
        if (++tries_ >= 2) {
            return askMore(lang, t(lang, "Мы взяли: ", "We packed: ") + picnicList(lang) + ". " +
                                     t(lang, "Хороший получился поход! ", "What a picnic! "),
                           Game::Word);
        }
        r.say = t(lang, "А что ты добавишь? Скажи, что ещё возьмём!", "What will you add? Tell me one more thing!");
        return r;
    }
    tries_ = 0;
    list_.push_back(added);
    const std::string lead = missing.empty()
                                 ? t(lang, "Всё правильно! ", "All right! ")
                                 : t(lang, "Почти! Ещё было: ", "Nearly! We also had: ") + listing(lang, missing) + ". ";
    if (static_cast<int>(list_.size()) >= most) {
        CompanionReply e = askMore(lang, lead + t(lang, "Какой большой поход у нас собрался! ", "What a big picnic! ") +
                                             well() + " ",
                                   Game::Word);
        e.show = CompanionReply::Show::Celebrate;
        return e;
    }
    // The toy's turn: everything so far and one more thing.
    std::vector<size_t> fresh;
    for (size_t i = 0; i < items.size(); ++i) {
        bool packed = false;
        for (const auto& thing : list_)
            if (lastWordStem(thing) == lastWordStem(items[i].prompt)) packed = true;
        if (!packed && !blocked_.count(itemId(word_->id, lang_, i))) fresh.push_back(i);
    }
    if (!fresh.empty()) list_.push_back(items[fresh[next(static_cast<uint32_t>(fresh.size()))]].prompt);
    r.say = lead + t(lang, "Я беру в поход ", "I'm taking ") + picnicList(lang) + ". " + wordQuestion(lang_);
    return r;
}

std::optional<CompanionReply> Companion::playLetter(const std::string& utterance, const Understanding* u, Lang lang,
                                                    const Well& well) {
    const WordItem& it = wordItems(*word_, lang_)[item_];
    const std::string letter = it.answer;
    // An example for the toy's turn: an animal on that letter.
    auto example = [&] {
        if (const WordGame* chain = findWordGame(Activity::Chain))
            for (const auto& w : wordItems(*chain, lang_))
                if (firstKeyLetter(w.prompt) == letter && matchKey(utterance).find(matchKey(w.prompt)) == std::string::npos)
                    return std::string(w.prompt);
        return std::string();
    };
    auto advance = [&](const std::string& lead) {
        ++round_;
        if (round_ >= std::min(gameRounds(band_), 6)) {
            CompanionReply e = askMore(lang, lead + " " + well() + " ", Game::Word);
            e.show = CompanionReply::Show::Celebrate;
            return e;
        }
        return nextWordItem(lang, lead + " ");
    };
    const std::string ex = example();
    const std::string mine =
        ex.empty() ? std::string() : t(lang, " А я знаю: «" + ex + "».", " I know one: \"" + ex + "\".");
    if (givesUp(utterance)) return advance(t(lang, "Ничего!", "That's okay!") + mine);
    // A real word on the sound: not just the letter said aloud ("эм").
    bool right = false;
    for (const auto& w : words(utterance))
        if (!filler(w) && toU32(w).size() >= 2 && firstKeyLetter(w) == letter && w != "эм" && w != "эс" && w != "ка")
            right = true;
    if (!right && u && u->correct && *u->correct) right = true;
    if (right) return advance(t(lang, "Да, правильно!", "Yes, that's right!") + mine);
    if (u && u->intent == Intent::Chat) return std::nullopt;
    if (++tries_ < 2) {
        CompanionReply r;
        r.expectAnswer = true;
        r.say = t(lang, "Хм, а оно начинается на «" + letter + "»? Попробуй ещё!",
                  "Hmm, does it start with \"" + letter + "\"? Try again!");
        r.show = CompanionReply::Show::Caption;
        r.caption = letter;
        return r;
    }
    return advance(line(Line::GoodTry, lang) + mine);
}

void Companion::makeSum(Lang lang) {
    auto n = [&](int lo, int hi) { return lo + static_cast<int>(next(static_cast<uint32_t>(hi - lo + 1))); };
    int x = 0, y = 0;
    hinted_ = again_ = false;
    sum_ = {};
    // Every other sum may be one that was hard before, so there is always
    // something new and the go never becomes a row of failures.
    if (round_ % 2 == 1)
        if (const auto back = dueSum()) {
            sum_ = *back;
            again_ = true;
            sumsAsked_.insert(sum_.key());
            askSum(lang);
            return;
        }
    const bool young = band_ == AgeBand::Two || band_ == AgeBand::ThreeFour;
    if (band_ == AgeBand::FiveSix && next(2) == 0) {
        // Which number is missing: 2, 3, _, 5.
        const int s = n(1, 6), gap = n(1, 2);
        target_ = s + gap;
        std::string seq;
        for (int i = 0; i < 4; ++i) seq += (i ? ", " : "") + (i == gap ? std::string("…") : std::to_string(s + i));
        question_ = t(lang, "Какое число пропало: " + seq + "?", "Which number is missing: " + seq + "?");
        sumCaption_ = seq;
        return;
    }
    int kind = 0;  // 0 plus, 1 minus, 2 times
    if (young) { x = n(1, 3); y = n(1, 2); }
    else if (band_ == AgeBand::FiveSix) { x = n(1, 5); y = n(1, 5); }
    else if (band_ == AgeBand::SevenEight && practising() && practice_->readyForMore() && !tables_ && next(2) == 0) {
        // Sums up to 24 go well: bigger ones and the first times tables.
        kind = static_cast<int>(next(3));
        static const int kFirstTables[] = {2, 3, 5, 10};
        if (kind == 2) { x = kFirstTables[next(4)]; y = n(2, 9); }
        else { x = n(10, 60); y = n(5, 39); if (kind == 1 && y > x) std::swap(x, y); }
    } else if (band_ == AgeBand::SevenEight && tables_) {
        static const int kTables[] = {2, 3, 4, 5, 10};  // asked for by name
        kind = 2;
        x = kTables[next(5)];
        y = n(2, 9);
    } else if (band_ == AgeBand::SevenEight) {
        kind = static_cast<int>(next(2));
        x = n(5, 15); y = n(1, 9);
        if (kind == 1 && y > x) std::swap(x, y);
    } else {
        kind = tables_ ? 2 : static_cast<int>(next(3));
        if (kind == 2) { x = n(2, 9); y = n(2, 9); }
        else { x = n(10, 60); y = n(5, 39); if (kind == 1 && y > x) std::swap(x, y); }
    }
    sum_ = {"+-x"[kind], x, y};
    askSum(lang);
}

void Companion::askSum(Lang lang) {
    const int x = sum_.a, y = sum_.b, kind = sum_.op == '+' ? 0 : sum_.op == '-' ? 1 : sum_.op == 'x' ? 2 : 3;
    target_ = sum_.answer();
    const char* ru[] = {" плюс ", " минус ", " умножить на ", " разделить на "};
    const char* en[] = {" plus ", " minus ", " times ", " divided by "};
    const char* sg[] = {" + ", " - ", " x ", " : "};
    question_ = t(lang, "Сколько будет " + std::to_string(x) + ru[kind] + std::to_string(y) + "?",
                  "What is " + std::to_string(x) + en[kind] + std::to_string(y) + "?");
    sumCaption_ = std::to_string(x) + sg[kind] + std::to_string(y) + " = ?";
}

bool Companion::practising() const {
    return practice_ && practice_->on && !today_.empty() && (childBand_ == AgeBand::SevenEight || childBand_ == AgeBand::NinePlus);
}

std::optional<Sum> Companion::dueSum() const {
    if (!practising() || level_ < 0) return std::nullopt;  // "полегче" means no hard ones now
    const bool all = band_ == AgeBand::NinePlus || practice_->readyForMore();
    return practice_->due(today_, [&](const Sum& s) {
        return !sumsAsked_.count(s.key()) && (all || (s.op != 'x' && s.op != ':' && s.a + s.b <= 24));
    });
}

void Companion::noteSum(SumOutcome o) {
    if (!practising() || !sum_.op) return;
    practice_->record(sum_, o, today_);
    practiceChanged_ = true;
}

// The next step towards the answer, never the answer itself.
std::string Companion::sumHint(Lang lang) const {
    auto s = [](int v) { return std::to_string(v); };
    const int x = sum_.a, y = sum_.b;
    if (sum_.op == ':') return Exercise{':', {x, 1}, {y, 1}}.idea(lang) + " ";
    if (sum_.op == 'x' && y > 1)
        return s(x) + t(lang, " умножить на ", " times ") + s(y - 1) + t(lang, " будет ", " is ") + s(x * (y - 1)) +
               t(lang, ". Прибавь ещё ", ". Add one more ") + s(x) + ". ";
    if (sum_.op == '+' && y > 10 && y % 10)
        return t(lang, "Сначала прибавь ", "First add ") + s(y - y % 10) + t(lang, ", а потом ", ", then ") + s(y % 10) + ". ";
    if (sum_.op == '-' && y > 10 && y % 10)
        return t(lang, "Сначала отними ", "First take away ") + s(y - y % 10) + t(lang, ", а потом ", ", then ") + s(y % 10) + ". ";
    if (sum_.op == '+' && x > 10 && x % 10 && y < 10 && x % 10 + y > 10)
        return t(lang, "Сначала прибавь ", "First add ") + s(10 - x % 10) + t(lang, ", а потом ещё ", ", then ") +
               s(y - (10 - x % 10)) + ". ";
    if (sum_.op == '-' && x > 10 && x % 10 && y < 10 && y > x % 10)
        return t(lang, "Сначала отними ", "First take away ") + s(x % 10) + t(lang, ", а потом ещё ", ", then ") + s(y - x % 10) + ". ";
    return t(lang, "Посчитай на пальчиках! ", "Try counting on your fingers! ");
}

std::optional<CompanionReply> Companion::playMaths(const std::string& utterance, const Understanding* u, Lang lang,
                                                   const Well& well) {
    auto advance = [&](const std::string& lead) {
        ++round_;
        if (round_ >= std::min(gameRounds(band_), 6)) {
            CompanionReply e = askMore(lang, lead + " " + well() + " ", Game::Word);
            e.show = CompanionReply::Show::Celebrate;
            return e;
        }
        return nextWordItem(lang, lead + " ");
    };
    const std::string answer = std::to_string(target_);
    // A sum of the child's own in between. Asked back, the toy's own sum is no answer.
    if (const auto own = tellsAnswers() ? askedSum(utterance) : std::nullopt; own && !own->right({{target_, 1}, {}})) {
        CompanionReply r;
        r.expectAnswer = true;
        r.say = own->say(lang) + t(lang, " будет ", " is ") + own->sayAnswer(lang) + "! " +
                t(lang, "А теперь вернёмся к игре. ", "Back to our game. ") + question_;
        r.show = CompanionReply::Show::Caption;
        r.caption = sumCaption_;
        return r;
    }
    if (givesUp(utterance)) {
        noteSum(SumOutcome::Told);
        return advance(t(lang, "Ответ: ", "The answer is ") + answer + ".");
    }
    const std::optional<int> got = parseNumberAnswer(utterance);
    if (!got) {  // a model's word that it was right is not enough: only a number counts
        if (u && u->intent == Intent::Chat) return std::nullopt;
        CompanionReply r;
        r.expectAnswer = true;
        r.say = t(lang, "Скажи число! ", "Say a number! ") + question_;
        r.show = CompanionReply::Show::Caption;
        r.caption = sumCaption_;
        return r;
    }
    if (*got == target_) {
        // "Я же сказал двадцать восемь": right all along, the toy misheard.
        const auto ws = words(utterance);
        const bool saidSo = hasPhrase(joined(ws), {"я сказал", "я сказала", "я же сказал", "я же сказала", "я говорил", "я говорила",
                                                   "я говорю", "i said", "i told you"});
        const bool alone = !hinted_ && (tries_ == 0 || saidSo);
        noteSum(alone ? SumOutcome::Alone : SumOutcome::Helped);
        const bool easierNow = alone && again_;
        return advance(t(lang, "Правильно, ", "Right, ") + answer + "!" +
                       (easierNow ? t(lang, " А раньше было трудно.", " That one used to be tricky.") : ""));
    }
    if (tries_++ == 0) {
        CompanionReply r;
        r.expectAnswer = true;
        // Said back from seven on: the child notices when the toy misheard.
        const bool sayBack = band_ == AgeBand::SevenEight || band_ == AgeBand::NinePlus;
        r.say = (sayBack ? std::to_string(*got) + "? " : "") + (*got < target_ ? t(lang, "Чуть больше! ", "A bit more! ") : t(lang, "Чуть меньше! ", "A bit less! ")) +
                question_;
        r.show = CompanionReply::Show::Caption;
        r.caption = sumCaption_;
        return r;
    }
    noteSum(SumOutcome::Told);
    return advance(t(lang, "Почти! Ответ: ", "Close! The answer is ") + answer + ".");
}

namespace {

// A letter said by its name: "бэ" -> "б", "bee" -> "b".
std::string letterOf(const std::string& w) {
    static const std::pair<const char*, const char*> k[] = {
        {"бэ", "б"}, {"бе", "б"}, {"пэ", "п"}, {"пе", "п"}, {"гэ", "г"}, {"ге", "г"}, {"ка", "к"}, {"эс", "с"},
        {"эм", "м"}, {"эр", "р"}, {"зэ", "з"}, {"дэ", "д"}, {"тэ", "т"}, {"ay", "a"}, {"bee", "b"}, {"be", "b"},
        {"see", "c"}, {"sea", "c"}, {"dee", "d"}, {"ee", "e"}, {"eye", "i"}, {"oh", "o"}, {"owe", "o"},
        {"pee", "p"}, {"tea", "t"}, {"tee", "t"}, {"you", "u"}, {"why", "y"}, {"wye", "y"}, {"es", "s"},
        {"ess", "s"}, {"aitch", "h"}, {"kay", "k"}, {"zed", "z"}, {"zee", "z"}};
    for (const auto& [name, letter] : k)
        if (w == name) return letter;
    return toU32(w).size() == 1 ? w : std::string();
}

// The single letters in what the child said, in order: "i e" -> "ie".
std::string spokenLetters(const std::vector<std::string>& ws) {
    std::string s;
    for (const auto& w : ws) s += letterOf(w);
    return s;
}

bool fitsRule(const std::string& spec, const std::string& word) {
    const std::string s = spec;
    const std::u32string w = toU32(matchKey(word));
    if (w.empty()) return false;
    const size_t colon = s.find(':');
    const std::string kind = s.substr(0, colon);
    const std::u32string letter = colon == std::string::npos ? std::u32string() : toU32(s.substr(colon + 1));
    if (kind == "start") return w.compare(0, letter.size(), letter) == 0;
    if (kind == "has") return w.find(letter) != std::u32string::npos;
    if (kind == "end") return w.size() >= letter.size() && w.compare(w.size() - letter.size(), letter.size(), letter) == 0;
    if (kind == "double") {
        for (size_t i = 1; i < w.size(); ++i)
            if (w[i] == w[i - 1]) return true;
    }
    return false;
}

// "на букву к", "слова с буквой р", "they start with b", "double letters".
bool guessesRule(const std::string& spec, const std::vector<std::string>& ws) {
    if (std::string(spec) == "double")
        return hasAny(ws, {"double", "two of the same", "same letter", "two same", "twice", "две одинаковые",
                           "двойн"});
    const size_t colon = std::string(spec).find(':');
    if (colon == std::string::npos) return false;
    const std::string letter = std::string(spec).substr(colon + 1);
    // The letter itself, not the preposition in "с буквой р".
    bool named = false;
    for (size_t i = 0; i < ws.size(); ++i)
        if (letterOf(ws[i]) == letter && !(i + 1 < ws.size() && ws[i + 1].rfind("букв", 0) == 0))
            named = true;
    return named && hasStem(ws, {"букв", "начина", "есть", "конча", "заканч", "letter", "start", "begin", "with",
                                 "end", "have", "has"});
}

// The thing the child takes: the last word that is not framing or a rule word.
std::string thingSaid(const std::vector<std::string>& ws) {
    for (auto it = ws.rbegin(); it != ws.rend(); ++it)
        if (!filler(*it) && toU32(*it).size() >= 2 && *it != "мы" && *it != "ты" && *it != "we" && *it != "you" &&
            *it != "can" && *it != "d" && *it != "would" && *it != "what" && *it != "about" && *it != "with")
            return *it;
    return "";
}

}  // namespace

CompanionReply Companion::guesserNext(Lang lang, const std::string& lead) {
    const auto& items = wordItems(*word_, lang_);
    const auto& traits = animalTraits();
    CompanionReply r;
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Caption;
    if (alive_.empty()) {
        step_ = 2;
        question_ = t(lang, "Кто это был?", "Who was it?");
        r.say = lead + t(lang, "Сдаюсь! ", "I give up! ") + question_;
        r.caption = "?";
        return r;
    }
    // The question that splits the animals left most evenly.
    int best = -1;
    size_t bestSplit = 0;
    for (size_t k = 0; k < traits.size(); ++k) {
        if (asked_ & (1u << k)) continue;
        size_t yes = 0;
        for (size_t i : alive_) yes += (items[i].traits >> k) & 1u;
        const size_t split = std::min(yes, alive_.size() - yes);
        if (split > bestSplit) {
            bestSplit = split;
            best = static_cast<int>(k);
        }
    }
    ++tries_;
    if (best < 0 || alive_.size() == 1 || tries_ >= 20) {
        step_ = 1;
        trait_ = -1;
        item_ = alive_[next(static_cast<uint32_t>(alive_.size()))];
        question_ = t(lang, "Это ", "Is it ") + items[item_].prompt + "?";
    } else {
        step_ = 0;
        trait_ = best;
        asked_ |= 1u << best;
        question_ = t(lang, traits[best].questionRu, traits[best].questionEn);
    }
    r.say = lead + question_;
    r.caption = std::to_string(tries_) + " / 20";
    return r;
}

std::optional<CompanionReply> Companion::playGuesser(const std::string& utterance, const Understanding* u, Lang lang,
                                                     const Well& well) {
    const auto& items = wordItems(*word_, lang_);
    const auto ws = words(utterance);
    if (step_ == 2) {  // the toy gave up and asked who it was
        for (size_t i = 0; i < items.size(); ++i)
            if (hasStem(ws, items[i].stems))
                return askMore(lang, t(lang, "Ого, " + std::string(items[i].prompt) + "! Хорошо загадано! ",
                                       "Oh, " + std::string(items[i].prompt) + "! Good one! "),
                               Game::Word);
        if (u && u->intent == Intent::Chat && ws.empty()) return std::nullopt;
        return askMore(lang, t(lang, "Ого! Хорошо загадано! ", "Wow! Good one! "), Game::Word);
    }
    const std::optional<bool> said = yesOrNo(utterance, u);
    if (!said) {
        const bool unsure = givesUp(utterance) || hasStem(ws, {"иногда", "бывает", "sometimes", "maybe", "наверн", "может"});
        if (unsure) return guesserNext(lang, t(lang, "Ладно! ", "Okay! "));
        if (u && u->intent == Intent::Chat) return std::nullopt;
        CompanionReply r;
        r.expectAnswer = true;
        r.say = t(lang, "Скажи «да» или «нет»! ", "Just say yes or no! ") + question_;
        return r;
    }
    if (step_ == 1) {
        if (*said) {
            CompanionReply r = askMore(lang, t(lang, "Ура! Это ", "Yay! It's ") + items[item_].prompt + "! " + well() + " ",
                                       Game::Word);
            r.show = CompanionReply::Show::Celebrate;
            r.caption = items[item_].prompt;
            return r;
        }
        alive_.erase(std::remove(alive_.begin(), alive_.end(), item_), alive_.end());
        return guesserNext(lang, t(lang, "Хм! ", "Hmm! "));
    }
    const uint32_t bit = 1u << trait_;
    alive_.erase(std::remove_if(alive_.begin(), alive_.end(),
                                [&](size_t i) { return ((items[i].traits & bit) != 0) != *said; }),
                 alive_.end());
    return guesserNext(lang, "");
}

std::optional<CompanionReply> Companion::playHider(const std::string& utterance, const Understanding* u, Lang lang,
                                                   const Well& well) {
    const auto& items = wordItems(*word_, lang_);
    const WordItem& it = items[item_];
    const auto ws = words(utterance);
    if (givesUp(utterance)) return askMore(lang, t(lang, "Это ", "It was ") + it.prompt + "! ", Game::Word);
    bool right = (u && u->correct && *u->correct) || hasStem(ws, it.stems);
    if (right) {
        CompanionReply r = askMore(lang, t(lang, "Да! Это ", "Yes! It's ") + it.prompt + "! " + well() + " ", Game::Word);
        r.show = CompanionReply::Show::Celebrate;
        r.caption = it.prompt;
        return r;
    }
    std::string answer;
    for (size_t i = 0; i < items.size() && answer.empty(); ++i)
        if (i != item_ && hasStem(ws, items[i].stems))
            answer = t(lang, "Нет, это не ", "No, it's not ") + items[i].prompt + ".";
    const auto& traits = animalTraits();
    for (size_t k = 0; k < traits.size() && answer.empty(); ++k)
        if (hasAny(ws, lang_ == Lang::Ru ? traits[k].wordsRu : traits[k].wordsEn))
            answer = (it.traits >> k) & 1u ? t(lang, "Да!", "Yes!") : t(lang, "Нет.", "No.");
    if (answer.empty() && u && !u->reaction.empty()) answer = u->reaction;
    CompanionReply r;
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Caption;
    if (answer.empty()) {
        if (u && u->intent == Intent::Chat) return std::nullopt;
        r.say = t(lang, "Такой вопрос для меня трудный. Спроси, например: оно летает? Оно живёт в воде?",
                  "That one is hard for me. Try: can it fly? Does it live in water?");
        r.caption = std::to_string(tries_) + " / 20";
        return r;
    }
    if (++tries_ >= 20)
        return askMore(lang, answer + " " + t(lang, "Вопросы кончились! Это ", "That's twenty questions! It was ") +
                                 it.prompt + ". ",
                       Game::Word);
    r.say = answer;
    if (tries_ == 10) r.say += t(lang, " Уже десять вопросов!", " That's ten questions!");
    r.caption = std::to_string(tries_) + " / 20";
    return r;
}

std::optional<CompanionReply> Companion::playRule(const std::string& utterance, const Understanding* u, Lang lang,
                                                  const Well& well) {
    const WordItem& it = wordItems(*word_, lang_)[item_];
    const auto ws = words(utterance);
    const std::string rule = t(lang, "Правило такое: ", "The rule is: ") + it.answer;
    if (givesUp(utterance)) return askMore(lang, rule + " ", Game::Word);
    if (guessesRule(it.spec, ws) || (u && u->correct && *u->correct)) {
        CompanionReply r = askMore(lang, t(lang, "Да, правило найдено! ", "Yes, you found it! ") + rule + " " + well() + " ",
                                   Game::Word);
        r.show = CompanionReply::Show::Celebrate;
        return r;
    }
    const std::string thing = thingSaid(ws);
    CompanionReply r;
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Caption;
    if (thing.empty()) {
        if (u && u->intent == Intent::Chat) return std::nullopt;
        r.say = t(lang, "Назови, что возьмёшь в поход!", "Name something to bring!");
        r.caption = "?";
        return r;
    }
    ++tries_;
    const bool ok = fitsRule(it.spec, thing);
    r.caption = ok ? "✓ " + thing : "✗ " + thing;
    std::string say = ok ? t(lang, "Беру! «" + thing + "» подходит.", "Yes! \"" + thing + "\" can come.")
                         : t(lang, "Нет, «" + thing + "» не беру.", "No, \"" + thing + "\" can't come.");
    if (tries_ >= 7) return askMore(lang, say + " " + rule + " ", Game::Word);
    if (tries_ % 3 == 0 && step_ < static_cast<int>(it.steps.size()))
        say += t(lang, " Подсказка: я ещё беру ", " A clue: I'd also bring ") + it.steps[step_++] + ".";
    r.say = say + " " + t(lang, "Что ещё возьмёшь? Или скажи правило!", "What else? Or tell me the rule!");
    return r;
}

std::optional<CompanionReply> Companion::playSpell(const std::string& utterance, const Understanding* u, Lang lang,
                                                   const Well& well) {
    const auto& items = wordItems(*word_, lang_);
    const WordItem& it = items[item_];
    const std::string a = it.steps[0], b = it.steps[1], why = it.steps[2];
    const auto ws = words(utterance);
    auto advance = [&](const std::string& lead) {
        ++round_;
        size_t fitting = 0;
        for (const auto& i : items) fitting += fits(band_, i.minAge, i.maxAge) ? 1 : 0;
        if (round_ >= static_cast<int>(std::min<size_t>(gameRounds(band_), std::max<size_t>(fitting, 1)))) {
            CompanionReply e = askMore(lang, lead + " " + well() + " ", Game::Word);
            e.show = CompanionReply::Show::Celebrate;
            return e;
        }
        return nextWordItem(lang, lead + " ");
    };
    if (givesUp(utterance)) return advance(why);
    // Which option: "первое" / "the second one", a number, or the letters.
    std::string chose;
    if (hasStem(ws, {"перв", "first"})) chose = a;
    else if (hasStem(ws, {"втор", "second"})) chose = b;
    if (chose.empty()) {
        bool saysA = false, saysB = false;
        const std::string letters = spokenLetters(ws);
        for (const auto& w : ws) {
            saysA = saysA || w == a;
            saysB = saysB || w == b;
        }
        if (!saysA && !saysB) {
            saysA = !letters.empty() && letters.find(a) != std::string::npos;
            saysB = !letters.empty() && letters.find(b) != std::string::npos;
        }
        if (saysA != saysB) chose = saysA ? a : b;
    }
    if (chose.empty())
        if (const std::optional<int> n = parseAge(utterance); n && (*n == 1 || *n == 2)) chose = *n == 1 ? a : b;
    if (chose.empty() && u && u->correct) chose = *u->correct ? std::string(it.answer) : (it.answer == a ? b : a);
    if (chose.empty()) {
        if (u && u->intent == Intent::Chat) return std::nullopt;
        if (++tries_ >= 2) return advance(why);
        CompanionReply r;
        r.expectAnswer = true;
        r.say = it.prompt;
        r.show = CompanionReply::Show::Caption;
        r.caption = it.spec;
        return r;
    }
    if (chose == it.answer) return advance(t(lang, "Правильно! ", "Right! ") + why);
    return advance(t(lang, "Не совсем. ", "Not quite. ") + why);
}

CompanionReply Companion::moveItem(Lang lang, const std::string& lead) {
    const WordItem& it = wordItems(*word_, lang_)[item_];
    std::string say = it.prompt;
    trick_ = false;
    if (std::string(word_->id) == "copy") {
        // From 5: «пожалуйста» in front, or left out as the trick (never first).
        if (band_ != AgeBand::Two && band_ != AgeBand::ThreeFour) {
            trick_ = round_ > 0 && next(3) == 0;
            say = trick_ ? capitalised(say) : t(lang, "Пожалуйста, ", "Please ") + say;
        } else {
            say = capitalised(say);
        }
    }
    CompanionReply r;
    r.say = lead + say;
    r.expectAnswer = true;
    r.answerWaitMs = band_ == AgeBand::Two || band_ == AgeBand::ThreeFour ? 5000 : 4000;
    return r;
}

std::optional<CompanionReply> Companion::playMove(const Understanding* u, Lang lang, const Well& well) {
    const auto& items = wordItems(*word_, lang_);
    // Something said instead of moving gets its own answer.
    const bool talk = u && u->intent == Intent::Chat && !u->reaction.empty() && u->reaction.back() != '?';
    const std::string praise =
        talk ? u->reaction
        : trick_ ? t(lang, "Ага! А «пожалуйста» не было, значит, не делаем! Хитро, правда?",
                   "Aha! I didn't say please, so we don't do it! Tricky, isn't it?")
               : std::string(items[item_].answer);
    trick_ = false;
    size_t fitting = 0;
    for (const auto& i : items) fitting += fits(band_, i.minAge, i.maxAge) ? 1 : 0;
    ++round_;
    if (round_ >= static_cast<int>(std::min<size_t>(gameRounds(band_), std::max<size_t>(fitting, 1)))) {
        CompanionReply r = askMore(lang, praise + " " + well() + " ", Game::Word);
        r.show = CompanionReply::Show::Celebrate;
        return r;
    }
    return nextWordItem(lang, praise + " ");
}

CompanionReply Companion::askMore(Lang lang, const std::string& lead, Game again) {
    game_ = Game::AskMore;
    lastGame_ = again;
    CompanionReply r;
    const std::string id = again == Game::Word && lastWord_ ? lastWord_->id : "";
    r.say = lead + line(again == Game::Joke                          ? Line::MoreJokes
                        : again == Game::Riddle                      ? Line::MoreRiddles
                        : again == Game::Song || again == Game::Tune ? Line::MoreSongs
                        : id == "story"                              ? Line::MoreStories
                        : id == "build"                              ? Line::MoreBuilding
                                                                     : Line::MoreGames,
                        lang);
    r.expectAnswer = true;
    return r;
}

CompanionReply Companion::joke(Lang lang, const Understanding* u) {
    std::string text;
    // A fresh joke from the LLM (already cleaned by the safety filter), else one of ours.
    // A model's joke must be a whole one: a question with its answer, not a
    // question left hanging ("…Хочешь ещё?").
    if (u && u->activity == Activity::Joke && !u->reaction.empty() && u->reaction.back() != '?' &&
        u->reaction.find('?') != std::string::npos) {
        text = u->reaction;
        source_ = "llm:" + u->source;
    } else {
        std::vector<std::pair<int, int>> ages;
        for (const auto& j : jokes(lang)) ages.emplace_back(j.minAge, j.maxAge);
        const size_t i = pickItem("joke", lang, jokes(lang).size(), ages, usedJokes_);
        text = jokes(lang)[i].text;
        source_ = itemId("joke", lang, i);
    }
    CompanionReply r = askMore(lang, text + " ", Game::Joke);
    r.show = CompanionReply::Show::Celebrate;
    r.caption = t(lang, "Ха-ха!", "Ha-ha!");
    return r;
}

std::optional<CompanionReply> Companion::turn(const std::string& utterance, const Understanding* u, Lang lang,
                                              const std::string& childName) {
    std::optional<CompanionReply> r = play(utterance, u, lang, childName);
    if (r && r->source.empty()) {
        const bool item = playing() || game_ == Game::AskMore;
        r->source = item ? source_ : "script";
    }
    return r;
}

// "Играем в карты", "let's play poker": a game by name. Only for words that
// asked for no game the toy knows.
static bool namesOtherGame(const std::string& utterance) {
    const auto ws = words(utterance);
    for (size_t i = 0; i + 1 < ws.size(); ++i) {
        const std::vector<std::string> one{ws[i]}, next{ws[i + 1]};
        if (ws[i] == "play") {
            if (!hasWord(next, {"a", "an", "the", "some", "something", "with", "game", "games", "together", "now", "again",
                                "please", "more", "another", "and", "or", "in", "me", "it", "today"}))
                return true;
        } else if (i + 2 < ws.size() && (ws[i + 1] == "в" || ws[i + 1] == "во") && hasStem(one, {"игра", "поигра", "сыгра"})) {
            if (!hasStem({ws[i + 2]}, {"что", "чего", "чём", "игр", "как", "друг", "эт", "твои", "твою", "нибудь"})) return true;
        }
    }
    return false;
}

std::optional<CompanionReply> Companion::play(const std::string& utterance, const Understanding* u, Lang lang,
                                              const std::string& childName) {
    silences_ = 0;
    childName_ = childName;
    const bool choosing = game_ == Game::Choosing || game_ == Game::AskMore;
    if (auto r = homework(utterance, u, lang)) return r;
    if (auto r = followWish(utterance, u, lang)) return r;
    // With an LLM, it names the activity; without one, keywords do.
    Activity a = u ? u->activity : activityRequest(utterance, choosing);
    // A word of a game's name is enough only in a short answer to the offer:
    // when the model read a longer sentence as talk, it is talk.
    // "Ты же рассказывал сказку, продолжай": the model goes on with its own.
    if (u && a == Activity::None && choosing && (u->reaction.empty() || !asksToGoOn(utterance)))
        a = activityRequest(utterance, words(utterance).size() <= 3);
    // "Сколько будет семь умножить на восемь?" wants the answer, not the sums game.
    if (u && a == Activity::Maths && !u->reaction.empty() && asksSum(utterance)) a = Activity::None;
    if (a == Activity::Homework && !schoolAge()) a = Activity::Maths;  // sums as a game before school
    // "Надоело", "хватит" as well: a model may only say something kind about it.
    // ("всё, хватит уроков"), or offer the next game before being asked.
    const bool names = hasStem(words(utterance), {"дава", "игра", "поигра", "загад", "сказк", "спой", "шутк", "let", "play", "riddle", "story", "sing", "joke"});
    if (u && (a == Activity::None || !names) && playing() && activityRequest(utterance) == Activity::Stop &&
        (words(utterance).size() <= 3 || (words(utterance).size() <= 6 && endsPlaying(joined(words(utterance))))))
        a = Activity::Stop;
    // Asking for a song is plain enough for the rules even when a model missed it.
    if (u && a == Activity::None && game_ != Game::Song && game_ != Game::Tune) {
        const Activity r = activityRequest(utterance, choosing);
        if (r == Activity::Sing || r == Activity::GuessTune) a = r;
    }
    // "Давай понарошку, я доктор": a model may only play along in words. Without
    // the game, what the child then makes up is taken for true.
    if (u && (a == Activity::None || a == Activity::Play) && !playing() && activityRequest(utterance) == Activity::Pretend &&
        hasWord(words(utterance), {"давай", "давайте", "поиграем", "хочу", "let's", "lets", "want"}))
        a = Activity::Pretend;
    // Words sung in a song are not a request for another song, unless the
    // child names one or asks for a different kind.
    if (a == Activity::Sing && game_ == Game::Song) {
        const SongAsk ask = songRequest(utterance, lang).ask;
        if (ask == SongAsk::Any || ask == SongAsk::None) a = Activity::None;
    }
    if (a == Activity::GuessTune && game_ == Game::Tune) a = Activity::None;
    if (a == Activity::Sing && game_ == Game::Tune) a = Activity::None;  // "это песенка про звёздочку" is a guess
    // A guess is not a request for the same game again ("пять" in the number
    // game, "это волк" when guessing animals): models sometimes repeat it.
    if ((a == Activity::Riddle && game_ == Game::Riddle) || (a == Activity::Number && game_ == Game::Number) ||
        (a == Activity::Animal && game_ == Game::Animal) || (a == Activity::Play && playing()) ||
        (game_ == Game::Word && word_ && a == word_->activity))
        a = Activity::None;
    // While the child asks, tells or sings, a word like "песенка" is part of it:
    // only a short, plain request changes the game.
    if (game_ == Game::Lead && a != Activity::None) {
        const auto w = words(utterance);
        const bool plain = w.size() <= 5 &&
                           hasWord(w, {"давай", "хочу", "расскажи", "загадай", "спой", "играть", "поиграем", "хватит",
                                       "стоп", "надоело", "let's", "play", "stop", "enough", "tell", "sing", "want"});
        if (!plain) a = Activity::None;
    }
    // Keywords in a question or a thing to take are not a new game ("ты загадал
    // животное?", "беру в поход мяч"): only stop, jokes and a plain "давай ..." switch then.
    if (!u && game_ == Game::Word && word_ && a != Activity::Stop && a != Activity::Joke &&
        !hasWord(words(utterance), {"давай", "поиграем", "сыграем", "let's"}) &&
        (word_->engine == WordEngine::Guesser || word_->engine == WordEngine::Hider ||
         word_->engine == WordEngine::Rule))
        a = Activity::None;
    const Well well = [&] {
        return childName.empty() ? line(Line::WellDone, lang) : line(Line::WellDoneName, lang, {{"child", childName}});
    };

    switch (a) {
        case Activity::Stop:
            if (game_ == Game::None) return std::nullopt;
            game_ = Game::None;
            return said(line(Line::StopGame, lang));
        case Activity::Joke: return joke(lang, u);
        case Activity::Riddle: return startRiddle(lang, "");
        case Activity::Number: takeRange(utterance); return startNumber(lang, "");
        case Activity::Animal: return startAnimal(lang, "");
        case Activity::Sing: {
            SongRequest req = songRequest(utterance, lang);
            if (req.ask == SongAsk::None) req.ask = SongAsk::Any;
            return startSong(req, lang, "");
        }
        case Activity::GuessTune: return startTune(lang, "");
        case Activity::Play:
            if (playing()) break;  // already playing
            {
                CompanionReply r;
                r.expectAnswer = true;
                game_ = Game::Choosing;
                // The model says why not cards, or reads it as talk: that comes first.
                const bool unknown = u && namesOtherGame(utterance);
                if (u && !u->reaction.empty() && (unknown || (u->activity == Activity::None && words(utterance).size() > 3))) {
                    r.say = u->reaction;
                    r.source = u->source;
                    if (u->reaction.find('?') != std::string::npos) return r;
                    r.say += " ";
                }
                const Line games = unknown || !r.say.empty() ? Line::GamesIKnow : Line::WhichGame;
                r.say += line(games, lang, {{"games", listChoices(lang, 4)}});
                return r;
            }
        case Activity::None: break;
        default:
            if (const WordGame* g = findWordGame(a)) {
                silences_ = 0;
                tables_ = a == Activity::Maths && hasStem(words(utterance), {"умножен", "умножа", "multiplic", "times"}) &&
                          (band_ == AgeBand::SevenEight || band_ == AgeBand::NinePlus);
                if (a == Activity::Pretend && u && !u->reaction.empty() && givesRoles(utterance)) {
                    startWord(*g, lang, "");
                    step_ = kOwnRoles;
                    CompanionReply r;
                    r.expectAnswer = true;
                    r.say = u->reaction;
                    return r;
                }
                return startWord(*g, lang, "");
            }
            break;
    }

    // A question of the child's own that no rule can answer: say so, then back.
    if (!u && asksQuestion(utterance) && !(game_ == Game::Word && word_->engine == WordEngine::Maths && askedSum(utterance)) &&
        (game_ == Game::Riddle || game_ == Game::Number || game_ == Game::Animal || game_ == Game::Tune ||
         (game_ == Game::Word && !talkGame() && word_->engine != WordEngine::Hider && word_->engine != WordEngine::Rule))) {
        CompanionReply r;
        r.say = line(Line::DontKnow, lang) + " " + reminder(lang);
        r.expectAnswer = true;
        r.source = "script";
        return r;
    }

    const auto ws = words(utterance);
    const bool offline = !u || u->reaction.empty();
    const bool refused = saysNo(utterance, u) || isLater(utterance);
    switch (game_) {
        case Game::None:
        case Game::Joke: return std::nullopt;
        case Game::Song: return songTurn(utterance, u, lang);
        case Game::Tune: return tuneTurn(utterance, u, lang, well);

        case Game::Choosing:
            if (!isLater(utterance) && wantsMore(utterance, u)) {
                if (offered_.empty()) offered_ = choices(lang);
                return start(offered_[next(static_cast<uint32_t>(offered_.size()))], lang, "");
            }
            // "Сам выбери", "не знаю", "может быть": the toy picks one.
            if (!refused && (leavesChoice(utterance) || isMaybe(utterance) || (offline && givesUp(utterance)))) {
                if (offered_.empty()) offered_ = choices(lang);
                const bool only = offered_.size() == 1;
                return start(offered_[next(static_cast<uint32_t>(offered_.size()))], lang,
                             only ? "" : line(Line::IPick, lang) + " ");
            }
            // "Расскажи!": what the toy offered to tell was a joke.
            if (offline && !refused && hasStem(ws, {"расскаж", "рассказ"})) return joke(lang, u);
            game_ = Game::None;
            if (refused) return said(line(Line::NoPlay, lang));
            return std::nullopt;  // something else: free talk

        case Game::AskMore:
            if (lastGame_ == Game::Lead) {
                // The next riddle or joke said straight away.
                if (words(utterance).size() >= 4 && !refused && !isLater(utterance) && !wantsMore(utterance, u) &&
                    (!u || u->intent == Intent::Answer || (!u->reaction.empty() && u->reaction.back() == '?')) &&
                    lead_ != LeadKind::Number && (lead_ == LeadKind::Joke || !asksQuestion(utterance))) {
                    startLead(lead_, lang);
                    return leadTurn(utterance, u, lang);
                }
                if (!isLater(utterance) && !refused && (wantsMore(utterance, u) || isMaybe(utterance)))
                    return startLead(lead_, lang);
            }
            if (!isLater(utterance) && wantsMore(utterance, u)) {
                if (lastGame_ == Game::Word && lastWord_) return startWord(*lastWord_, lang, "");
                return start(lastGame_, lang, "");
            }
            if (!refused && isMaybe(utterance)) {
                if (lastGame_ == Game::Word && lastWord_) return startWord(*lastWord_, lang, "");
                return start(lastGame_, lang, "");
            }
            // "Не знаю", "сам выбери": maybe something else then.
            if (!refused && (leavesChoice(utterance) || (offline && givesUp(utterance)))) {
                CompanionReply r;
                r.say = offer(lang);
                r.expectAnswer = true;
                r.source = "script";
                return r;
            }
            game_ = Game::None;
            if (refused) return said(line(Line::NoMore, lang));
            return std::nullopt;

        case Game::Word: return playWord(utterance, u, lang, well);
        case Game::Lead: return leadTurn(utterance, u, lang);

        case Game::Riddle: return riddleTurn(utterance, u, lang, well);

        case Game::Number: {
            std::optional<int> n = parseAge(utterance);
            if (!n || *n < 1 || *n > numberMax()) {
                if (givesUp(utterance)) {
                    CompanionReply r = askMore(lang, t(lang, "Это было число ", "It was ") + std::to_string(target_) + "! ",
                                               Game::Number);
                    r.show = CompanionReply::Show::Number;
                    r.number = target_;
                    return r;
                }
                if (u && u->intent == Intent::Chat) return std::nullopt;
                CompanionReply r;
                r.say = t(lang, "Назови число от одного до " + upTo(lang, numberMax()) + "!",
                          "Say a number from one to " + upTo(lang, numberMax()) + "!");
                r.expectAnswer = true;
                return r;
            }
            ++tries_;
            CompanionReply r;
            r.show = CompanionReply::Show::Number;
            r.number = *n;
            if (*n == target_) {
                r = askMore(lang, t(lang, "Да! Это ", "Yes! It's ") + std::to_string(target_) + "! " + well() + " ",
                            Game::Number);
                r.show = CompanionReply::Show::Celebrate;
                r.caption = std::to_string(target_);
                return r;
            }
            if (tries_ >= numberTries()) {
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
                CompanionReply r = askMore(lang, t(lang, "Да! Это ", "Yes! It's ") + ap.answer + "! " + well() + " ",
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
    if (game_ == Game::Song) return songNoAnswer(lang);
    if (homeworking()) return homeworkSilence(lang);
    // Moving, not talking: silence is the child doing it.
    if (game_ == Game::Word && word_ && (word_->engine == WordEngine::Move || word_->engine == WordEngine::Freeze))
        return playMove(nullptr, lang, [&] { return line(Line::WellDone, lang); });
    if (game_ == Game::Lead && silences_ == 0 && leadStep_ == LeadStep::Ask) {
        // Remembering a riddle takes time.
        ++silences_;
        CompanionReply r;
        r.expectAnswer = true;
        r.answerWaitMs = 20000;
        r.say = line(Line::TakeYourTime, lang);
        return r;
    }
    if (++silences_ >= 2) {
        if (game_ == Game::Lead && lead_ == LeadKind::Story && round_ > 0) {  // the story is over
            silences_ = 0;
            game_ = Game::None;
            return said(line(Line::StoryThanks, lang));
        }
        game_ = Game::None;
        silences_ = 0;
        return said(line(Line::PlayLater, lang));
    }
    CompanionReply r;
    r.expectAnswer = true;
    const GameState s = state();
    if (game_ == Game::AskMore) r.say = line(Line::StillThereMore, lang);
    else if (game_ == Game::Choosing) r.say = line(Line::StillThereGame, lang);
    else r.say = line(Line::StillThere, lang) + " " + s.question;
    return r;
}

}  // namespace toy::brain
