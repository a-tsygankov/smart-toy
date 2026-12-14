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

const std::initializer_list<const char*> kYes = {"да", "ага", "угу", "конечно", "правильно", "верно", "точно", "yes",
                                                  "yeah", "yep", "yup", "sure", "right", "correct", "true", "ок",
                                                  "okay", "ok", "правда", "даа", "дааа"};
const std::initializer_list<const char*> kNo = {"нет", "неа", "не", "неправильно", "неверно", "no", "nope", "nah",
                                                 "wrong", "not", "нееет", "неет"};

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
        if (isNumberish(x) || in(x, kYes) || in(x, kNo)) return false;
        if (toU32(x).size() > 20) return false;
    }
    return true;
}

}  // namespace

YesNo parseYesNo(const std::string& u) {
    const Words w = dropFillers(words(u));
    if (w.empty()) return YesNo::Unclear;
    // "не знаю" / "don't know" is not a no.
    if (w.size() >= 2 && ((w[0] == "не" && w[1] == "знаю") || w[0] == "don't" || w[0] == "dont")) return YesNo::Unclear;
    if (in(w[0], kNo)) return YesNo::No;
    if (in(w[0], kYes)) return YesNo::Yes;
    for (const auto& x : w) {
        if (in(x, kNo)) return YesNo::No;
        if (in(x, kYes)) return YesNo::Yes;
    }
    return YesNo::Unclear;
}

std::string parseName(const std::string& u) {
    Words w = dropFillers(words(u));
    // A leading "нет"/"no" is a correction: "нет, Даша".
    while (!w.empty() && in(w.front(), kNo)) w.erase(w.begin());
    w = dropFillers(w);
    Words rest;
    static const std::vector<std::vector<const char*>> phrases = {
        {"меня", "зовут"}, {"зовут"}, {"мое", "имя"}, {"моё", "имя"}, {"имя"}, {"я"}, {"это", "я"}, {"это"},
        {"my", "name", "is"}, {"my", "name's"}, {"name's"}, {"i'm"}, {"im"}, {"i", "am"}, {"call", "me"},
        {"it's"}, {"it", "is"}, {"this", "is"}, {"me"}};
    if (afterPhrase(w, phrases, rest)) w = dropFillers(rest);
    if (!plausibleName(w)) return "";
    // One given name; keep a double name joined by a hyphen ("Анна-Мария").
    return capitalizeWords(w.front());
}

std::string parseNickname(const std::string& u) {
    Words w = dropFillers(words(u));
    while (!w.empty() && in(w.front(), kNo)) w.erase(w.begin());
    w = dropFillers(w);
    Words rest;
    static const std::vector<std::vector<const char*>> phrases = {
        {"тебя", "будут", "звать"}, {"тебя", "будет", "звать"}, {"тебя", "зовут"}, {"будешь"}, {"назову", "тебя"},
        {"назову"}, {"назовем", "тебя"}, {"назовём", "тебя"}, {"пусть", "будет"}, {"давай"}, {"ты"},
        {"твое", "имя"}, {"твоё", "имя"}, {"зовут"}, {"your", "name", "is"}, {"your", "name's"}, {"i'll", "call", "you"},
        {"i", "will", "call", "you"}, {"let's", "call", "you"}, {"lets", "call", "you"}, {"call", "you"},
        {"you're"}, {"you", "are"}, {"how", "about"}, {"it's"}, {"name", "you"}};
    if (afterPhrase(w, phrases, rest)) w = dropFillers(rest);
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

std::optional<int> parseAge(const std::string& u) {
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
    for (const char* p : {"давай заново", "начнем заново", "начнём заново", "сначала", "забудь меня", "start over",
                          "start again", "forget me", "begin again"})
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
