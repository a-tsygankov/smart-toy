#include "toy/brain/memory.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "toy/brain/moment.hpp"
#include "toy/brain/nlu.hpp"
#include "toy/brain/safety.hpp"

namespace toy::brain {
namespace {

// Words for one thing in both languages, as stems of match keys: a fact told
// in one language is found from the other, and "пёсик" finds "собака".
struct Concept {
    const char* id;
    std::vector<const char*> stems;
};
const std::vector<Concept>& concepts() {
    static const std::vector<Concept> k = {
        {"@dog", {"собак", "собач", "пес", "псом", "псу", "щен", "dog", "pupp"}},
        {"@cat", {"кот", "кошк", "кошеч", "кошек", "киск", "cat", "kitt"}},
        {"@hamster", {"хомя", "hamster"}},
        {"@parrot", {"попуга", "parrot", "budgie"}},
        {"@fish", {"рыб", "fish"}},
        {"@rabbit", {"крол", "зай", "зая", "rabbit", "bunn"}},
        {"@horse", {"лошад", "кон", "пони", "horse", "pony", "ponies"}},
        {"@dinosaur", {"динозавр", "динозаврик", "dino"}},
        {"@dragon", {"дракон", "dragon"}},
        {"@bear", {"мишк", "медвед", "bear", "tedd"}},
        {"@brother", {"брат", "brother"}},
        {"@sister", {"сестр", "сестер", "sister"}},
        {"@mum", {"мам", "mum", "mom", "mother"}},
        {"@dad", {"пап", "dad", "father"}},
        {"@granny", {"бабушк", "бабул", "granny", "grandma", "grandmother", "nana"}},
        {"@grandpa", {"дедушк", "дедул", "дед", "grandpa", "grandad", "granddad", "grandfather"}},
        {"@friend", {"друг", "друз", "подруг", "friend"}},
        {"@food", {"ед", "еш", "ест", "есть", "куша", "кушат", "вкусн", "eat", "food", "yumm", "tast"}},
        {"@icecream", {"морожен", "ice-cream", "icecream", "cream"}},
        {"@cake", {"торт", "пирож", "cake"}},
        {"@car", {"машин", "car", "cars", "truck"}},
        {"@train", {"поезд", "паровоз", "train"}},
        {"@plane", {"самолет", "plane"}},
        {"@ball", {"мяч", "ball"}},
        {"@football", {"футбол", "football", "soccer"}},
        {"@swim", {"плава", "бассейн", "swim", "pool"}},
        {"@draw", {"рису", "рисов", "draw", "paint"}},
        {"@dance", {"танц", "danc"}},
        {"@sing", {"пою", "поет", "петь", "песн", "песен", "sing", "song"}},
        {"@bike", {"велосипед", "велик", "bike", "bicycle"}},
        {"@book", {"книг", "книж", "сказк", "чита", "book", "read", "tale"}},
        {"@cartoon", {"мульт", "cartoon"}},
        {"@birthday", {"рожден", "birthday"}},
        {"@christmas", {"елк", "елоч", "новый год", "christmas", "xmas"}},
        {"@sea", {"мор", "пляж", "sea", "beach"}},
        {"@zoo", {"зоопарк", "zoo"}},
        {"@kindergarten", {"садик", "детсад", "kindergarten", "nursery", "preschool"}},
        {"@school", {"школ", "school"}},
        {"@moon", {"лун", "moon"}},
        {"@space", {"космос", "космич", "ракет", "space", "rocket"}},
        {"@tooth", {"зуб", "tooth", "teeth"}},
        {"@dark", {"темнот", "темно", "dark"}},
        {"@afraid", {"боюс", "боит", "страшн", "afraid", "scared", "scary"}},
        {"@doctor", {"врач", "доктор", "doctor"}},
        // Questions about a whole kind of thing: the topics of the memories.
        {"@pets", {"питом", "зверуш", "pet", "pets"}},
        {"@family", {"семь", "семьей", "family"}},
        {"@friends", {"друз", "friends"}},
        {"@plans", {"скоро", "завтра", "tomorrow", "soon", "plan"}},
    };
    return k;
}

// Words that say nothing about what is meant.
bool isFiller(const std::string& w) {
    static const std::set<std::string> k = {
        "я", "ты", "мы", "он", "она", "оно", "они", "у", "меня", "мне", "мной", "тебя", "тебе", "мой", "моя", "мое", "мои",
        "моего", "мою", "моей", "твой", "твоя", "и", "а", "но", "в", "во", "на", "с", "со", "к", "ко", "о", "об", "от", "до",
        "за", "из", "по", "для", "не", "нет", "да", "есть", "был", "была", "было", "были", "это", "этот", "эта", "то", "так",
        "там", "тут", "вот", "что", "как", "кто", "где", "когда", "зовут", "звали", "его", "ее", "их", "ему", "ей", "очень",
        "любит", "люблю", "нравится", "любимая", "любимый", "любимое", "еще", "уже", "тоже", "ну", "же", "ли", "бы", "помнишь",
        "расскажи", "давай", "хочу", "хочет", "можно", "the", "a", "an", "i", "you", "he", "she", "it", "we", "they", "my", "your",
        "his", "her", "its", "is", "am", "are", "was", "were", "be", "has", "have", "had", "do", "does", "did", "and", "or", "but",
        "in", "on", "at", "to", "of", "for", "with", "not", "no", "yes", "that", "this", "what", "who", "where", "when", "how",
        "called", "named", "name", "likes", "like", "loves", "love", "favourite", "favorite", "very", "too", "me", "there", "remember",
        "tell", "let's", "want", "wants", "about", "can", "will", "child", "ребенок", "ребенка"};
    return k.count(w) != 0;
}

// A name in Latin letters, roughly by sound, so that "Рекс" meets "Rex".
std::u32string sound(const std::u32string& w) {
    static const std::map<char32_t, const char32_t*> kRu = {
        {U'а', U"a"}, {U'б', U"b"}, {U'в', U"v"}, {U'г', U"g"}, {U'д', U"d"}, {U'е', U"e"}, {U'ж', U"j"}, {U'з', U"z"},
        {U'и', U"i"}, {U'й', U"i"}, {U'к', U"k"}, {U'л', U"l"}, {U'м', U"m"}, {U'н', U"n"}, {U'о', U"o"}, {U'п', U"p"},
        {U'р', U"r"}, {U'с', U"s"}, {U'т', U"t"}, {U'у', U"u"}, {U'ф', U"f"}, {U'х', U"h"}, {U'ц', U"ts"}, {U'ч', U"ch"},
        {U'ш', U"sh"}, {U'щ', U"sh"}, {U'ъ', U""}, {U'ы', U"i"}, {U'ь', U""}, {U'э', U"e"}, {U'ю', U"u"}, {U'я', U"ia"}};
    std::u32string out;
    for (size_t i = 0; i < w.size(); ++i) {
        const char32_t c = w[i];
        const bool h = i + 1 < w.size() && w[i + 1] == U'h';
        if (const auto it = kRu.find(c); it != kRu.end()) out += it->second;
        else if (c == U'x') out += U"ks";
        else if (c == U'q') out += U"k";
        else if (c == U'c') out += h ? U"c" : U"k";
        else if (c == U'y') out += U"i";
        else if (c == U'w') out += U"v";
        else if (c == U'p' && h) out += U"f", ++i;
        else out += c;
        // Doubled letters sound like one: "Bobby", "Бобби".
        if (out.size() > 1 && out[out.size() - 1] == out[out.size() - 2]) out.pop_back();
    }
    return out;
}

bool cyrillic(const std::u32string& w) { return !w.empty() && w[0] >= 0x400 && w[0] <= 0x4FF; }

struct Token {
    std::u32string word;   // match key; "" for a filler that still names a thing ("есть")
    std::u32string heard;  // sound()
    std::vector<const char*> things;  // ids of concepts(): "@dog"
};

std::vector<Token> tokens(const std::string& text) {
    struct Stem {
        std::string s;
        size_t longest;  // of a word that starts with it, in letters
        const char* id;
    };
    static const std::vector<Stem> stems = [] {
        std::vector<Stem> v;
        for (const Concept& c : concepts())
            for (const char* s : c.stems) {
                // A short stem must be nearly the whole word: "ед" is not "едва ли".
                const size_t n = toU32(s).size();
                v.push_back({s, n + (n <= 3 ? 3 : 8), c.id});
            }
        return v;
    }();
    std::vector<Token> out;
    for (const std::string& w : words(text)) {
        const std::u32string u = toU32(w);
        Token t;
        for (const Stem& s : stems)
            if (w.compare(0, s.s.size(), s.s) == 0 && u.size() <= s.longest) t.things.push_back(s.id);
        if (!isFiller(w) && u.size() >= 2) {
            t.word = u;
            t.heard = sound(u);
        }
        if (!t.word.empty() || !t.things.empty()) out.push_back(std::move(t));
    }
    return out;
}

// 0: no; 0.8: another word for the thing; 1: a form of the word itself.
double match(const Token& a, const Token& b) {
    if (!a.word.empty() && !b.word.empty()) {
        if (cyrillic(a.word) == cyrillic(b.word) ? sameWord(a.word, b.word)
                                                 : a.heard.size() >= 3 && b.heard.size() >= 3 && sameWord(a.heard, b.heard))
            return 1.0;
    }
    for (const char* x : a.things)
        for (const char* y : b.things)
            if (std::string(x) == y) return 0.8;
    return 0;
}

}  // namespace

bool sameWord(const std::u32string& a, const std::u32string& b) {
    if (a == b) return true;
    size_t n = 0;
    while (n < a.size() && n < b.size() && a[n] == b[n]) ++n;
    const size_t rest = std::max(a.size(), b.size()) - n;
    // "собака" / "собаку" / "собачка"; short ones only by their ending: "папа" / "папе".
    // Russian endings are longer: "Лиза" / "Лизой".
    return n >= 4 ? rest <= 3 : n == 3 && rest <= (cyrillic(a) ? 2u : 1u);
}

bool isOver(const Memory& m, const std::string& today) {
    if (m.kept || m.past || m.world != World::Real) return false;
    const int64_t minutes = minutesBetween(m.day + "T00:00", today + "T00:00");
    if (minutes < 0) return false;
    const int64_t days = minutes / 1440;
    if (m.topic == "feelings" || (m.topic == "pets" && saysIll(m))) return days > kFeelingDays;
    if (m.topic != "plans") return false;
    if (hasDate(m.text)) return daysSince(m.text, m.day, today) > 0;
    // "Летом поедет на море": as far ahead as a year. "Скоро в цирк" is not.
    static const char* const kFar[] = {"летом", "лето", "осень", "зимой", "зима", "весн", "каникул", "год", "рожден", "вырас",
                                       "summer", "autumn", "winter", "spring", "holiday", "vacation", "year", "birthday", "grow"};
    for (const auto& w : words(m.text))
        for (const char* far : kFar)
            if (w.rfind(far, 0) == 0) return days > kFarPlanDays;
    return days > kPlanDays;
}

std::string describeMemory(const Memory& m, const std::string& today) {
    std::string s = m.day.empty() ? "" : m.day + " ";
    if (m.past) s += "no longer true, ";
    else if (isOver(m, today)) s += "over, ";
    else if (m.world == World::Unsure) s += "maybe not real, ";
    else if (m.world != World::Real) s += std::string(toString(m.world)) + ", ";
    return s + m.topic + ": " + m.text;
}

std::vector<size_t> relevantMemories(const ChildProfile& p, const RecallQuery& q, size_t max, bool onlyMatching) {
    struct Item {
        size_t i;
        std::vector<Token> t;
        double score;
    };
    std::vector<Item> items;
    for (size_t i = 0; i < p.memories.size(); ++i) {
        const Memory& m = p.memories[i];
        if (m.topic == "concern" || m.text.empty()) continue;
        Item it{i, tokens(m.text), 0};
        // "Кто у нас есть из питомцев?": the topic is a thing as well.
        for (const char* id : {"@pets", "@family", "@friends", "@plans"})
            if (m.topic == id + 1) it.t.push_back({{}, {}, {id}});
        items.push_back(std::move(it));
    }
    if (items.empty() || !max) return {};
    const double n = static_cast<double>(items.size());
    auto weigh = [&](const std::string& text, double weight) {
        for (const Token& w : tokens(text)) {
            std::vector<std::pair<Item*, double>> hits;
            for (Item& it : items) {
                double best = 0;
                for (const Token& x : it.t) best = std::max(best, match(w, x));
                if (best > 0) hits.push_back({&it, best});
            }
            // A word found everywhere says little ("likes"), a rare one much ("Rex").
            const double rare = std::log(1.0 + n / (1.0 + static_cast<double>(hits.size()))) + 0.1;
            for (const auto& [it, how] : hits) it->score += weight * rare * how;
        }
    };
    weigh(q.said, 3.0);
    weigh(q.around, 1.0);
    std::vector<const Item*> best;
    for (const Item& it : items)
        if (it.score > 0) best.push_back(&it);
    std::stable_sort(best.begin(), best.end(), [&](const Item* a, const Item* b) {
        const Memory &x = p.memories[a->i], &y = p.memories[b->i];
        // What holds now before what does not; of equals, the newer.
        const double sa = a->score * (x.past ? 0.7 : 1.0), sb = b->score * (y.past ? 0.7 : 1.0);
        return sa != sb ? sa > sb : a->i > b->i;
    });
    std::vector<size_t> out;
    std::set<size_t> taken;
    auto take = [&](size_t i) {
        if (out.size() < max && taken.insert(i).second) out.push_back(i);
    };
    // A few places stay for what is new, however much matches.
    const size_t matching = onlyMatching ? max : max - max / 4;
    for (const Item* it : best) {
        if (out.size() >= matching) break;
        take(it->i);
    }
    if (onlyMatching) return out;
    size_t imaginary = 0;
    for (auto it = items.rbegin(); it != items.rend(); ++it) {
        const Memory& m = p.memories[it->i];
        if (m.past || isOver(m, q.today)) continue;
        if (m.world != World::Real && ++imaginary > (q.imagining ? 6u : 2u)) continue;
        take(it->i);
    }
    for (const Item* it : best) take(it->i);  // places left over
    return out;
}

bool isImagining(const std::string& kind) {
    return kind == "story" || kind == "pretend" || kind == "whatif" || kind == "build" || kind == "child_story";
}

World worldOf(const std::string& kind) {
    return kind == "pretend" || kind == "whatif" ? World::Pretend : World::Story;
}

bool asksMemory(const std::string& utterance) {
    const auto w = words(utterance);
    auto has = [&w](std::initializer_list<const char*> l) {
        return std::any_of(l.begin(), l.end(), [&](const char* x) { return std::find(w.begin(), w.end(), x) != w.end(); });
    };
    const bool mine = has({"мой", "моя", "мое", "мои", "моего", "мою", "моей", "моих", "меня", "мне", "my", "i", "me"});
    if (has({"помнишь"}) || (has({"remember"}) && has({"you"}))) return true;
    return mine && ((has({"как"}) && has({"зовут", "звали"})) || (has({"what", "what's"}) && has({"name", "called", "names"})) ||
                    (has({"кто", "who"}) && has({"меня", "my"})));
}

namespace {
// Everything the toy could mean when it says "I remember", as words.
std::vector<Token> knownWords(const ChildProfile& p, const std::vector<Exchange>& recent) {
    // The fields in Russian too; aboutFields() has the English.
    static const std::map<std::string, const char*> kRu = {
        {"fav_food", "еда кушать ем"},     {"fav_toy", "игрушка"},        {"fav_book", "книга книжка сказка читать читаю read"},
        {"fav_character", "мультик герой смотреть смотрю watch"}, {"fav_song", "песня"},     {"fav_game", "игра играть"},
        {"fav_activity", "занятие делать"}, {"fav_place", "место гулять"}, {"dream_job", "стать вырасту работать"},
        {"sleeps_with", "сплю спать"},  {"family", "семья"},           {"friends", "друзья"},
        {"pets", "питомцы"},            {"learning", "учусь учиться"}, {"dislikes", "не нравится"},
        {"afraid_of", "боюсь страшно"}};
    std::string all = p.childName + " " + p.toyName;
    if (p.age > 0) all += " лет возраст old age birthday";
    if (!p.colourId.empty()) {
        all += " цвет colour color " + p.colourId;
        if (const Colour* c = findColour(p.colourId)) all += std::string(" ") + c->ru + " " + c->en;
    }
    if (!p.animal.empty()) all += " животное зверь animal " + p.animal;
    for (const auto& a : p.about) {
        all += " " + a.text;
        if (const AboutField* f = findAboutField(a.id)) all += std::string(" ") + f->what;
        if (const auto ru = kRu.find(a.id); ru != kRu.end()) all += std::string(" ") + ru->second;
    }
    if (!p.games.empty()) all += " игра играть играли game play played";
    for (const auto& m : p.memories)
        if (m.topic != "concern") all += " " + m.text + " " + m.topic;
    // What was only asked for in this talk is not known by that.
    for (const auto& e : recent)
        if (!asksMemory(e.child)) all += " " + e.child + " " + e.toy;
    return tokens(all);
}

bool anyMatch(const Token& t, const std::vector<Token>& in) {
    return std::any_of(in.begin(), in.end(), [&t](const Token& x) { return match(t, x) > 0; });
}
}  // namespace

bool nothingKnownAbout(const ChildProfile& p, const std::vector<Exchange>& recent, const std::string& question) {
    if (!asksMemory(question)) return false;
    // "Do you remember the tale of the turnip?" is not about the child.
    static const std::set<std::string> kOwn = {"я", "мой", "моя", "мое", "мои", "моего", "мою", "моей", "моих", "моем", "меня", "мне",
                                               "мы", "нас", "нам", "наш", "наша", "наше", "наши", "нашу", "нашего", "my", "i", "me",
                                               "we", "our", "us", "mine"};
    const auto w = words(question);
    if (std::none_of(w.begin(), w.end(), [](const std::string& x) { return kOwn.count(x) != 0; })) return false;
    const std::vector<Token> asked = tokens(question), known = knownWords(p, recent);
    return !asked.empty() && std::none_of(asked.begin(), asked.end(), [&known](const Token& t) { return anyMatch(t, known); });
}

bool claimsUnknownMemory(const ChildProfile& p, const std::vector<Exchange>& recent, const std::string& question,
                         const std::string& reply) {
    if (!nothingKnownAbout(p, recent, question)) return false;
    const auto w = words(reply);
    bool claims = false;
    for (size_t i = 0; i < w.size(); ++i) {
        if (w[i] != "помню" && w[i] != "remember") continue;
        bool denied = false;  // "не помню", "I do not really remember"
        for (size_t k = i > 3 ? i - 3 : 0; k < i; ++k)
            denied = denied || w[k] == "не" || w[k] == "not" || w[k] == "don't" || w[k] == "dont" || w[k] == "can't" || w[k] == "cannot";
        if (denied) return false;
        claims = true;
    }
    if (!claims) return false;
    // "Of course! You love pancakes": a fact the question did not name.
    const std::vector<Token> asked = tokens(question + " " + p.childName), known = knownWords(p, recent);
    for (const Token& t : tokens(reply))
        if (!anyMatch(t, asked) && anyMatch(t, known)) return false;
    return true;
}

namespace {
bool oneOfWords(const std::string& w, const std::set<std::string>& k) { return k.count(w) != 0; }
const std::set<std::string>& illWords() {
    static const std::set<std::string> k = {"заболел", "заболела", "заболели", "приболел", "приболела", "болеет", "болеют",
                                            "sick",    "ill",      "unwell",   "poorly"};
    return k;
}
}  // namespace

bool saysIll(const Memory& m, const std::vector<std::string>& pet) {
    const auto w = words(m.text);
    if (std::none_of(w.begin(), w.end(), [](const std::string& x) { return oneOfWords(x, illWords()); })) return false;
    return pet.empty() || std::any_of(w.begin(), w.end(), [&](const std::string& x) { return std::find(pet.begin(), pet.end(), x) != pet.end(); });
}

namespace {
const std::set<std::string>& petKinds() {
    static const std::set<std::string> k = {
        "кот", "кошка", "котик", "кошечка", "котенок", "собака", "собачка", "пес", "щенок", "хомяк", "хомячок", "попугай", "попугайчик",
        "рыбка", "кролик", "черепаха", "cat", "kitten", "dog", "puppy", "hamster", "parrot", "budgie", "fish", "rabbit", "bunny", "turtle"};
    return k;
}
}  // namespace

bool tellsPersonsIllness(const ChildProfile& p, const std::string& fact) {
    const auto w = words(fact);
    bool ill = false;
    for (size_t i = 0; i < w.size(); ++i) {
        if (oneOfWords(w[i], petKinds())) return false;
        // "Болеет за «Спартак»" is no illness.
        if (oneOfWords(w[i], {"болел", "болела"}) || oneOfWords(w[i], illWords())) ill = ill || i + 1 >= w.size() || w[i + 1] != "за";
    }
    if (!ill) return false;
    for (const std::string& known : p.aboutOf("pets"))
        for (const auto& k : words(known))
            if (std::find(w.begin(), w.end(), k) != w.end()) return false;
    return true;
}

std::optional<PetHealth> petHealth(const ChildProfile& p, const std::string& utterance) {
    static const std::set<std::string> kWell = {"выздоровел", "выздоровела", "поправился", "поправилась", "здоров", "здорова", "better", "recovered"};
    static const std::set<std::string> kOwn = {"мой", "моя", "наш", "наша", "меня", "нас", "my", "our"};
    // Between the pet and the verb.
    static const std::set<std::string> kBetween = {"сегодня", "вчера", "опять", "снова", "сильно", "очень", "немного", "немножко", "тоже", "уже",
                                                   "совсем", "больше", "is", "got", "gets", "feels", "feeling", "very", "really", "so", "has",
                                                   "all", "now", "a", "bit", "no", "longer"};
    // Not the child's own life.
    static const std::set<std::string> kMadeUp = {"мультике", "мультик", "сказке", "книжке", "книге", "кино", "понарошку", "приснилось", "cartoon",
                                                  "story", "book", "movie", "pretend", "dreamt", "dreamed"};
    if (utterance.find('?') != std::string::npos) return std::nullopt;
    const auto all = words(utterance);
    if (std::any_of(all.begin(), all.end(), [](const std::string& x) { return oneOfWords(x, kMadeUp); })) return std::nullopt;

    std::string piece;
    std::vector<std::string> pieces;
    for (const char c : utterance + ".") {
        if (c == '.' || c == ',' || c == '!' || c == ';' || c == '\n') {
            pieces.push_back(piece);
            piece.clear();
        } else {
            piece += c;
        }
    }
    for (const std::string& s : pieces) {
        auto w = words(s);
        for (auto& x : w)  // "Rex's sick"
            if (x.size() > 2 && x.compare(x.size() - 2, 2, "'s") == 0) x.resize(x.size() - 2);
        for (size_t v = 0; v < w.size(); ++v) {
            const bool ill = oneOfWords(w[v], illWords());
            if (!ill && !oneOfWords(w[v], kWell)) continue;
            bool no = false;
            size_t at = v;
            while (at > 0 && (oneOfWords(w[at - 1], kBetween) || w[at - 1] == "не" || w[at - 1] == "not" || w[at - 1] == "isn't")) {
                --at;
                no = no || w[at] == "не" || w[at] == "not" || w[at] == "isn't" || w[at] == "no";
            }
            // Who: the word before, or the one after when nobody is named before.
            const bool before = at > 0 && !oneOfWords(w[at - 1], {"нас", "меня", "а", "и", "что", "потому"});
            if (!before && v + 1 >= w.size()) continue;
            const std::string who = before ? w[at - 1] : w[v + 1];
            if (no && !ill) continue;  // "ещё не выздоровел"

            PetHealth out;
            out.ill = ill && !no;
            std::string name;
            for (const std::string& known : p.aboutOf("pets")) {
                const auto k = words(known);
                if (std::find(k.begin(), k.end(), who) == k.end()) continue;
                name = known;
                out.pet = k;
                break;
            }
            if (name.empty()) {
                const bool own = std::any_of(w.begin(), w.end(), [](const std::string& x) { return oneOfWords(x, kOwn); });
                if (!own || !oneOfWords(who, petKinds())) continue;
                name = who;
                out.pet = {who};
            }
            const bool latin = w[v][0] > 0 && w[v][0] < 0x7f;
            if (out.ill) out.text = upperFirst(name) + (latin ? " is " : " ") + w[v] + ".";
            return out;
        }
    }
    return std::nullopt;
}

std::vector<About> aboutFromWords(const std::string& utterance) {
    struct Say {
        const char* field;
        std::vector<const char*> starts;  // the words before the value, as match keys
    };
    static const std::vector<Say> k = {
        {"fav_food", {"любимая еда", "favourite food", "favorite food", "favourite thing to eat"}},
        {"fav_toy", {"любимая игрушка", "favourite toy", "favorite toy"}},
        {"fav_book", {"любимая книга", "любимая книжка", "любимая сказка", "favourite book", "favorite book", "favourite story",
                      "favorite story", "favourite fairy tale"}},
        {"fav_character", {"любимый мультик", "любимый мультфильм", "любимый герой", "favourite cartoon", "favorite cartoon",
                           "favourite hero", "favorite hero"}},
        {"fav_song", {"любимая песня", "любимая песенка", "favourite song", "favorite song"}},
        {"fav_game", {"любимая игра", "favourite game", "favorite game"}},
        {"fav_activity", {"любимое занятие", "favourite thing to do", "favorite thing to do"}},
        {"fav_place", {"любимое место", "favourite place", "favorite place"}},
        {"dream_job", {"хочу стать", "вырасту стану", "вырасту буду", "want to be a", "want to be an", "want to become a"}},
        {"sleeps_with", {"я сплю с", "i sleep with my", "i sleep with"}},
        {"afraid_of", {"я боюсь", "боюсь", "i'm afraid of", "i am afraid of", "i'm scared of", "i am scared of"}},
    };
    static const std::set<std::string> kSkip = {"это", "конечно", "is", "the", "a", "an", "просто", "самая", "самый", "-"};
    // Ends the value: the sentence goes on about something else.
    static const std::set<std::string> kEnd = {"и", "а", "но", "потому", "когда", "что", "как", "если", "and", "but", "because",
                                               "when", "so", "if", "у", "я", "i", "мы", "we", "он", "она", "it", "she", "he"};
    std::vector<About> out;
    if (utterance.find('?') != std::string::npos) return out;
    // Piece by piece, so that a comma or a full stop ends a value ("ё" and "—" keep their places).
    std::string piece;
    std::vector<std::string> pieces;
    for (const char c : utterance) {
        if (c == '.' || c == ',' || c == '!' || c == ';' || c == '\n') {
            pieces.push_back(piece);
            piece.clear();
        } else {
            piece += c;
        }
    }
    pieces.push_back(piece);
    for (const std::string& s : pieces) {
        const auto w = words(s);
        for (const Say& say : k) {
            size_t at = std::string::npos;
            for (const char* start : say.starts) {
                const auto st = words(start);
                const auto it = std::search(w.begin(), w.end(), st.begin(), st.end());
                if (it == w.end()) continue;
                const size_t before = static_cast<size_t>(it - w.begin());
                // "не моя любимая еда", "мамина любимая еда": not about the child's own.
                static const std::set<std::string> kMine = {"моя", "мой", "мое", "my", "самая", "самый", "у", "меня", "а", "и", "ну",
                                                            "я", "i", "когда", "and", "well", "очень", "так", "потом",
                                                            "тоже", "чуть", "чуть-чуть", "немного", "немножко", "too", "also", "a", "little", "bit"};
                if (!std::all_of(w.begin(), it, [](const std::string& x) { return kMine.count(x) != 0; })) continue;
                at = std::max(at == std::string::npos ? 0 : at, before + st.size());
            }
            if (at == std::string::npos) continue;
            std::string value;
            size_t n = 0;
            for (size_t i = at; i < w.size() && n < 4; ++i) {
                if (n == 0 && kSkip.count(w[i])) continue;
                if (kEnd.count(w[i])) break;
                value += (n ? " " : "") + w[i];
                ++n;
            }
            // "я боюсь, что...", "не знаю": nothing said.
            if (n == 0 || isNonAnswer(value)) continue;
            value = safety::cleanAbout(value);
            if (!value.empty()) out.push_back({say.field, value});
            break;
        }
    }
    return out;
}

std::string upperFirst(const std::string& s) {
    std::u32string u = toU32(s);
    if (u.empty()) return s;
    if ((u[0] >= U'a' && u[0] <= U'z') || (u[0] >= U'а' && u[0] <= U'я')) u[0] -= 32;
    if (u[0] == U'ё') u[0] = U'Ё';
    return toUtf8(u);
}

std::string toldToChild(const std::string& fact, const std::string& childName, Lang lang) {
    // The words as written, so that names and quotes stay as they are.
    std::vector<std::string> w;
    for (size_t at = 0; at < fact.size();) {
        const size_t end = std::min(fact.find(' ', at), fact.size());
        if (end > at) w.push_back(fact.substr(at, end - at));
        at = end + 1;
    }
    auto key = [](const std::string& s) {
        const auto k = words(s);
        return k.empty() ? std::string() : k.front();
    };
    auto isOne = [](const std::string& s, std::initializer_list<const char*> of) {
        return std::any_of(of.begin(), of.end(), [&](const char* x) { return s == x; });
    };
    auto endsWith = [](const std::string& s, const char* end) {
        const std::string e = end;
        return s.size() > e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0;
    };
    auto lowerFirst = [](std::string s) {
        std::u32string u = toU32(s);
        if (!u.empty() && ((u[0] >= U'A' && u[0] <= U'Z') || (u[0] >= U'А' && u[0] <= U'Я'))) u[0] += 32;
        return toUtf8(u);
    };
    auto joinAll = [&] {
        std::string s;
        for (const auto& x : w) s += (s.empty() ? "" : " ") + x;
        return upperFirst(s);
    };
    if (w.empty()) return "";
    const std::string name = words(childName).empty() ? "" : words(childName).front();
    size_t verb = 0;
    bool changed = false;
    if (lang == Lang::Ru) {
        // The name's stem: "у Андрюши", "Андрюша любит".
        std::u32string stem = toU32(name);
        if (stem.size() > 3) stem.pop_back();
        auto child = [&](const std::string& k) {
            return isOne(k, {"него", "нее", "ребенка", "мальчика", "девочки"}) || (!stem.empty() && k.rfind(toUtf8(stem), 0) == 0);
        };
        if (w.size() > 1 && key(w[0]) == "есть") {
            w[0] = "есть";
            w.insert(w.begin(), "У тебя");
            changed = true;
        } else if (w.size() > 1 && key(w[0]) == "у" && child(key(w[1]))) {
            w[1] = "тебя";
            changed = true;
        } else if (w.size() > 1 && (isOne(key(w[0]), {"он", "она", "ребенок", "мальчик", "девочка"}) || (!name.empty() && key(w[0]) == name))) {
            w.erase(w.begin());
        }
        // "Летом поедет", "17 декабря пойдёт", "Очень любит": the verb is further on.
        while (!changed && verb + 1 < w.size()) {
            const std::string k = key(w[verb]);
            const bool number = !k.empty() && std::isdigit(static_cast<unsigned char>(k[0]));
            if (number) verb += 2;
            else if (isOne(k, {"летом", "зимой", "весной", "осенью", "скоро", "завтра", "сегодня", "вчера", "очень", "не", "больше", "сам",
                               "сама", "недавно", "иногда", "часто", "тоже"})) ++verb;
            else break;
        }
        if (!changed && verb < w.size()) {
            static const struct { const char *it, *you; } kEnds[] = {
                {"ется", "ешься"}, {"ится", "ишься"}, {"ётся", "ёшься"}, {"ет", "ешь"}, {"ит", "ишь"}, {"ёт", "ёшь"}};
            std::string v = w[verb], tail;
            while (!v.empty() && (v.back() == '.' || v.back() == ',' || v.back() == '!')) {
                tail.insert(tail.begin(), v.back());
                v.pop_back();
            }
            const size_t letters = toU32(v).size();
            for (const auto& e : kEnds)
                if (letters >= 4 && endsWith(v, e.it)) {
                    w[verb] = v.substr(0, v.size() - std::string(e.it).size()) + e.you + tail;
                    changed = true;
                    break;
                }
            for (const char* past : {"ил", "ал", "ел", "ял", "ёл", "ул", "ила", "ала", "ела", "яла", "ился", "ался", "елся", "илась", "алась", "елась"})
                changed = changed || (letters >= 5 && endsWith(v, past));
            changed = changed || isOne(key(v), {"был", "была", "ел", "ела"});
            if (changed) {
                w.front() = lowerFirst(w.front());
                w.insert(w.begin(), "Ты");
            } else if (endsWith(v, "ть")) {
                return "";  // "Терпеть не может..."
            }
        }
        // Someone else's "he", and "last week", which is not last week any more.
        for (const auto& x : w) {
            const std::string k = key(x);
            if (isOne(k, {"он", "она", "его", "ее", "ему", "ей", "него", "нее", "нему", "ней", "ним", "ребенок", "ребенка"}) ||
                k.rfind("прошл", 0) == 0 || (!stem.empty() && k.rfind(toUtf8(stem), 0) == 0))
                return "";
        }
        return joinAll();
    }
    static const struct { const char *it, *you; } kVerbs[] = {
        {"has", "have"}, {"is", "are"}, {"was", "were"}, {"likes", "like"}, {"loves", "love"}, {"wants", "want"}, {"lives", "live"},
        {"plays", "play"}, {"goes", "go"}, {"does", "do"}, {"hates", "hate"}, {"enjoys", "enjoy"}, {"knows", "know"}, {"reads", "read"},
        {"watches", "watch"}, {"collects", "collect"}, {"learns", "learn"}, {"built", "built"}, {"got", "got"}, {"went", "went"},
        {"saw", "saw"}, {"made", "made"}, {"learned", "learned"}, {"visited", "visited"}, {"will", "will"}, {"can", "can"}};
    if (w.size() > 1 && (isOne(key(w[0]), {"he", "she", "child"}) || (!name.empty() && key(w[0]) == name))) w.erase(w.begin());
    for (const auto& v : kVerbs)
        if (key(w[0]) == v.it) {
            w[0] = v.you;
            w.insert(w.begin(), "You");
            break;
        }
    for (auto& x : w) {
        const std::string k = key(x);
        if (isOne(k, {"his", "her", "their"}) && x.size() == k.size()) x = "your";
        if (isOne(k, {"he", "she", "him", "child", "last"}) || (!name.empty() && k.rfind(name, 0) == 0)) return "";
    }
    return joinAll();
}

std::string factPrint(const std::string& text) {
    std::set<std::string> cut;
    for (const bool shortToo : {false, true}) {
        for (const auto& w : words(text)) {
            std::u32string u = toU32(w);
            if (!shortToo && u.size() < 3) continue;
            if (u.size() > 5) u.resize(5);
            cut.insert(toUtf8(u));
        }
        if (!cut.empty()) break;
    }
    std::string all;
    for (const auto& c : cut) all += (all.empty() ? "" : " ") + c;
    return fingerprint(all);
}

}  // namespace toy::brain
