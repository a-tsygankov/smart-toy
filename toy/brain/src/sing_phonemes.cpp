#include "toy/brain/sing_phonemes.hpp"

#include <algorithm>
#include <cstring>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace toy::brain {

namespace {

// --- Russian -----------------------------------------------------------------

bool ruVowel(char32_t c) {
    switch (c) {
        case U'а': case U'о': case U'у': case U'ы': case U'э':
        case U'я': case U'ё': case U'ю': case U'и': case U'е': return true;
        default: return false;
    }
}

// Stressed vowel (0 = first) of the songs' words and common names; a word
// with ё or one vowel needs no entry.
const std::unordered_map<std::string, int>& ruStressList() {
    static const std::unordered_map<std::string, int> m = {
        // songs.cpp
        {"гори", 1}, {"звезда", 1}, {"светишь", 0}, {"весело", 0}, {"всегда", 1}, {"домом", 0},
        {"рекой", 1}, {"фонарик", 1}, {"голубой", 2}, {"рожденья", 1}, {"рождения", 1}, {"тебя", 1},
        {"мишка", 0}, {"выходи", 2}, {"вместе", 0}, {"попляшем", 1}, {"привет", 1}, {"скажет", 0},
        {"коровка", 1}, {"пока", 1}, {"зайка", 0}, {"серенький", 0}, {"сидит", 1}, {"ушами", 1},
        {"шевелит", 2}, {"ладушки", 0}, {"были", 0}, {"бабушки", 0}, {"ели", 0}, {"кашку", 0},
        {"пили", 0}, {"простоквашку", 2}, {"баю", 1}, {"засыпай", 2}, {"глазки", 0}, {"тихо", 0},
        {"закрывай", 2}, {"месяц", 0}, {"светит", 0}, {"окно", 1}, {"пора", 1}, {"уже", 1},
        {"давно", 1}, {"будем", 0}, {"песенка", 0}, {"песенку", 0}, {"маме", 0}, {"папе", 0},
        {"мама", 0}, {"папа", 0}, {"бабушка", 0}, {"дедушка", 0}, {"бабуле", 1}, {"дедуле", 1},
        {"сладких", 0}, {"снов", 0}, {"спокойной", 1}, {"ночи", 0}, {"доброе", 0}, {"утро", 0},
        {"сестре", 1}, {"брату", 0}, {"другу", 0}, {"подруге", 1},
        // names
        {"маша", 0}, {"саша", 0}, {"даша", 0}, {"миша", 0}, {"гриша", 0}, {"паша", 0}, {"глаша", 0},
        {"петя", 0}, {"ваня", 0}, {"аня", 0}, {"катя", 0}, {"настя", 0}, {"соня", 0}, {"лиза", 0},
        {"дима", 0}, {"вова", 0}, {"коля", 0}, {"оля", 0}, {"юля", 0}, {"таня", 0}, {"женя", 0},
        {"ева", 0}, {"вера", 0}, {"надя", 0}, {"люба", 0}, {"лёва", 0}, {"тёма", 0}, {"сеня", 0},
        {"андрей", 1}, {"максим", 1}, {"артём", 1}, {"иван", 1}, {"егор", 1}, {"кирилл", 1},
        {"матвей", 1}, {"тимофей", 2}, {"михаил", 2}, {"мария", 1}, {"анна", 0}, {"алиса", 1},
        {"полина", 1}, {"наташа", 1}, {"алёна", 1}, {"варвара", 1}, {"вероника", 2}, {"милана", 1},
        {"александр", 2}, {"александра", 2}, {"дмитрий", 0}, {"сергей", 1}, {"алексей", 2},
        {"николай", 2}, {"никита", 1}, {"даниил", 2}, {"данила", 1}, {"елена", 1}, {"ольга", 0},
        {"ксюша", 0}, {"ксения", 1}, {"виктория", 1}, {"вика", 0}, {"арина", 1}, {"алина", 1},
        {"злата", 0}, {"ульяна", 1}, {"софия", 1}, {"софья", 0}, {"маргарита", 2}, {"рита", 0},
        {"ярослав", 2}, {"мирон", 1}, {"марк", 0}, {"лев", 0}, {"платон", 1}, {"фёдор", 0},
        {"тимур", 1}, {"роман", 1}, {"илья", 1}, {"георгий", 1}, {"степан", 1}, {"семён", 1},
    };
    return m;
}

// Words not read as spelled.
const std::unordered_map<std::string, std::vector<std::string>>& ruExceptions() {
    static const std::unordered_map<std::string, std::vector<std::string>> m = {
        {"что", {"sh", "t", "o"}},
        {"чтобы", {"sh", "t", "o", "b", "Y"}},
        {"конечно", {"k", "A", "nj", "e", "sh", "n", "A"}},
        {"солнце", {"s", "o", "n", "c", "E"}},
        {"сегодня", {"sj", "E", "v", "o", "d", "nj", "A"}},
    };
    return m;
}

const char* ruHard(char32_t c) {
    switch (c) {
        case U'б': return "b"; case U'в': return "v"; case U'г': return "g"; case U'д': return "d";
        case U'ж': return "zh"; case U'з': return "z"; case U'к': return "k"; case U'л': return "l";
        case U'м': return "m"; case U'н': return "n"; case U'п': return "p"; case U'р': return "r";
        case U'с': return "s"; case U'т': return "t"; case U'ф': return "f"; case U'х': return "h";
        case U'ц': return "c"; case U'ч': return "ch"; case U'ш': return "sh"; case U'щ': return "shj";
        case U'й': return "j";
        default: return nullptr;
    }
}

bool alwaysHard(char32_t c) { return c == U'ж' || c == U'ш' || c == U'ц'; }
bool alwaysSoft(char32_t c) { return c == U'ч' || c == U'щ' || c == U'й'; }
bool softens(char32_t c) { return c == U'е' || c == U'ё' || c == U'ю' || c == U'я' || c == U'и' || c == U'ь'; }

// Voiced <-> voiceless pairs (soft ones too). Empty: no pair.
std::string devoiced(const std::string& p) {
    static const std::unordered_map<std::string, std::string> m = {
        {"b", "p"}, {"bj", "pj"}, {"v", "f"}, {"vj", "fj"}, {"g", "k"}, {"gj", "kj"},
        {"d", "t"}, {"dj", "tj"}, {"z", "s"}, {"zj", "sj"}, {"zh", "sh"}};
    auto it = m.find(p);
    return it == m.end() ? "" : it->second;
}
std::string voiced(const std::string& p) {
    static const std::unordered_map<std::string, std::string> m = {
        {"p", "b"}, {"pj", "bj"}, {"f", "v"}, {"fj", "vj"}, {"k", "g"}, {"kj", "gj"},
        {"t", "d"}, {"tj", "dj"}, {"s", "z"}, {"sj", "zj"}, {"sh", "zh"}};
    auto it = m.find(p);
    return it == m.end() ? "" : it->second;
}
bool ruVowelPh(const std::string& p) {
    return p == "a" || p == "A" || p == "e" || p == "E" || p == "i" || p == "o" || p == "u" || p == "y" ||
           p == "Y";
}
// Obstruents that make the one before them voiced (not в).
bool voicesBefore(const std::string& p) { return !voiced(devoiced(p)).empty() && p != "v" && p != "vj"; }
bool voicelessObstruent(const std::string& p) { return !voiced(p).empty() || p == "c" || p == "ch" || p == "shj" || p == "h" || p == "hj"; }

// Russian spelling to phonemes (without "ru/"). finalDevoice: the word ends here.
std::vector<std::string> ruWord(const std::u32string& w, int stress, bool finalDevoice) {
    std::vector<std::string> out;
    int vowelNo = -1;
    char32_t prevLetter = 0;
    for (size_t i = 0; i < w.size(); ++i) {
        const char32_t c = w[i];
        const char32_t next = i + 1 < w.size() ? w[i + 1] : 0;
        if (ruVowel(c)) {
            ++vowelNo;
            const bool stressed = vowelNo == stress;
            const bool afterVowel = i == 0 || ruVowel(prevLetter) || prevLetter == U'ь' || prevLetter == U'ъ';
            const bool iotated = c == U'е' || c == U'ё' || c == U'ю' || c == U'я';
            if ((iotated && afterVowel) || (c == U'и' && prevLetter == U'ь')) out.push_back("j");
            const bool hardBefore = prevLetter && alwaysHard(prevLetter);
            const bool last = i + 1 == w.size();
            std::string v;
            switch (c) {
                case U'а': v = stressed ? "a" : "A"; break;
                case U'о': v = stressed ? "o" : "A"; break;
                case U'ё': v = "o"; break;
                case U'я': v = stressed ? "a" : (last || afterVowel ? "A" : "E"); break;
                case U'э': v = stressed ? "e" : "E"; break;
                case U'е': v = stressed ? "e" : (hardBefore ? "Y" : "E"); break;
                case U'и': v = stressed ? (hardBefore ? "y" : "i") : (hardBefore ? "Y" : "E"); break;
                case U'ы': v = stressed ? "y" : "Y"; break;
                default: v = "u"; break;  // у, ю
            }
            out.push_back(v);
        } else if (const char* h = ruHard(c)) {
            // A doubled letter is said once.
            if (c == prevLetter) {
                prevLetter = c;
                continue;
            }
            std::string p = h;
            if (!alwaysHard(c) && !alwaysSoft(c) && softens(next)) p += "j";
            out.push_back(p);
        }
        // ь and ъ say nothing themselves.
        prevLetter = c;
    }
    // Voicing, from the end: the last obstruent of a word goes voiceless, and
    // one before another takes that one's voicing.
    for (size_t k = out.size(); k-- > 0;) {
        const std::string& p = out[k];
        if (ruVowelPh(p)) continue;
        const bool lastPh = k + 1 == out.size();
        if (lastPh) {
            if (finalDevoice && !devoiced(p).empty()) out[k] = devoiced(p);
            continue;
        }
        const std::string& n = out[k + 1];
        if (voicelessObstruent(n) && !devoiced(p).empty()) out[k] = devoiced(p);
        else if (voicesBefore(n) && !voiced(p).empty()) out[k] = voiced(p);
    }
    return out;
}

// --- English -----------------------------------------------------------------

const std::unordered_map<std::string, const char*>& enList() {
    static const std::unordered_map<std::string, const char*> m = {
        // songs.cpp
        {"twinkle", "t w ih ng k ax l"}, {"little", "l ih t ax l"}, {"star", "s t aa r"}, {"how", "hh aw"},
        {"i", "ay"}, {"wonder", "w ah n d er"}, {"what", "w ah t"}, {"you", "y uw"}, {"are", "aa r"},
        {"up", "ah p"}, {"above", "ax b ah v"}, {"the", "dh ax"}, {"world", "w er l d"}, {"so", "s ow"},
        {"high", "hh ay"}, {"like", "l ay k"}, {"a", "ax"}, {"diamond", "d ay m ax n d"}, {"in", "ih n"},
        {"sky", "s k ay"}, {"happy", "hh ae p iy"}, {"birthday", "b er th d ey"}, {"to", "t uw"},
        {"dear", "d ih r"}, {"row", "r ow"}, {"your", "y ao r"}, {"boat", "b ow t"},
        {"gently", "jh eh n t l iy"}, {"down", "d aw n"}, {"stream", "s t r iy m"},
        {"merrily", "m eh r ih l iy"}, {"life", "l ay f"}, {"is", "ih z"}, {"but", "b ah t"},
        {"dream", "d r iy m"}, {"sleeping", "s l iy p ih ng"}, {"brother", "b r ah dh er"},
        {"john", "jh aa n"}, {"morning", "m ao r n ih ng"}, {"bells", "b eh l z"}, {"ringing", "r ih ng ih ng"},
        {"ding", "d ih ng"}, {"dang", "d ae ng"}, {"dong", "d ao ng"}, {"hello", "hh ax l ow"}, {"la", "l aa"},
        {"clap", "k l ae p"}, {"hands", "hh ae n d z"}, {"moo", "m uw"}, {"says", "s eh z"}, {"cow", "k aw"},
        {"bye", "b ay"}, {"lulla", "l ah l ax"}, {"close", "k l ow z"}, {"eyes", "ay z"}, {"moon", "m uw n"},
        {"rising", "r ay z ih ng"}, {"skies", "s k ay z"}, {"stars", "s t aa r z"},
        {"twinkling", "t w ih ng k l ih ng"}, {"soft", "s ao f t"}, {"and", "ae n d"}, {"deep", "d iy p"},
        {"time", "t ay m"}, {"rest", "r eh s t"}, {"sleep", "s l iy p"}, {"where", "w eh r"},
        {"here", "hh ih r"}, {"let", "l eh t"}, {"us", "ah s"}, {"sing", "s ih ng"},
        {"together", "t ax g eh dh er"}, {"me", "m iy"}, {"mom", "m aa m"}, {"mommy", "m aa m iy"},
        {"dad", "d ae d"}, {"daddy", "d ae d iy"}, {"grandma", "g r ae n m aa"}, {"grandpa", "g r ae n p aa"},
        {"sweet", "s w iy t"}, {"dreams", "d r iy m z"}, {"good", "g uh d"}, {"night", "n ay t"},
        // names
        {"sasha", "s aa sh ax"}, {"masha", "m aa sh ax"}, {"dasha", "d aa sh ax"}, {"misha", "m iy sh ax"},
        {"emma", "eh m ax"}, {"mia", "m iy ax"}, {"ava", "ey v ax"}, {"olivia", "ax l ih v iy ax"},
        {"sophia", "s ow f iy ax"}, {"liam", "l iy ax m"}, {"noah", "n ow ax"}, {"leo", "l iy ow"},
        {"lucas", "l uw k ax s"}, {"max", "m ae k s"}, {"alex", "ae l ax k s"}, {"anna", "ae n ax"},
        {"kate", "k ey t"}, {"tom", "t aa m"}, {"ben", "b eh n"}, {"sam", "s ae m"}, {"lily", "l ih l iy"},
        {"grace", "g r ey s"}, {"jack", "jh ae k"}, {"james", "jh ey m z"}, {"ella", "eh l ax"},
        {"chloe", "k l ow iy"}, {"zoe", "z ow iy"}, {"ethan", "iy th ax n"}, {"daniel", "d ae n y ax l"},
        {"andrew", "ae n d r uw"}, {"nick", "n ih k"}, {"andrey", "aa n d r ey"}, {"vanya", "v aa n y ax"},
        {"katya", "k aa t y ax"}, {"nastya", "n aa s t y ax"}, {"maria", "m ax r iy ax"}, {"alice", "ae l ih s"},
        {"lucy", "l uw s iy"}, {"amelia", "ax m iy l iy ax"}, {"isabella", "ih z ax b eh l ax"},
        {"charlotte", "sh aa r l ax t"}, {"oliver", "aa l ih v er"}, {"henry", "hh eh n r iy"},
        {"william", "w ih l y ax m"}, {"oscar", "aa s k er"}, {"harry", "hh ae r iy"}, {"george", "jh ao r jh"},
    };
    return m;
}

// Spelling rules for words not in the list (a child's name, mostly).
std::vector<std::string> enRules(const std::string& w) {
    std::vector<std::string> out;
    auto isV = [](char c) { return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u'; };
    const size_t n = w.size();
    auto at = [&](size_t i) { return i < n ? w[i] : '\0'; };
    // Magic e: vowel, one consonant, final e.
    const bool magic = n >= 3 && w[n - 1] == 'e' && !isV(w[n - 2]) && isV(w[n - 3]);
    for (size_t i = 0; i < n; ++i) {
        const char c = w[i], d = at(i + 1);
        const std::string two = w.substr(i, 2);
        auto take2 = [&](std::initializer_list<const char*> ps) {
            for (const char* p : ps) out.emplace_back(p);
            ++i;
        };
        if (two == "sh") { take2({"sh"}); continue; }
        if (two == "ch") { take2({"ch"}); continue; }
        if (two == "th") { take2({"th"}); continue; }
        if (two == "ph") { take2({"f"}); continue; }
        if (two == "ng") { take2({"ng"}); continue; }
        if (two == "ck") { take2({"k"}); continue; }
        if (two == "qu") { take2({"k", "w"}); continue; }
        if (two == "wh") { take2({"w"}); continue; }
        if (two == "ee" || two == "ea") { take2({"iy"}); continue; }
        if (two == "oo") { take2({"uw"}); continue; }
        if (two == "ou") { take2({"aw"}); continue; }
        if (two == "ow") { take2({"ow"}); continue; }
        if (two == "ai" || two == "ay") { take2({"ey"}); continue; }
        if (two == "oa") { take2({"ow"}); continue; }
        if (two == "oi" || two == "oy") { take2({"oy"}); continue; }
        if (two == "au" || two == "aw") { take2({"ao"}); continue; }
        if ((two == "er" || two == "ir" || two == "ur") && !isV(at(i + 2))) { take2({"er"}); continue; }
        if (two == "ar" && !isV(at(i + 2))) { take2({"aa", "r"}); continue; }
        if (two == "or" && !isV(at(i + 2))) { take2({"ao", "r"}); continue; }
        if (i > 0 && c == w[i - 1] && !isV(c)) continue;  // doubled consonant
        if (isV(c)) {
            if (magic && i == n - 1) continue;  // the silent e
            const bool long_ = magic && i == n - 3;
            const bool final_ = i == n - 1;
            switch (c) {
                case 'a': out.emplace_back(long_ ? "ey" : final_ ? "ax" : "ae"); break;
                case 'e': out.emplace_back(long_ || final_ ? "iy" : "eh"); break;
                case 'i': out.emplace_back(long_ ? "ay" : final_ ? "iy" : "ih"); break;
                case 'o': out.emplace_back(long_ || final_ ? "ow" : "aa"); break;
                default: out.emplace_back(long_ ? "uw" : "ah"); break;
            }
            continue;
        }
        switch (c) {
            case 'y':
                if (i == 0) out.emplace_back("y");
                else out.emplace_back(i == n - 1 ? (n <= 3 ? "ay" : "iy") : "ih");
                break;
            case 'c': out.emplace_back(d == 'e' || d == 'i' || d == 'y' ? "s" : "k"); break;
            case 'g': out.emplace_back(d == 'e' || d == 'i' || d == 'y' ? "jh" : "g"); break;
            case 'h': out.emplace_back("hh"); break;
            case 'j': out.emplace_back("jh"); break;
            case 'x': out.emplace_back("k"); out.emplace_back("s"); break;
            case 'q': out.emplace_back("k"); break;
            case 'b': case 'd': case 'f': case 'k': case 'l': case 'm': case 'n': case 'p': case 'r':
            case 's': case 't': case 'v': case 'w': case 'z':
                out.emplace_back(1, c);
                break;
            default: break;
        }
    }
    return out;
}

std::string prefixed(const std::string& p, Lang lang) {
    if (p == "hh" || p == "SP" || p == "AP") return p;
    return std::string(lang == Lang::Ru ? "ru/" : "en/") + p;
}

std::string lettersOnly(const std::string& word) {
    std::u32string u;
    for (char32_t c : toU32(lower(word)))
        if ((c >= U'а' && c <= U'я') || c == U'ё' || (c >= 'a' && c <= 'z') || c == '\'') u += c;
    return toUtf8(u);
}

bool cyrillic(const std::string& w) { return countScripts(w).cyrillic > 0; }

// Consonant letters after the last vowel of a Russian word part ("звёз" 1,
// "день" 1, "сто" 0). 0 for a part in Latin letters: English is left as the
// word list splits it.
size_t codaLetters(const std::string& part) {
    const std::u32string u = toU32(lettersOnly(part));
    size_t n = 0;
    for (char32_t c : u) {
        if (ruVowel(c)) n = 0;
        else if (c >= U'а' && c <= U'я' && c != U'ь' && c != U'ъ') ++n;
        else if (c != U'ь' && c != U'ъ') return 0;
    }
    return n;
}

bool startsWithConsonant(const std::string& part) {
    const std::u32string u = toU32(lettersOnly(part));
    return !u.empty() && !ruVowel(u.front()) && u.front() != U'ь' && u.front() != U'ъ';
}

// Short words said without stress, leaning on the next or the last word:
// prepositions, conjunctions and particles ("над рекой" -> nAd, "где же" -> zhY).
bool ruClitic(const std::string& w) {
    static const std::unordered_set<std::string> c = {"на", "над", "за", "под", "по", "до", "про", "от", "из",
                                                      "без", "об", "со", "во", "ко", "не", "ни", "же", "ли",
                                                      "бы", "но"};
    return c.count(w) > 0;
}

}  // namespace

int russianStress(const std::string& word) {
    const std::u32string u = toU32(lettersOnly(word));
    int vowels = 0, yo = -1;
    for (char32_t c : u)
        if (ruVowel(c)) {
            if (c == U'ё' && yo < 0) yo = vowels;
            ++vowels;
        }
    if (vowels == 0) return -1;
    if (yo >= 0) return yo;
    if (vowels == 1) return 0;
    std::string key = toUtf8(u);
    const auto& list = ruStressList();
    auto it = list.find(key);
    if (it != list.end() && it->second < vowels) return it->second;
    return ruVowel(u.back()) ? vowels - 2 : vowels - 1;
}

bool isSungVowel(const std::string& p) {
    static const char* v[] = {"ru/a", "ru/A", "ru/e", "ru/E", "ru/i", "ru/o", "ru/u", "ru/y", "ru/Y",
                              "en/ah", "en/aa", "en/ax", "en/ae", "en/aw", "en/ay", "en/eh", "en/ih",
                              "en/er", "en/ey", "en/iy", "en/ao", "en/ow", "en/oy", "en/uh", "en/uw"};
    for (const char* s : v)
        if (p == s) return true;
    return false;
}

std::vector<std::string> wordPhonemes(const std::string& word, Lang lang) {
    const std::string w = lettersOnly(word);
    if (w.empty()) return {};
    std::vector<std::string> raw;
    // The script decides how a word is read; the song's language decides
    // nothing more (a Latin name in a Russian song is read the English way).
    Lang as = cyrillic(w) ? Lang::Ru : Lang::En;
    (void)lang;
    if (as == Lang::Ru) {
        const auto& ex = ruExceptions();
        auto it = ex.find(w);
        if (it != ex.end()) raw = it->second;
        else {
            int vowels = 0;
            for (char32_t c : toU32(w)) vowels += ruVowel(c) ? 1 : 0;
            // A word with no vowel (в, с, к) is said with the next one: its
            // voicing follows that word, not the end of a word.
            raw = ruWord(toU32(w), ruClitic(w) ? -2 : russianStress(w), vowels > 0);
        }
    } else {
        std::string key = w;
        key.erase(std::remove(key.begin(), key.end(), '\''), key.end());
        const auto& list = enList();
        auto it = list.find(key);
        if (it != list.end()) {
            std::istringstream in(it->second);
            std::string p;
            while (in >> p) raw.push_back(p);
        } else {
            raw = enRules(key);
        }
    }
    std::vector<std::string> out;
    out.reserve(raw.size());
    for (const auto& p : raw) out.push_back(prefixed(p, as));
    return out;
}

std::vector<SungNote> sungNotes(const std::vector<Note>& notes, const std::vector<size_t>& idx, Lang lang, float bpm,
                                int transpose) {
    std::vector<SungNote> out(idx.size());
    const double beatMs = 60000.0 / std::max(20.0f, bpm);
    // Words: their text and the notes they are sung on.
    struct Word {
        std::string text;
        std::vector<size_t> notes;        // indices into out
        std::vector<std::string> chunks;  // the word's part on each of those notes
    };
    std::vector<Word> ws;
    bool open = false;  // the last word goes on into the next note
    for (size_t k = 0; k < idx.size(); ++k) {
        const Note& n = notes[idx[k]];
        out[k].midi = static_cast<float>(n.midi + transpose);
        out[k].ms = static_cast<float>(n.beats * beatMs);
        std::istringstream in(n.syl.empty() ? n.say : n.syl);
        std::vector<std::string> parts;
        std::string t;
        while (in >> t) parts.push_back(t);
        if (parts.empty()) parts.push_back("");
        for (size_t p = 0; p < parts.size(); ++p) {
            if (p == 0 && open && !ws.empty()) {
                ws.back().text += parts[p];
                ws.back().notes.push_back(k);
                ws.back().chunks.push_back(parts[p]);
            } else {
                ws.push_back({parts[p], {k}, {parts[p]}});
            }
        }
        open = !n.wordEnd;
    }
    // Phonemes of each word onto its notes.
    std::vector<std::vector<std::string>> phs;
    phs.reserve(ws.size());
    for (const Word& w : ws) phs.push_back(wordPhonemes(w.text, lang));
    std::vector<std::string> carry;  // consonants of a vowel-less word, for the next one
    for (size_t wi = 0; wi < ws.size(); ++wi) {
        Word& w = ws[wi];
        std::vector<std::string> ph = phs[wi];
        // Voicing runs on into a short word that leans on its neighbour or
        // one sung on the same note ("над домом", "вот же"); between words
        // on notes of their own each keeps its own ending ("фонарик | голубой").
        const bool joined = wi + 1 < ws.size() &&
                            (ruClitic(lettersOnly(w.text)) || ruClitic(lettersOnly(ws[wi + 1].text)) ||
                             ws[wi + 1].notes.front() == w.notes.back());
        if (joined && !ph.empty() && !phs[wi + 1].empty()) {
            std::string& last = ph.back();
            const std::string& next = phs[wi + 1].front();
            if (last.rfind("ru/", 0) == 0 && next.rfind("ru/", 0) == 0 && voicesBefore(next.substr(3)) &&
                !voiced(last.substr(3)).empty())
                last = "ru/" + voiced(last.substr(3));
        }
        if (!carry.empty()) {
            // Voicing of a preposition follows the word it goes with ("с днём" -> z).
            if (!ph.empty()) {
                const std::string first = ph.front().substr(ph.front().find('/') + 1);
                std::string& last = carry.back();
                const std::string bare = last.substr(last.find('/') + 1);
                if (voicesBefore(first) && !voiced(bare).empty()) last = "ru/" + voiced(bare);
                else if (voicelessObstruent(first) && !devoiced(bare).empty()) last = "ru/" + devoiced(bare);
            }
            ph.insert(ph.begin(), carry.begin(), carry.end());
            carry.clear();
        }
        size_t vowels = 0;
        for (const auto& p : ph) vowels += isSungVowel(p) ? 1 : 0;
        if (vowels == 0) {
            if (wi + 1 < ws.size()) {
                carry = ph;
            } else {
                for (const auto& p : ph) out[w.notes.back()].phonemes.push_back(p);
            }
            continue;
        }
        // Each vowel starts the next of the word's notes; consonants before it
        // go with it. Extra vowels stay on the last note; notes with no vowel
        // left carry the one before on (no phonemes of their own).
        size_t v = 0;
        size_t lastVowelNote = 0;
        std::vector<std::string> pending;
        for (size_t i = 0; i < ph.size(); ++i) {
            if (!isSungVowel(ph[i])) {
                pending.push_back(ph[i]);
                continue;
            }
            const size_t slot = std::min(v, w.notes.size() - 1);
            // A Russian song splits words where they are sung ("звёз-да",
            // "рож-де-нья"): consonants the song writes at the end of a
            // note's part end that note, but the next note keeps at least
            // one when its part starts with a consonant.
            if (slot > 0 && slot == v && !pending.empty()) {
                const size_t coda = codaLetters(w.chunks[slot - 1]);
                const size_t keep = startsWithConsonant(w.chunks[slot]) ? 1 : 0;
                const size_t move = pending.size() > keep ? std::min(coda, pending.size() - keep) : 0;
                if (move > 0) {
                    auto& prev = out[w.notes[slot - 1]].phonemes;
                    prev.insert(prev.end(), pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(move));
                    pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(move));
                }
            }
            auto& dst = out[w.notes[slot]].phonemes;
            dst.insert(dst.end(), pending.begin(), pending.end());
            pending.clear();
            dst.push_back(ph[i]);
            lastVowelNote = slot;
            ++v;
        }
        // What follows the last vowel ends it (a held vowel: at the end of the
        // notes that carry it on, which the synthesizer joins to it).
        auto& tail = out[w.notes[lastVowelNote]].phonemes;
        tail.insert(tail.end(), pending.begin(), pending.end());
    }
    return out;
}

}  // namespace toy::brain
