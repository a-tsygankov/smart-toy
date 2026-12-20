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
    "so", "oh", "hi", "hello", "hey", "ok", "okay", "ладно", "хорошо", "хм", "хмм", "hmm", "hm", "like"};

const std::initializer_list<const char*> kYes = {"да", "ага", "угу", "конечно", "правильно", "верно", "точно", "yes",
                                                  "yeah", "yep", "yup", "sure", "right", "correct", "true", "ок",
                                                  "okay", "ok", "правда", "даа", "дааа", "именно", "разумеется",
                                                  "естественно", "exactly", "absolutely", "definitely", "yea",
                                                  "ya", "yah", "mhm", "mhmm", "uh-huh", "mm-hm", "mm-hmm", "aha", "угадал",
                                                  "угадала", "угадали"};
// Agreeing with a name the toy offers ("Киса, правильно?" - "хорошо!"). Not
// refused as names (a toy may be called "Супер").
const std::initializer_list<const char*> kApprove = {
    "хорошо", "ладно", "давай", "согласен", "согласна", "отлично", "супер", "класс", "здорово", "нравится",
    "good", "great", "cool", "fine", "perfect", "alright", "nice", "awesome", "молодец", "умница"};
const std::initializer_list<const char*> kNo = {"нет", "неа", "не", "неправильно", "неверно", "no", "nope", "nah",
                                                 "wrong", "not", "нееет", "неет", "неправда", "ошибка",
                                                 "incorrect", "нету", "ошибся", "ошиблась", "перепутал",
                                                 "перепутала", "nuh", "nuh-uh", "naw"};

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
        {{"me"}, Role::Child, true}, {{"i", "am", "called"}, Role::Child}, {{"i'm", "called"}, Role::Child},
        {{"меня", "называют"}, Role::Child}, {{"people", "call", "me"}, Role::Child},
        // The toy.
        {{"тебя", "будут", "звать"}, Role::Toy}, {{"тебя", "будет", "звать"}, Role::Toy}, {{"тебя", "зовут"}, Role::Toy},
        {{"тебя"}, Role::Toy}, {{"звать", "тебя"}, Role::Toy}, {{"ты"}, Role::Toy}, {{"будешь"}, Role::Toy}, {{"назову"}, Role::Toy},
        {{"назовем"}, Role::Toy}, {{"называть"}, Role::Toy}, {{"звать"}, Role::Toy}, {{"твое", "имя"}, Role::Toy},
        {{"your", "name", "is"}, Role::Toy}, {{"your", "name's"}, Role::Toy}, {{"your", "name"}, Role::Toy},
        {{"yours", "is"}, Role::Toy}, {{"yours"}, Role::Toy}, {{"i'll", "call", "you"}, Role::Toy},
        {{"i", "will", "call", "you"}, Role::Toy}, {{"let's", "call", "you"}, Role::Toy},
        {{"lets", "call", "you"}, Role::Toy}, {{"call", "you"}, Role::Toy}, {{"name", "you"}, Role::Toy},
        {{"you're"}, Role::Toy}, {{"youre"}, Role::Toy}, {{"you", "are"}, Role::Toy}, {{"назвать"}, Role::Toy},
        {{"назови"}, Role::Toy}, {{"you", "can", "be"}, Role::Toy}, {{"you", "could", "be"}, Role::Toy},
        {{"you", "will", "be"}, Role::Toy}, {{"you'll", "be"}, Role::Toy}, {{"you", "should", "be"}, Role::Toy},
        {{"можешь", "быть"}, Role::Toy}, {{"будь"}, Role::Toy},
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
    "the", "a", "an", "name", "called", "just", "too", "what's", "whats", "that's", "thats", "it's", "its", "есть",
    // Words a child says around a name, never the name (ADR 0006 probe).
    "скажу", "короче", "типа", "сказала", "сказал", "говорю", "почти", "девочка", "мальчик", "молодец",
    "угадал", "угадала", "мама", "папа", "бабушка", "дедушка", "пусть", "может", "быть", "наверное", "секрет",
    "игрушка", "правильно", "верно", "girl", "boy", "mom", "mommy", "dad", "daddy", "maybe", "perhaps",
    "probably", "telling", "tell", "kind", "sort", "of", "nuh", "should", "be", "can", "could", "secret", "toy",
    "right", "dunno", "named", "like", "as", "knows", "everyone", "everybody"};

// Said before a name and dropped from it: "я девочка Маша", "нет, я сказала
// Даша", "почти, Маруся", "maybe Fluffy", "your name should be Max".
const std::initializer_list<const char*> kLeadNoise = {
    "девочка", "мальчик", "короче", "типа", "сказала", "сказал", "говорю", "почти", "просто", "вот", "может",
    "быть", "наверное", "пусть", "girl", "boy", "just", "called", "said", "kind", "sort", "of", "maybe", "perhaps",
    "probably", "should", "be", "can", "could", "named", "um", "uh", "like", "as"};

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

// "правильно-правильно", "да-да": a yes or no said twice.
bool isDashedYesNo(const std::string& w) {
    const size_t dash = w.find('-');
    if (dash == std::string::npos || dash == 0) return false;
    const std::string head = w.substr(0, dash);
    return in(head, kYes) || in(head, kNo) || in(head, kApprove);
}

bool isNumberWord(const std::string& w) { return parseAge(w).has_value(); }

bool notAName(const std::string& w) {
    return in(w, kNotNames) || isReduplicated(w) || isYouVerb(w) || isDashedYesNo(w) || isNumberWord(w);
}

// "sam's" -> "sam".
std::string dropPossessive(const std::string& w) {
    if (w.size() > 3 && w.compare(w.size() - 2, 2, "'s") == 0) return w.substr(0, w.size() - 2);
    return w;
}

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
        while (!x.empty() &&
               (in(x.front(), kNo) || in(x.front(), kYes) || in(x.front(), kJoiners) || in(x.front(), kLeadNoise)))
            x = dropFillers(Words(x.begin() + 1, x.end()));
        for (auto& word : x) word = dropPossessive(word);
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
    for (auto& x : name) x = nominative(x);
    return capitalizeWords(join(name, 3));
}

}  // namespace

std::string parseName(const std::string& u) {
    const Words w = nameFor(nameSpans(words(u)), Role::Child);
    // One given name; keep a double name joined by a hyphen ("Анна-Мария").
    return w.empty() ? "" : capitalizeWords(nominative(w.front()));
}

std::string parseNickname(const std::string& u) { return nickname(nameFor(nameSpans(words(u)), Role::Toy)); }

NameClaims parseNameClaims(const std::string& u) {
    NameClaims c;
    for (const auto& s : nameSpans(words(u))) {
        if (!usableName(s.words) || s.weak) continue;
        if (s.role == Role::Child && c.child.empty()) c.child = capitalizeWords(nominative(s.words.front()));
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
        if (in(w[i - back], {"почти", "скоро", "almost", "nearly", "буду", "будет", "will", "i'll", "gonna"}))
            return true;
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
    // Each number with its value now; one next to "мне", "лет", "years" or
    // "I'm" wins ("у меня два брата и мне пять" is 5).
    auto anchored = [&all](size_t i) {
        if (i > 0 && in(all[i - 1], {"мне", "уже", "исполнилось", "i'm", "im", "am", "turned", "age", "aged"}))
            return true;
        return i + 1 < all.size() &&
               in(all[i + 1], {"лет", "год", "года", "годик", "годика", "годиков", "годков", "years", "year", "old",
                               "yrs"});
    };
    std::optional<int> first;
    for (size_t i = 0; i < all.size(); ++i) {
        const std::string& w = all[i];
        std::optional<int> n;
        bool ordinal = false;
        // "5", "5-ти", "5ть"
        if (!w.empty() && w[0] >= '0' && w[0] <= '9') {
            size_t k = 0;
            while (k < w.size() && w[k] >= '0' && w[k] <= '9') ++k;
            if (k <= 3) n = std::stoi(w.substr(0, k));
        }
        for (const auto& x : kNumbers)
            if (!n && w == x.word) n = x.value;
        for (const auto& x : kOrdinals)
            if (!n && w == x.word) {
                n = x.value - 1;
                ordinal = true;
            }
        if (!n) continue;
        if (!ordinal && *n > 1 && almostBefore(all, i)) n = *n - 1;
        if (anchored(i) || ordinal) return n;
        if (!first) first = n;
    }
    if (first) return first;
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

namespace {
// Things a child names instead of a colour (used only when no colour word was
// said): "как небо", "the colour of grass".
struct ColourThing {
    const char* word;
    const char* id;
};
const ColourThing kColourThings[] = {
    {"небо", "lightblue"},   {"неба", "lightblue"}, {"небу", "lightblue"},  {"sky", "lightblue"},
    {"трава", "green"},      {"травы", "green"},    {"травка", "green"},    {"grass", "green"},
    {"листья", "green"},     {"leaves", "green"},   {"солнце", "yellow"},   {"солнышко", "yellow"},
    {"солнца", "yellow"},    {"sun", "yellow"},     {"банан", "yellow"},    {"banana", "yellow"},
    {"море", "blue"},        {"моря", "blue"},      {"sea", "blue"},        {"ocean", "blue"},
    {"снег", "white"},       {"снега", "white"},    {"snow", "white"},      {"огонь", "red"},
    {"fire", "red"},         {"клубника", "red"},   {"strawberry", "red"},  {"ночь", "black"},
    {"night", "black"},      {"шоколад", "brown"},  {"chocolate", "brown"}, {"апельсин", "orange"},
    {"морковка", "orange"},  {"carrot", "orange"},  {"magenta", "pink"},    {"fuchsia", "pink"},
    {"silver", "grey"},      {"cyan", "turquoise"}, {"aqua", "turquoise"},  {"lavender", "purple"},
};
const char* kRuOnlyColourStems[][2] = {{"малинов", "pink"}, {"серебрян", "grey"}, {"небесн", "lightblue"},
                                       {"изумрудн", "green"}, {"лимонн", "yellow"}, {"алый", "red"}};

// A colour word said after "не" / "not" / "no" ("не красный, а синий").
bool negatedAt(const Words& w, size_t i) {
    return (i > 0 && in(w[i - 1], {"не", "not", "no"})) || (i > 1 && in(w[i - 2], {"не", "not"}));
}

const Colour* colourWordAt(const Words& w, size_t i) {
    const std::string& x = w[i];
    for (const auto& cw : kColourWords)
        if (cw.russian ? ruColourMatch(x, cw.stem) : x == cw.stem) return findColour(cw.id);
    for (const auto& st : kRuOnlyColourStems)
        if (x.compare(0, std::string(st[0]).size(), st[0]) == 0) return findColour(st[1]);
    return nullptr;
}
}  // namespace

const Colour* parseColour(const std::string& u) {
    const Words w = words(u);
    // English two-word colours first.
    for (size_t i = 0; i + 1 < w.size(); ++i) {
        if (negatedAt(w, i)) continue;
        if ((w[i] == "light" || w[i] == "sky" || w[i] == "baby") && w[i + 1] == "blue") return findColour("lightblue");
        if (w[i] == "dark" && w[i + 1] == "blue") return findColour("blue");
    }
    const Colour* negated = nullptr;
    for (size_t i = 0; i < w.size(); ++i) {
        const Colour* c = colourWordAt(w, i);
        if (!c) continue;
        if (!negatedAt(w, i)) return c;
        if (!negated) negated = c;
    }
    if (negated) return nullptr;  // only "не красный": not an answer
    for (const auto& x : w)
        for (const auto& t : kColourThings)
            if (x == t.word) return findColour(t.id);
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

namespace {
bool hasPhrase(const std::string& u, std::initializer_list<const char*> phrases) {
    const std::string k = " " + join(words(u), 64) + " ";
    for (const char* p : phrases)
        if (k.find(" " + matchKey(p) + " ") != std::string::npos) return true;
    return false;
}
}  // namespace

const char* toString(Certainty c) {
    switch (c) {
        case Certainty::None: return "none";
        case Certainty::Guess: return "guess";
        case Certainty::Sure: return "sure";
    }
    return "?";
}

bool explainedBy(const std::string& u, const std::string& answer, std::initializer_list<const char*> extra) {
    const Words a = words(answer);
    for (const auto& w : words(u)) {
        if (std::find(a.begin(), a.end(), w) != a.end()) continue;
        if (in(w, kFillers) || in(w, kYes) || in(w, kNo) || in(w, kApprove) || in(w, kJoiners) || in(w, extra)) continue;
        bool marker = false;
        for (const auto& m : markers())
            for (const char* mw : m.words) marker = marker || w == mw;
        if (marker) continue;
        return false;
    }
    return true;
}

bool isQuestionBack(const std::string& u) {
    if (hasPhrase(u, {"а тебя", "а у тебя", "а ты", "а тебе", "а твой", "а твое", "а твоя", "кто ты", "ты кто",
                      "как тебя зовут", "сколько тебе", "what's yours", "whats yours", "what about you", "and you",
                      "who are you", "how about you", "what's your", "whats your", "how old are you", "and yours"}))
        return true;
    const Words w = words(u);
    return u.find('?') != std::string::npos && !w.empty() &&
           in(w.front(), {"а", "кто", "что", "как", "где", "почему", "зачем", "какой", "какая", "какое", "сколько",
                          "what", "who", "how", "where", "why", "which", "do", "are", "can", "is"});
}

bool isNonAnswer(const std::string& u) {
    const Words w = dropFillers(words(u));
    if (w.empty()) return false;
    if (w.size() == 1 && in(w.front(), {"секрет", "secret", "dunno", "никакой", "никакое", "никакая", "nothing",
                                         "none", "nobody"}))
        return true;
    return hasPhrase(u, {"не знаю", "не скажу", "не хочу говорить", "не буду говорить", "это секрет", "не помню",
                         "не могу", "don't know", "dont know", "do not know", "not telling", "won't tell",
                         "wont tell", "not gonna tell", "no idea", "it's a secret", "its a secret",
                         "don't remember", "dont remember", "i don't have", "i dont have", "у меня нет"});
}

bool asksToyToChoose(const std::string& u) {
    return hasPhrase(u, {"придумай сам", "придумай сама", "сам придумай", "сама придумай", "придумай ты",
                         "ты придумай", "выбери сам", "выбери сама", "сам выбери", "ты выбери", "не могу придумать",
                         "не знаю", "you choose", "you pick", "you decide", "you think of", "you name yourself",
                         "don't know", "dont know", "no idea", "dunno", "can't think", "cant think"});
}

bool isNeed(const std::string& u) {
    return hasPhrase(u, {"туалет", "в туалет", "пописать", "покакать", "писать хочу", "хочу писать", "хочу пить",
                         "хочу кушать", "хочу есть", "хочу спать", "toilet", "potty", "bathroom", "pee", "need to go",
                         "i'm hungry", "im hungry", "i'm thirsty", "im thirsty", "i'm sleepy", "im sleepy"});
}

std::string parseAnimal(const std::string& u) {
    if (isNonAnswer(u) || isNeed(u) || isQuestionBack(u)) return "";
    Words w = dropFillers(words(u));
    if (w.size() == 1 && in(w.front(), {"всех", "все", "всё", "everything", "everyone", "all"})) return "";
    if (hasPhrase(u, {"всех люблю", "люблю всех", "all of them", "i love all", "i like all", "all animals"})) return "";
    Words rest;
    static const std::vector<std::vector<const char*>> phrases = {
        {"мое", "любимое", "животное"}, {"любимое", "животное"}, {"это"}, {"my", "favourite", "animal", "is"},
        {"my", "favorite", "animal", "is"}, {"it's"}, {"я", "люблю"}, {"больше", "всех"}, {"люблю"},
        {"мне", "нравятся"}, {"мне", "нравится"}, {"наверное"}, {"наверно"}, {"может", "быть"}, {"i", "like"},
        {"i", "love"}, {"i", "really", "like"}, {"my", "favourite", "is"}, {"my", "favorite", "is"}, {"i", "think"},
        {"probably"}, {"maybe"}, {"у", "меня", "есть"}, {"у", "меня", "дома", "есть"}, {"дома", "есть"},
        {"i", "have", "a"}, {"i", "have", "an"}, {"i", "have"}, {"we", "have", "a"}, {"we", "have"}};
    for (int pass = 0; pass < 3 && afterPhrase(w, phrases, rest); ++pass) w = dropFillers(rest);
    // "собака Шарик", "a cat named Tom", "лиса, а может волк": the first animal.
    for (size_t k = 1; k < w.size(); ++k)
        if (in(w[k], {"а", "или", "но", "or", "but", "named", "called", "по", "которую", "который", "которого",
                      "зовут", "maybe", "может"})) {
            w.resize(k);
            break;
        }
    while (!w.empty() && in(w.front(), {"a", "an", "the", "one"})) w.erase(w.begin());
    w = dropFillers(w);
    if (w.empty()) return "";
    // A pet with its name ("собака Шарик"): the name is not the animal. Only
    // after "у меня есть" / "I have": a pet name is capitalised in the transcript.
    if (w.size() == 2 && hasPhrase(u, {"у меня", "дома", "i have", "we have"})) w.resize(1);
    return join(w, 4);
}

Certainty ageCertainty(const std::string& u) {
    const auto age = parseAge(u);
    if (!age) return Certainty::None;
    static const char* const kAgeWords[] = {"мне", "уже", "лет", "год", "года", "годик", "годика", "годиков", "с",
                                            "половиной", "years", "year", "old", "i'm", "im", "i", "am", "and",
                                            "a", "half", "почти", "скоро", "будет", "almost", "nearly", "turned",
                                            "just", "only", "всего", "исполнилось", "целых"};
    for (const auto& w : words(u)) {
        if (isNumberish(w) || isNumberWord(w) || in(w, kFillers) || in(w, kYes)) continue;
        if (std::find_if(std::begin(kAgeWords), std::end(kAgeWords), [&w](const char* x) { return w == x; }) ==
            std::end(kAgeWords))
            return Certainty::Guess;
    }
    return Certainty::Sure;
}

Certainty colourCertainty(const std::string& u) {
    const Colour* c = parseColour(u);
    if (!c) return Certainty::None;
    const Words w = words(u);
    int found = 0;
    for (size_t i = 0; i < w.size(); ++i) {
        if (colourWordAt(w, i)) ++found;
        else if (!in(w[i], {"мой", "моя", "мое", "любимый", "цвет", "это", "я", "люблю", "мне", "нравится", "my",
                            "favourite", "favorite", "colour", "color", "is", "it's", "i", "like", "love", "light",
                            "dark", "sky", "baby", "самый", "very"}) &&
                 !in(w[i], kFillers) && !in(w[i], kYes))
            return Certainty::Guess;  // "как небо", "не красный, а синий", "sparkly pink"
    }
    return found == 1 ? Certainty::Sure : Certainty::Guess;
}

Certainty animalCertainty(const std::string& u) {
    const std::string a = parseAnimal(u);
    if (a.empty()) return Certainty::None;
    if (words(a).size() > 2 || words(u).size() > 5 || hasPhrase(u, {"а может", "или", "or", "maybe", "может"}))
        return Certainty::Guess;
    if (hasPhrase(u, {"у меня есть", "у меня дома", "i have", "we have"})) return Certainty::Guess;  // a pet
    return Certainty::Sure;
}

std::string nominative(const std::string& word) {
    std::u32string u = toU32(word);
    const size_t n = u.size();
    if (n < 4) return word;
    auto cyr = [](char32_t c) { return (c >= 0x430 && c <= 0x44F) || c == 0x451 || (c >= 0x410 && c <= 0x42F); };
    if (!std::all_of(u.begin(), u.end(), [&](char32_t c) { return cyr(c) || c == '-'; })) return word;
    auto vowel = [](char32_t c) {
        const char32_t l = (c >= 0x410 && c <= 0x42F) ? c + 0x20 : c;
        return std::u32string(U"аеёиоуыэюя").find(l) != std::u32string::npos;
    };
    const char32_t a = u[n - 3], b = u[n - 2], c = u[n - 1];
    // Пушистиком -> Пушистик, Котом -> Кот (not Том: too short).
    if (b == U'о' && c == U'м' && !vowel(a) && n >= 5) return toUtf8(u.substr(0, n - 2));
    // Сергеем -> Сергей, Ковбоем -> Ковбой.
    if (b == U'е' && c == U'м' && vowel(a)) return toUtf8(u.substr(0, n - 2) + U"й");
    // Машей -> Маша, Сашей -> Саша.
    if (b == U'е' && c == U'й' && std::u32string(U"шжчщц").find(a) != std::u32string::npos)
        return toUtf8(u.substr(0, n - 2) + U"а");
    // Таней -> Таня, Олей -> Оля, Соней -> Соня.
    if (b == U'е' && c == U'й' && (a == U'н' || a == U'л') && n >= 5) return toUtf8(u.substr(0, n - 2) + U"я");
    // Зайкой -> Зайка, Машкой -> Машка.
    if (b == U'о' && c == U'й' && (a == U'к' || a == U'г' || a == U'х')) return toUtf8(u.substr(0, n - 2) + U"а");
    return word;
}

const char* ruYears(int n) {
    const int a = n % 100, b = n % 10;
    if (a >= 11 && a <= 14) return "лет";
    if (b == 1) return "год";
    if (b >= 2 && b <= 4) return "года";
    return "лет";
}

}  // namespace toy::brain
