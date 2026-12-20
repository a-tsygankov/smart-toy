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
                                                  "okay", "ok", "правда", "даа", "дааа", "именно", "разумеется",
                                                  "естественно", "exactly", "absolutely", "definitely", "yea",
                                                  "ya", "yah", "mhm", "mhmm", "uh-huh", "mm-hm", "mm-hmm", "aha"};
// Agreeing with a name the toy offers ("Киса, правильно?" - "хорошо!"). Not
// refused as names (a toy may be called "Супер").
const std::initializer_list<const char*> kApprove = {
    "хорошо", "ладно", "давай", "согласен", "согласна", "отлично", "супер", "класс", "здорово", "нравится",
    "good", "great", "cool", "fine", "perfect", "alright", "nice", "awesome"};
const std::initializer_list<const char*> kNo = {"нет", "неа", "не", "неправильно", "неверно", "no", "nope", "nah",
                                                 "wrong", "not", "нееет", "неет", "неправда", "ошибка",
                                                 "incorrect", "нету", "ошибся", "ошиблась", "перепутал",
                                                 "перепутала", "перепутал"};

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
    Words w = words(u);
    // "да-да", "ага-ага": the first half says it.
    for (auto& x : w) {
        const size_t dash = x.find('-');
        if (dash != std::string::npos && dash > 0) {
            const std::string head = x.substr(0, dash);
            if (in(head, kYes) || in(head, kNo)) x = head;
        }
    }
    const std::string k = " " + join(w, w.size()) + " ";
    // Approvals like "хорошо" or "okay" are fillers elsewhere; here they count.
    while (!w.empty() && in(w.front(), kFillers) && !in(w.front(), kApprove) && !in(w.front(), kYes))
        w.erase(w.begin());
    if (w.empty()) return YesNo::Unclear;
    auto has = [&](std::initializer_list<const char*> phrases) {
        for (const char* p : phrases)
            if (k.find(std::string(" ") + p + " ") != std::string::npos) return true;
        return false;
    };
    // "не знаю" / "don't know" is not a no.
    if (has({"не знаю", "не уверен", "не уверена", "don't know", "dont know", "not sure", "no idea"}))
        return YesNo::Unclear;
    if (has({"да нет", "не так", "это не я", "не меня", "не мое", "not me", "not my", "that's not", "thats not", "not right",
             "not it"}))
        return YesNo::No;
    if (has({"так и есть", "это я", "меня так зовут", "так зовут", "так меня зовут", "мое имя", "все так",
             "that's me", "thats me", "it's me", "that's my name", "thats my name", "of course", "you got it",
             "got it right", "uh huh", "sounds good"}))
        return YesNo::Yes;
    if (in(w[0], kNo)) return YesNo::No;
    if (in(w[0], kYes) || in(w[0], kApprove)) return YesNo::Yes;
    for (const auto& x : w) {
        if (in(x, kNo)) return YesNo::No;
        if (in(x, kYes) || in(x, kApprove)) return YesNo::Yes;
    }
    return YesNo::Unclear;
}

namespace {

// Who a name in the child's words belongs to.
enum class Role : uint8_t { Neutral, Child, Toy };

struct Marker {
    std::vector<const char*> words;
    Role role;
    bool weak = false;  // "я", "I'm": a name when asked, never a correction
};

// Phrases that introduce a name. "меня зовут X" names the child, "тебя зовут Y"
// the toy; "зовут X" or "это X" names whoever was asked about. A run of
// markers next to each other ("я назову тебя", "это я") takes the role of its
// last child or toy marker.
const std::vector<Marker>& markers() {
    static const std::vector<Marker> k = {
        // The child.
        {{"меня", "зовут"}, Role::Child}, {{"меня", "звать"}, Role::Child}, {{"мое", "имя"}, Role::Child},
        {{"меня"}, Role::Child}, {{"я"}, Role::Child, true}, {{"зови", "меня"}, Role::Child},
        {{"my", "name", "is"}, Role::Child}, {{"my", "name's"}, Role::Child}, {{"my", "name"}, Role::Child},
        {{"i'm"}, Role::Child, true}, {{"im"}, Role::Child, true}, {{"i", "am"}, Role::Child, true}, {{"call", "me"}, Role::Child},
        {{"me"}, Role::Child, true},
        // The toy.
        {{"тебя", "будут", "звать"}, Role::Toy}, {{"тебя", "будет", "звать"}, Role::Toy}, {{"тебя", "зовут"}, Role::Toy},
        {{"тебя"}, Role::Toy}, {{"звать", "тебя"}, Role::Toy}, {{"ты"}, Role::Toy}, {{"будешь"}, Role::Toy}, {{"назову"}, Role::Toy},
        {{"назовем"}, Role::Toy}, {{"называть"}, Role::Toy}, {{"звать"}, Role::Toy}, {{"твое", "имя"}, Role::Toy},
        {{"your", "name", "is"}, Role::Toy}, {{"your", "name's"}, Role::Toy}, {{"your", "name"}, Role::Toy},
        {{"yours", "is"}, Role::Toy}, {{"yours"}, Role::Toy}, {{"i'll", "call", "you"}, Role::Toy},
        {{"i", "will", "call", "you"}, Role::Toy}, {{"let's", "call", "you"}, Role::Toy},
        {{"lets", "call", "you"}, Role::Toy}, {{"call", "you"}, Role::Toy}, {{"name", "you"}, Role::Toy},
        {{"you're"}, Role::Toy}, {{"youre"}, Role::Toy}, {{"you", "are"}, Role::Toy}, {{"назвать"}, Role::Toy},
        {{"назови"}, Role::Toy},
        // Whoever was asked about.
        {{"зовут"}, Role::Neutral}, {{"имя"}, Role::Neutral}, {{"это"}, Role::Neutral}, {{"пусть", "будет"}, Role::Neutral},
        {{"давай"}, Role::Neutral}, {{"name's"}, Role::Neutral}, {{"name", "is"}, Role::Neutral},
        {{"it's"}, Role::Neutral}, {{"it", "is"}, Role::Neutral}, {{"this", "is"}, Role::Neutral},
        {{"how", "about"}, Role::Neutral}};
    return k;
}

// Words that end a name: "Андрюша, а тебя ...", "Sam and ...".
const std::initializer_list<const char*> kJoiners = {"а", "и", "но", "или", "and", "but", "or"};

// Never a name: interjections, greetings, pronouns, question words, the words
// of "I don't know" and "we will call". "Ку-ку" is checked by shape as well.
const std::initializer_list<const char*> kNotNames = {
    "ку", "ку-ку", "привет", "приветик", "здравствуй", "здравствуйте", "пока", "ой", "ай", "ох", "ах", "эй", "ура",
    "ха", "хи", "хм", "ого", "вау", "фу", "бу", "алло", "ау", "ну", "вот", "э", "эм", "мм", "ммм", "ага", "угу",
    "мяу", "гав", "кукареку", "пип", "я", "ты", "он", "она", "мы", "вы", "они", "меня", "тебя", "мне", "тебе",
    "мой", "моя", "твой", "твоя", "кто", "что", "как", "где", "зачем", "почему", "когда", "какой", "какая",
    "не", "знаю", "хочу", "буду", "будем", "будет", "будешь", "сам", "сама", "тоже", "тут", "здесь", "там",
    "зовут", "звать", "имя", "это", "так", "просто", "сейчас", "потом",
    "peekaboo", "boo", "hi", "hello", "hey", "bye", "goodbye", "wow", "yay", "haha", "hmm", "oops", "ouch", "um",
    "uh", "oh", "ah", "huh", "i", "you", "he", "she", "we", "they", "me", "my", "your", "who", "what", "how",
    "where", "why", "when", "which", "don't", "dont", "know", "not", "want", "will", "is", "it", "this", "that",
    "the", "a", "an", "name", "called", "just", "too", "what's", "whats", "that's", "thats", "it's", "its", "есть"};

// "Ку-ку", "ха-ха", "ля-ля": the same short sound twice is play, not a name.
bool isReduplicated(const std::string& w) {
    const size_t dash = w.find('-');
    if (dash == std::string::npos) return false;
    const std::string a = w.substr(0, dash), b = w.substr(dash + 1);
    return a == b && toU32(a).size() <= 3;
}

// "слышишь", "знаешь": a verb said to the toy, not a name.
bool isYouVerb(const std::string& w) {
    const std::u32string u = toU32(w);
    if (u.size() < 4) return false;
    const std::u32string end = u.substr(u.size() - 3);
    return end == U"ешь" || end == U"ишь" || end == U"ёшь";
}

bool notAName(const std::string& w) { return in(w, kNotNames) || isReduplicated(w) || isYouVerb(w); }

struct NameSpan {
    Role role;
    bool weak;
    Words words;
};

// Splits the words into the names they introduce, each with its role. Words
// before the first marker are a Neutral span ("Маша, а тебя как зовут?").
std::vector<NameSpan> nameSpans(const Words& w) {
    std::vector<NameSpan> spans;
    NameSpan cur{Role::Neutral, false, {}};
    bool inMarkerRun = false;
    for (size_t i = 0; i < w.size();) {
        // The longest marker starting here.
        const Marker* best = nullptr;
        for (const auto& m : markers()) {
            if (i + m.words.size() > w.size()) continue;
            bool match = true;
            for (size_t k = 0; k < m.words.size() && match; ++k)
                if (w[i + k] != m.words[k]) match = false;
            if (match && (!best || m.words.size() > best->words.size())) best = &m;
        }
        if (best) {
            if (!inMarkerRun) {
                spans.push_back(std::move(cur));
                cur = {best->role, best->weak, {}};
            } else if (best->role != Role::Neutral) {
                cur.role = best->role;
                cur.weak = best->weak;
            }
            inMarkerRun = true;
            i += best->words.size();
            continue;
        }
        inMarkerRun = false;
        cur.words.push_back(w[i]);
        ++i;
    }
    spans.push_back(std::move(cur));
    // "Андрюша меня зовут": a name right before its phrase, with nothing after
    // the phrase, is that phrase's. Not across a joiner ("Маша, а тебя?").
    for (size_t k = 1; k < spans.size(); ++k) {
        NameSpan& prev = spans[k - 1];
        NameSpan& s = spans[k];
        if (s.role == Role::Neutral || !dropFillers(s.words).empty() || prev.role != Role::Neutral) continue;
        const Words p = dropFillers(prev.words);
        if (p.empty() || in(prev.words.back(), kJoiners) ||
            std::any_of(p.begin(), p.end(), [](const std::string& x) { return notAName(x); }))
            continue;
        s.words = p;
        prev.words.clear();
    }
    // Each span keeps only the name: no fillers or "нет" before it, nothing
    // after a joiner or a yes/no ("Маша, правильно", "Киса, да").
    for (auto& s : spans) {
        Words x = dropFillers(s.words);
        while (!x.empty() && (in(x.front(), kNo) || in(x.front(), kYes) || in(x.front(), kJoiners)))
            x = dropFillers(Words(x.begin() + 1, x.end()));
        for (size_t k = 1; k < x.size(); ++k)
            if (in(x[k], kJoiners) || in(x[k], kYes) || in(x[k], kNo) || in(x[k], {"все", "так"})) {
                x.resize(k);
                break;
            }
        s.words = dropFillers(x);
    }
    return spans;
}

bool usableName(const Words& w) { return plausibleName(w) && !notAName(w.front()); }

// The name for `role`: the last usable span of that role, else the last usable
// Neutral one. A span of the other role never counts: "меня зовут Андрюша"
// gives no name for the toy.
Words nameFor(const std::vector<NameSpan>& spans, Role role) {
    const Words* neutral = nullptr;
    const Words* own = nullptr;
    for (const auto& s : spans) {
        if (!usableName(s.words)) continue;
        if (s.role == role) own = &s.words;
        if (s.role == Role::Neutral) neutral = &s.words;
    }
    return own ? *own : neutral ? *neutral : Words{};
}

// Up to three words ("Мистер Пух"), stopping at one that is not a name.
std::string nickname(const Words& w) {
    Words name;
    for (const auto& x : w) {
        if (name.size() == 3 || notAName(x)) break;
        name.push_back(x);
    }
    return capitalizeWords(join(name, 3));
}

}  // namespace

std::string parseName(const std::string& u) {
    const Words w = nameFor(nameSpans(words(u)), Role::Child);
    // One given name; keep a double name joined by a hyphen ("Анна-Мария").
    return w.empty() ? "" : capitalizeWords(w.front());
}

std::string parseNickname(const std::string& u) { return nickname(nameFor(nameSpans(words(u)), Role::Toy)); }

NameClaims parseNameClaims(const std::string& u) {
    NameClaims c;
    for (const auto& s : nameSpans(words(u))) {
        if (!usableName(s.words) || s.weak) continue;
        if (s.role == Role::Child && c.child.empty()) c.child = capitalizeWords(s.words.front());
        if (s.role == Role::Toy && c.toy.empty()) c.toy = nickname(s.words);
    }
    return c;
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
    {"fifteen", 15},    {"sixteen", 16},    {"seventeen", 17}, {"eighteen", 18},   {"nineteen", 19},
    // "мне скоро шести", "до пяти лет": other cases.
    {"одного", 1},      {"двух", 2},        {"трех", 3},       {"четырех", 4},     {"пяти", 5},
    {"шести", 6},       {"семи", 7},        {"восьми", 8},     {"девяти", 9},      {"десяти", 10}};

// "мне пятый год", "пошёл шестой": the year being lived, so one less.
const NumberWord kOrdinals[] = {
    {"второй", 2}, {"третий", 3}, {"четвертый", 4}, {"пятый", 5}, {"шестой", 6}, {"седьмой", 7},
    {"восьмой", 8}, {"девятый", 9}, {"десятый", 10}, {"одиннадцатый", 11}};

// "почти шесть", "скоро будет шесть", "almost six": not yet, so one less.
bool almostBefore(const std::vector<std::string>& w, size_t i) {
    for (size_t back = 1; back <= 2 && back <= i; ++back)
        if (in(w[i - back], {"почти", "скоро", "almost", "nearly"})) return true;
    return false;
}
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
    for (size_t i = 0; i < all.size(); ++i) {
        const std::string& w = all[i];
        std::optional<int> n;
        // "5", "5-ти", "5ть"
        if (!w.empty() && w[0] >= '0' && w[0] <= '9') {
            size_t k = 0;
            while (k < w.size() && w[k] >= '0' && w[k] <= '9') ++k;
            if (k <= 3) n = std::stoi(w.substr(0, k));
        }
        for (const auto& x : kNumbers)
            if (!n && w == x.word) n = x.value;
        for (const auto& x : kOrdinals)
            if (!n && w == x.word) return x.value - 1;
        if (!n) continue;
        if (*n > 1 && almostBefore(all, i)) return *n - 1;
        return n;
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
