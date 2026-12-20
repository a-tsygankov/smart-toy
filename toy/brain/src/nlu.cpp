#include "toy/brain/nlu.hpp"

#include <algorithm>
#include <cctype>

namespace toy::brain {
namespace {

using Words = std::vector<std::string>;

bool in(const std::string& w, std::initializer_list<const char*> set) {
    for (const char* s : set)
        if (w == s) return true;
    return false;
}

const std::initializer_list<const char*> kFillers = {
    "ну", "а", "э", "эм", "ммм", "мм", "вот", "так", "ой", "привет", "здравствуй", "um", "uh", "er", "erm", "well",
    "so", "oh", "hi", "hello", "hey", "ok", "okay", "ладно", "хорошо"};

const std::initializer_list<const char*> kYes = {
    "да",        "ага",       "угу",        "конечно",   "правильно", "верно",      "точно",    "yes",
    "yeah",      "yep",       "yup",        "sure",      "right",     "correct",    "true",     "ок",
    "okay",      "ok",        "правда",     "даа",       "дааа",      "да-да",      "ага-ага",  "угу-угу",
    "мгм",       "угум",      "именно",     "абсолютно", "разумеется", "естественно", "конечно-конечно",
    "правильно-правильно",    "ясно",       "yes-yes",   "mhm",       "mm-hmm",     "uh-huh",   "exactly",
    "absolutely", "definitely", "totally",  "indeed",    "yess",      "yea"};
const std::initializer_list<const char*> kNo = {
    "нет",       "неа",       "не",         "неправильно", "неверно", "no",        "nope",      "nah",
    "wrong",     "not",       "нееет",      "неет",        "не-а",    "нет-нет",   "неправда",  "ошибся",
    "ошиблась",  "ошибаешься", "перепутал", "перепутала",  "incorrect", "no-no",   "nooo"};
// Words that are never a name ("Ку-ку, ты меня слышишь?" is a question, not "Ку-ку").
const std::initializer_list<const char*> kNotNames = {
    "я",    "ты",   "меня", "тебя", "мне",  "тебе", "мной", "тобой", "он",   "она",  "мы",    "вы",   "это",
    "кто",  "как",  "что",  "где",  "почему", "зачем", "слышишь", "слышу", "знаю", "можно", "хочу", "будешь",
    "буду", "зовут", "звать", "имя", "i",   "you",  "me",   "what", "who",  "how",  "where", "why",  "is",
    "are",  "can",  "hear", "know", "name", "your", "my"};
// Words that end a clause: "меня зовут Андрюша, а тебя зовут Киса".
const std::initializer_list<const char*> kClauseBreaks = {"а", "и", "но", "and", "but", "или", "or", "тогда", "then"};

Words dropFillers(Words w) {
    while (!w.empty() && in(w.front(), kFillers)) w.erase(w.begin());
    while (!w.empty() && in(w.back(), kFillers)) w.pop_back();
    return w;
}

// Finds the lead-in phrase that ends furthest into the answer ("ты будешь
// Зайка" -> after "будешь") and returns the words after it.
bool afterPhrase(const Words& w, const std::vector<std::vector<const char*>>& phrases, Words& rest) {
    size_t best = 0;
    bool found = false;
    for (size_t start = 0; start < w.size(); ++start) {
        for (const auto& p : phrases) {
            if (start + p.size() > w.size()) continue;
            bool match = true;
            for (size_t k = 0; k < p.size(); ++k)
                if (w[start + k] != p[k]) match = false;
            if (match && (!found || start + p.size() > best)) {
                best = start + p.size();
                found = true;
            }
        }
    }
    if (!found) return false;
    rest.assign(w.begin() + static_cast<long>(best), w.end());
    return true;
}

bool isNumberish(const std::string& w) {
    return std::any_of(w.begin(), w.end(), [](char c) { return c >= '0' && c <= '9'; });
}

std::string join(const Words& w, size_t maxWords) {
    std::string out;
    for (size_t i = 0; i < w.size() && i < maxWords; ++i) {
        if (i) out += ' ';
        out += w[i];
    }
    return out;
}

bool plausibleName(const Words& w) {
    if (w.empty()) return false;
    for (const auto& x : w) {
        if (isNumberish(x) || in(x, kYes) || in(x, kNo) || in(x, kNotNames)) return false;
        if (toU32(x).size() > 20) return false;
    }
    return true;
}

// Up to the first clause break ("Маша и мне пять" -> "Маша").
Words clause(const Words& w) {
    Words out;
    for (const auto& x : w) {
        if (in(x, kClauseBreaks)) break;
        out.push_back(x);
    }
    return out;
}

bool matchesAt(const Words& w, size_t at, const std::vector<const char*>& p) {
    if (at + p.size() > w.size()) return false;
    for (size_t k = 0; k < p.size(); ++k)
        if (w[at + k] != p[k]) return false;
    return true;
}

// Who a name belongs to, by the words around it.
enum class Owner { Child, Toy };
struct Marker {
    std::vector<const char*> words;
    Owner owner;
};
// Longer phrases first: at one position the longest match wins.
const std::vector<Marker>& nameMarkers() {
    static const std::vector<Marker> k = {
        {{"давай", "будем", "называть", "тебя"}, Owner::Toy}, {{"давай", "назовем", "тебя"}, Owner::Toy},
        {{"давай", "звать", "тебя"}, Owner::Toy},  {{"давай", "тебя", "звать"}, Owner::Toy},
        {{"давай", "тебя", "назовем"}, Owner::Toy}, {{"тебя", "будут", "звать"}, Owner::Toy},
        {{"тебя", "будет", "звать"}, Owner::Toy},  {{"будут", "звать", "тебя"}, Owner::Toy},
        {{"i", "will", "call", "you"}, Owner::Toy}, {{"let's", "call", "you"}, Owner::Toy},
        {{"lets", "call", "you"}, Owner::Toy},     {{"i'll", "call", "you"}, Owner::Toy},
        {{"your", "name", "is"}, Owner::Toy},      {{"my", "name", "is"}, Owner::Child},
        {{"называть", "тебя"}, Owner::Toy},        {{"назову", "тебя"}, Owner::Toy},
        {{"назовем", "тебя"}, Owner::Toy},         {{"тебя", "зовут"}, Owner::Toy},
        {{"зовут", "тебя"}, Owner::Toy},           {{"тебя", "звать"}, Owner::Toy},
        {{"твое", "имя"}, Owner::Toy},             {{"ты", "будешь"}, Owner::Toy},
        {{"your", "name's"}, Owner::Toy},          {{"call", "you"}, Owner::Toy},
        {{"меня", "зовут"}, Owner::Child},         {{"зовут", "меня"}, Owner::Child},
        {{"меня", "звать"}, Owner::Child},         {{"мое", "имя"}, Owner::Child},
        {{"my", "name's"}, Owner::Child},          {{"call", "me"}, Owner::Child},
        {{"i", "am"}, Owner::Child},               {{"i'm"}, Owner::Child},
        // "..., а тебя Киса": the verb is left out the second time.
        {{"а", "тебя"}, Owner::Toy},               {{"а", "меня"}, Owner::Child},
        {{"а", "ты"}, Owner::Toy},
        {{"and", "you're"}, Owner::Toy},           {{"and", "i'm"}, Owner::Child},
    };
    return k;
}

Words trimName(Words w) {
    w = dropFillers(w);
    // "а тебя зовут Киса" after the marker "а тебя".
    while (!w.empty() && in(w.front(), {"зовут", "звать", "будут", "будет", "будешь", "is", "are", "called", "name"}))
        w.erase(w.begin());
    w = dropFillers(w);
    // The name ends where agreeing or talking starts: "Андрюша, правильно?",
    // "Киса, всё так", "Киса, да?".
    for (size_t i = 1; i < w.size(); ++i) {
        if (in(w[i], kYes) || in(w[i], kNo) || in(w[i], kNotNames) || in(w[i], kFillers) || in(w[i], {"все", "так"})) {
            w.resize(i);
            break;
        }
    }
    return dropFillers(w);
}

}  // namespace

NameClaims parseNameClaims(const std::string& u) {
    const Words w = words(u);
    struct Hit {
        size_t start, end;
        Owner owner;
    };
    std::vector<Hit> hits;
    for (size_t i = 0; i < w.size();) {
        const Marker* best = nullptr;
        for (const auto& m : nameMarkers())
            if (matchesAt(w, i, m.words) && (!best || m.words.size() > best->words.size())) best = &m;
        if (!best) {
            ++i;
            continue;
        }
        hits.push_back({i, i + best->words.size(), best->owner});
        i += best->words.size();
    }
    NameClaims out;
    for (size_t h = 0; h < hits.size(); ++h) {
        // The name after the phrase, up to the next phrase or clause break.
        const size_t stop = h + 1 < hits.size() ? hits[h + 1].start : w.size();
        Words after = trimName(clause(Words(w.begin() + static_cast<long>(hits[h].end), w.begin() + static_cast<long>(stop))));
        // "Андрюша меня зовут": the name before the phrase.
        if (after.empty() && hits[h].start > 0) {
            const size_t from = h > 0 ? hits[h - 1].end : 0;
            Words before;
            for (size_t k = from; k < hits[h].start; ++k) {
                if (in(w[k], kClauseBreaks)) before.clear();  // only this clause
                else before.push_back(w[k]);
            }
            before = trimName(before);
            if (!before.empty()) after = Words(before.end() - 1, before.end());
        }
        if (!plausibleName(after)) continue;
        std::string& slot = hits[h].owner == Owner::Child ? out.child : out.toy;
        if (!slot.empty()) continue;  // the first claim counts
        if (hits[h].owner == Owner::Child) slot = capitalizeWords(after.front());
        else slot = capitalizeWords(join(after, 3));
    }
    return out;
}

YesNo parseYesNo(const std::string& u) {
    const Words raw = words(u);
    const Words w = dropFillers(raw);
    if (w.empty()) {
        // "хорошо" / "ладно" / "ok" on their own agree.
        for (const auto& x : raw)
            if (in(x, {"хорошо", "ладно", "ok", "okay"})) return YesNo::Yes;
        return YesNo::Unclear;
    }
    // "не знаю" / "don't know" is not a no.
    if (w.size() >= 2 && ((w[0] == "не" && w[1] == "знаю") || w[0] == "don't" || w[0] == "dont")) return YesNo::Unclear;
    // "да нет" is a no.
    if (w.size() >= 2 && w[0] == "да" && w[1] == "нет") return YesNo::No;
    // "это я", "всё так", "так и есть", "that's me", "it's me".
    const std::string all = " " + join(raw, 8) + " ";  // with fillers: "так" counts here
    for (const char* p : {" это я ", " да это я ", " все так ", " так и есть ", " все верно ", " it's me ", " that's me ",
                          " that is me ", " it is me ", " that's it ", " это оно "})
        if (all.find(p) != std::string::npos) return YesNo::Yes;
    if (in(w[0], kNo)) return YesNo::No;
    if (in(w[0], kYes)) return YesNo::Yes;
    for (const auto& x : w) {
        if (in(x, kNo)) return YesNo::No;
        if (in(x, kYes)) return YesNo::Yes;
    }
    return YesNo::Unclear;
}

std::string parseName(const std::string& u) {
    // "Меня зовут Андрюша, а тебя зовут Киса": Андрюша. A sentence only about
    // the toy's name ("А тебя зовут Киса?") names nobody here.
    const NameClaims claims = parseNameClaims(u);
    if (!claims.child.empty()) return claims.child;
    if (!claims.toy.empty()) return "";
    Words w = dropFillers(words(u));
    // A leading "нет"/"no" is a correction: "нет, Даша".
    while (!w.empty() && in(w.front(), kNo)) w.erase(w.begin());
    w = dropFillers(w);
    Words rest;
    static const std::vector<std::vector<const char*>> phrases = {
        {"зовут"}, {"имя"}, {"я"}, {"это", "я"}, {"это"}, {"name's"}, {"im"},
        {"it's"}, {"it", "is"}, {"this", "is"}, {"me"}};
    const bool lead = afterPhrase(w, phrases, rest);
    // A bare answer is a name or two, not a sentence ("Ку-ку, ты меня слышишь?").
    if (lead) w = trimName(clause(rest));
    else if (w.size() > 2) return "";
    if (!plausibleName(w)) return "";
    // One given name; keep a double name joined by a hyphen ("Анна-Мария").
    return capitalizeWords(w.front());
}

std::string parseNickname(const std::string& u) {
    // "Тебя зовут Киса, а меня зовут Андрюша": Киса. A sentence only about the
    // child's own name names no toy.
    const NameClaims claims = parseNameClaims(u);
    if (!claims.toy.empty()) return claims.toy;
    if (!claims.child.empty()) return "";
    Words w = dropFillers(words(u));
    while (!w.empty() && in(w.front(), kNo)) w.erase(w.begin());
    w = dropFillers(w);
    Words rest;
    static const std::vector<std::vector<const char*>> phrases = {
        {"будешь"}, {"назову"}, {"пусть", "будет"}, {"давай"}, {"ты"}, {"зовут"},
        {"you're"}, {"you", "are"}, {"how", "about"}, {"it's"}, {"name", "you"}};
    const bool lead = afterPhrase(w, phrases, rest);
    if (lead) w = trimName(clause(rest));
    else if (w.size() > 3) return "";
    if (!plausibleName(w)) return "";
    if (w.size() > 3) w.resize(3);
    return capitalizeWords(join(w, 3));
}

namespace {
struct NumberWord {
    const char* word;
    int value;
};
const NumberWord kNumbers[] = {
    {"ноль", 0},        {"один", 1},        {"одна", 1},       {"годик", 1},       {"два", 2},
    {"две", 2},         {"три", 3},         {"четыре", 4},     {"пять", 5},        {"шесть", 6},
    {"семь", 7},        {"восемь", 8},      {"девять", 9},     {"десять", 10},     {"одиннадцать", 11},
    {"двенадцать", 12}, {"тринадцать", 13}, {"четырнадцать", 14}, {"пятнадцать", 15}, {"полтора", 1},
    {"шестнадцать", 16}, {"семнадцать", 17}, {"восемнадцать", 18}, {"девятнадцать", 19},
    {"zero", 0},        {"one", 1},         {"two", 2},        {"three", 3},       {"four", 4},
    {"five", 5},        {"six", 6},         {"seven", 7},      {"eight", 8},       {"nine", 9},
    {"ten", 10},        {"eleven", 11},     {"twelve", 12},    {"thirteen", 13},   {"fourteen", 14},
    {"fifteen", 15},    {"sixteen", 16},    {"seventeen", 17}, {"eighteen", 18},   {"nineteen", 19}};
}  // namespace

namespace {
std::optional<int> parseAgeNumber(const std::string& u);

// "шестой год", "пошёл шестой": in the sixth year, so five.
std::optional<int> ordinalAge(const std::vector<std::string>& all) {
    static const std::pair<const char*, int> kOrdinals[] = {
        {"второй", 2},    {"третий", 3},       {"четвертый", 4}, {"пятый", 5},   {"шестой", 6},
        {"седьмой", 7},   {"восьмой", 8},      {"девятый", 9},   {"десятый", 10}, {"одиннадцатый", 11},
        {"двенадцатый", 12}, {"тринадцатый", 13}, {"четырнадцатый", 14}, {"пятнадцатый", 15}};
    for (size_t i = 0; i < all.size(); ++i)
        for (const auto& [word, n] : kOrdinals) {
            if (all[i] != word) continue;
            const bool year = i + 1 < all.size() && in(all[i + 1], {"год", "годик", "годок"});
            const bool going = i > 0 && in(all[i - 1], {"пошел", "идет", "пошла"});
            if (year || going) return n - 1;
        }
    return std::nullopt;
}
}  // namespace

std::optional<int> parseAge(const std::string& u) {
    const Words all = words(u);
    if (auto o = ordinalAge(all)) return o;
    auto n = parseAgeNumber(u);
    if (!n) return n;
    // "почти шесть", "скоро шесть", "almost six": not yet, so five. ("Шесть
    // с половиной" stays six.)
    for (size_t i = 0; i + 1 < all.size(); ++i)
        if (in(all[i], {"почти", "скоро", "almost", "nearly"})) return *n > 1 ? *n - 1 : *n;
    return n;
}

namespace {
std::optional<int> parseAgeNumber(const std::string& u) {
    // Tens first, so "сорок семь" is 47 (too old: asked again), not 7.
    static const std::pair<const char*, int> kTens[] = {
        {"двадцать", 20}, {"тридцать", 30}, {"сорок", 40}, {"пятьдесят", 50}, {"шестьдесят", 60},
        {"семьдесят", 70}, {"восемьдесят", 80}, {"девяносто", 90}, {"сто", 100}, {"twenty", 20},
        {"thirty", 30}, {"forty", 40}, {"fifty", 50}, {"sixty", 60}, {"seventy", 70}, {"eighty", 80},
        {"ninety", 90}, {"hundred", 100}};
    const Words all = words(u);
    for (size_t i = 0; i < all.size(); ++i) {
        for (const auto& [word, tens] : kTens) {
            if (all[i] != word) continue;
            int unit = 0;
            if (i + 1 < all.size())
                for (const auto& n : kNumbers)
                    if (all[i + 1] == n.word && n.value < 10) unit = n.value;
            return tens + unit;
        }
    }
    for (const auto& w : all) {
        if (!w.empty() && std::all_of(w.begin(), w.end(), [](char c) { return c >= '0' && c <= '9'; }) && w.size() <= 3)
            return std::stoi(w);
        // "5-ти", "5ть"
        if (!w.empty() && w[0] >= '0' && w[0] <= '9') {
            size_t k = 0;
            while (k < w.size() && w[k] >= '0' && w[k] <= '9') ++k;
            if (k <= 3) return std::stoi(w.substr(0, k));
        }
        for (const auto& n : kNumbers)
            if (w == n.word) return n.value;
    }
    return std::nullopt;
}
}  // namespace

std::string parseFreeAnswer(const std::string& u) {
    Words w = dropFillers(words(u));
    Words rest;
    static const std::vector<std::vector<const char*>> phrases = {
        {"мое", "любимое", "животное"}, {"любимое", "животное"}, {"это"}, {"my", "favourite", "animal", "is"},
        {"my", "favorite", "animal", "is"}, {"it's"}, {"я", "люблю"}, {"больше", "всех"}, {"люблю"}, {"мне", "нравятся"}, {"мне", "нравится"}, {"наверное"},
        {"i", "like"}, {"i", "love"}, {"i", "really", "like"}, {"my", "favourite", "is"}, {"my", "favorite", "is"},
        {"i", "think"}, {"probably"}};
    if (afterPhrase(w, phrases, rest)) w = dropFillers(rest);
    // A second pass for "я люблю больше всех котиков".
    if (afterPhrase(w, phrases, rest)) w = dropFillers(rest);
    if (w.empty()) return "";
    return join(w, 4);
}

const std::vector<Colour>& colours() {
    static const std::vector<Colour> k = {
        {"red", 0xFF3B30, "красный", "красные", "red"},
        {"orange", 0xFF9500, "оранжевый", "оранжевые", "orange"},
        {"yellow", 0xFFD60A, "жёлтый", "жёлтые", "yellow"},
        {"green", 0x34C759, "зелёный", "зелёные", "green"},
        {"lightblue", 0x5AC8FA, "голубой", "голубые", "light blue"},
        {"blue", 0x1E5BFF, "синий", "синие", "blue"},
        {"purple", 0xAF52DE, "фиолетовый", "фиолетовые", "purple"},
        {"pink", 0xFF5FA2, "розовый", "розовые", "pink"},
        {"white", 0xF2F2F2, "белый", "белые", "white"},
        {"black", 0x2A2A30, "чёрный", "чёрные", "black"},
        {"brown", 0x8B5A2B, "коричневый", "коричневые", "brown"},
        {"grey", 0x8E8E93, "серый", "серые", "grey"},
        {"gold", 0xFFC83D, "золотой", "золотые", "gold"},
        {"turquoise", 0x30D5C8, "бирюзовый", "бирюзовые", "turquoise"},
    };
    return k;
}

const Colour* findColour(const std::string& id) {
    for (const auto& c : colours())
        if (id == c.id) return &c;
    return nullptr;
}

namespace {
struct ColourWord {
    const char* stem;  // Russian stem (endings added) or an exact English word
    const char* id;
    bool russian;
};
const ColourWord kColourWords[] = {
    {"красн", "red", true},        {"оранжев", "orange", true},   {"рыж", "orange", true},
    {"желт", "yellow", true},      {"зелен", "green", true},      {"голуб", "lightblue", true},
    {"син", "blue", true},         {"фиолетов", "purple", true},  {"сиренев", "purple", true},
    {"лилов", "purple", true},     {"розов", "pink", true},       {"бел", "white", true},
    {"черн", "black", true},       {"коричнев", "brown", true},   {"сер", "grey", true},
    {"золот", "gold", true},       {"бирюзов", "turquoise", true}, {"red", "red", false},
    {"orange", "orange", false},   {"yellow", "yellow", false},   {"green", "green", false},
    {"blue", "blue", false},       {"purple", "purple", false},   {"violet", "purple", false},
    {"lilac", "purple", false},    {"pink", "pink", false},       {"white", "white", false},
    {"black", "black", false},     {"brown", "brown", false},     {"grey", "grey", false},
    {"gray", "grey", false},       {"gold", "gold", false},       {"golden", "gold", false},
    {"turquoise", "turquoise", false}, {"navy", "blue", false},
};
const char* kRuEndings[] = {"ый", "ий", "ой", "ая", "яя", "ое", "ее", "ые", "ие", "ого", "его", "ую", "юю",
                            "ым", "им", "ых", "их", "енький", "енькая", "енькое", "енькие"};

bool ruColourMatch(const std::string& word, const std::string& stem) {
    if (word.compare(0, stem.size(), stem) != 0) return false;
    const std::string ending = word.substr(stem.size());
    for (const char* e : kRuEndings)
        if (ending == e) return true;
    return false;
}
}  // namespace

const Colour* parseColour(const std::string& u) {
    const Words w = words(u);
    // English two-word colours first.
    for (size_t i = 0; i + 1 < w.size(); ++i) {
        if ((w[i] == "light" || w[i] == "sky" || w[i] == "baby") && w[i + 1] == "blue") return findColour("lightblue");
        if (w[i] == "dark" && w[i + 1] == "blue") return findColour("blue");
    }
    for (const auto& x : w) {
        for (const auto& cw : kColourWords) {
            if (cw.russian ? ruColourMatch(x, cw.stem) : x == cw.stem) return findColour(cw.id);
        }
    }
    return nullptr;
}

std::optional<Lang> detectLanguage(const std::string& u) {
    const ScriptCount n = countScripts(u);
    if (n.cyrillic >= 2 && n.latin == 0) return Lang::Ru;
    if (n.latin >= 2 && n.cyrillic == 0) return Lang::En;
    return std::nullopt;
}

bool isRestartRequest(const std::string& u) {
    const std::string k = " " + matchKey(u) + " ";
    for (const char* p : {"давай заново", "начнем заново", "начнём заново", "начать заново", "сначала", "забудь меня",
                          "познакомимся заново", "познакомиться заново", "знакомиться заново", "знакомимся заново",
                          "давай снова познакомимся", "давай опять познакомимся", "забудь все", "start over",
                          "start again", "forget me", "begin again", "forget everything", "meet again"})
        if (k.find(matchKey(p)) != std::string::npos) return true;
    return false;
}

std::optional<Lang> languageRequest(const std::string& u) {
    const std::string k = matchKey(u);
    for (const char* p : {"по-английски", "по английски", "на английском", "in english", "speak english"})
        if (k.find(matchKey(p)) != std::string::npos) return Lang::En;
    for (const char* p : {"по-русски", "по русски", "на русском", "in russian", "speak russian"})
        if (k.find(matchKey(p)) != std::string::npos) return Lang::Ru;
    return std::nullopt;
}

const char* ruYears(int n) {
    const int a = n % 100, b = n % 10;
    if (a >= 11 && a <= 14) return "лет";
    if (b == 1) return "год";
    if (b >= 2 && b <= 4) return "года";
    return "лет";
}

}  // namespace toy::brain
