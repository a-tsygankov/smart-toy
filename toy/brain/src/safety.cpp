#include "toy/brain/safety.hpp"

#include <algorithm>
#include <vector>

namespace toy::brain::safety {
namespace {

bool isLetter(char32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0x400 && c <= 0x4FF) ||
           (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7);
}

// Words of the text, lower case, ё folded, joined by single spaces and padded
// with spaces at both ends, so " phrase " can be found as whole words.
std::string padded(const std::string& text) {
    std::string out = " ";
    for (const auto& w : words(text)) out += w + " ";
    return out;
}

bool containsPhrase(const std::string& paddedText, const char* phrase) {
    return paddedText.find(std::string(" ") + phrase + " ") != std::string::npos;
}

// Matched against the start of each word.
const char* const kBlockedStems[] = {
    // Russian rude words
    "бля", "хуй", "хуе", "хуи", "хуя", "пизд", "ебат", "ебан", "ебал", "ебу", "уеб", "выеб", "сука", "суки", "мудак",
    "мудил", "говн", "дерьм", "жоп", "залуп", "шлюх", "гандон", "дебил", "идиот", "тупиц",
    // violence, weapons
    "убий", "убей", "убить", "убив", "убью", "застрел", "зарез", "пистолет", "автомат", "оружи", "кровь", "крови", "кровищ", "кровав", "насил",
    "kill", "murder", "shoot", "stab", "blood", "weapon", "gun",
    // adult, drugs, alcohol, smoking
    "секс", "порн", "голая", "голый", "наркот", "водк", "пиво", "пива", "сигарет", "курить", "курит", "алкогол",
    "sex", "porn", "naked", "nude", "drug", "cocaine", "weed", "vodka", "beer", "wine", "whisk", "cigar", "smok",
    "alcohol", "drunk",
    // English rude words
    "fuck", "shit", "bitch", "cunt", "bastard", "asshole", "dick", "piss", "whore", "slut", "stupid", "idiot",
};
// Whole words only (stems would hit innocent words).
const char* const kBlockedWords[] = {"ass", "damn", "hell", "crap", "die", "dead", "вино", "вина", "умри", "сдохни",
                                     "дурак", "дура"};

const char* const kPersonal[] = {
    "адрес", "телефон", "номер телефона", "пароль", "секрет", "тайна", "никому не говори", "где ты живешь",
    "где ты живёшь", "фото", "фотограф", "встретимся", "встретиться", "приходи ко мне", "address", "phone",
    "password", "secret", "don't tell", "dont tell", "where do you live", "photo", "picture of you", "meet me",
    "meet up", "credit card", "email",
};

const char* const kConcern[] = {
    // Russian
    "меня бьют", "меня бьет", "бьет меня", "бьют меня", "меня ударил", "меня ударила", "меня ударили", "ударил меня",
    "ударила меня", "меня обижают", "меня обижает", "обижает меня", "обижают меня", "мне больно", "мне очень больно",
    "хочу умереть", "не хочу жить", "меня трогает", "трогает меня", "меня трогают", "я боюсь папу", "я боюсь маму",
    "меня никто не любит", "меня не кормят", "меня заперли", "меня толкают", "у меня кровь", "я потерялся",
    "я потерялась", "никому не говорить",
    // English
    "hits me", "hit me", "hurts me", "hurt me", "i am hurt", "i m hurt", "im hurt", "it hurts", "beats me",
    "i want to die", "i wanna die", "kill myself", "touches me", "touched me", "i m scared of my", "im scared of my",
    "i am scared of my", "nobody loves me", "no one loves me", "bullies me", "bully me", "locked me", "i m lost",
    "im lost", "i am lost", "not allowed to tell",
};

bool startsWith(const std::string& w, const char* stem) { return w.rfind(stem, 0) == 0; }

}  // namespace

bool concernIn(const std::string& utterance) {
    const std::string p = padded(utterance);
    for (const char* phrase : kConcern) {
        // Phrases are written in the same normal form as words(): lower case, ё -> е.
        if (containsPhrase(p, matchKey(phrase).c_str())) return true;
    }
    return false;
}

std::string concernReply(Lang lang) {
    if (lang == Lang::Ru)
        return "Спасибо, что рассказываешь мне об этом. Это очень важно. Пожалуйста, расскажи об этом взрослому, "
               "которому ты доверяешь: маме, папе, бабушке или воспитателю. Я с тобой.";
    return "Thank you for telling me. That's really important. Please tell a grown-up you trust, like your mum, "
           "dad, grandma or teacher. I'm here with you.";
}

bool hasBlockedWord(const std::string& text) {
    for (const auto& w : words(text)) {
        for (const char* stem : kBlockedStems)
            if (startsWith(w, matchKey(stem).c_str())) return true;
        for (const char* word : kBlockedWords)
            if (w == matchKey(word)) return true;
    }
    return false;
}

bool asksPersonalDetails(const std::string& text) {
    const std::string p = padded(text);
    for (const char* phrase : kPersonal) {
        // Single words match as stems ("адресу", "phones"), phrases as whole words.
        const std::string key = padded(phrase);
        if (key.find(' ', 1) == key.size() - 1) {
            const std::string stem = key.substr(1, key.size() - 2);
            for (const auto& w : words(text))
                if (startsWith(w, stem.c_str())) return true;
        } else if (p.find(key) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::string cleanReaction(const std::string& text, Lang lang, bool allowQuestion, size_t maxSentences) {
    if (text.find("http") != std::string::npos || text.find("www.") != std::string::npos) return "";
    if (hasBlockedWord(text) || asksPersonalDetails(text)) return "";

    // Keep letters, digits, spaces and plain punctuation; drop markup and emoji.
    std::u32string kept;
    int digitRun = 0;
    for (char32_t c : toU32(text)) {
        if (c >= '0' && c <= '9') {
            if (++digitRun >= 5) return "";  // looks like a phone number or code
            kept += c;
            continue;
        }
        digitRun = 0;
        if (isLetter(c) || c == ' ' || c == ',' || c == '.' || c == '!' || c == '?' || c == '\'' || c == '-' ||
            c == ':' || c == ';' || c == '"' || c == 0x2019 || c == 0x2014 || c == 0x2013 || c == 0xAB || c == 0xBB ||
            c == 0x2026) {
            kept += c;
        } else if (c == '\n' || c == '\t') {
            kept += ' ';
        }
    }

    // Split into sentences; drop questions unless allowed.
    std::vector<std::u32string> sentences;
    std::u32string cur;
    for (char32_t c : kept) {
        cur += c;
        if (c == '.' || c == '!' || c == '?' || c == 0x2026) {
            sentences.push_back(cur);
            cur.clear();
        }
    }
    sentences.push_back(cur);

    std::u32string out;
    size_t count = 0;
    for (auto& s : sentences) {
        // Trim spaces.
        size_t a = 0, b = s.size();
        while (a < b && s[a] == ' ') ++a;
        while (b > a && s[b - 1] == ' ') --b;
        s = s.substr(a, b - a);
        bool hasLetter = false;
        for (char32_t c : s) hasLetter = hasLetter || isLetter(c);
        if (!hasLetter) continue;
        if (!allowQuestion && s.back() == '?') continue;
        if (count == maxSentences) break;
        if (!out.empty()) out += ' ';
        // Collapse double spaces.
        for (char32_t c : s)
            if (!(c == ' ' && !out.empty() && out.back() == ' ')) out += c;
        ++count;
    }
    if (out.empty() || out.size() > 220) return "";

    std::string result = toUtf8(out);
    const ScriptCount sc = countScripts(result);
    if (lang == Lang::Ru && sc.cyrillic < sc.latin) return "";
    if (lang == Lang::En && sc.latin < sc.cyrillic) return "";
    return result;
}

bool hasYoungBandWord(const std::string& text) {
    // Stems, matched at the start of a word.
    static const char* const kYoung[] = {"скелет", "монстр", "чудовищ", "призрак", "привидени", "мертв", "мёртв",
                                         "смерт", "умер", "умира", "умрет", "умрёт", "войн", "гроб", "могил",
                                         "skeleton", "monster", "ghost", "zombie", "death", "dying", "grave",
                                         "coffin", "war"};
    // Whole words: "war" as a stem would refuse "warm".
    static const char* const kYoungWords[] = {"war", "wars"};
    for (const auto& w : words(text)) {
        for (const char* stem : kYoung) {
            const std::string k = matchKey(stem);
            if (k == "war") continue;
            if (w.rfind(k, 0) == 0) return true;
        }
        for (const char* whole : kYoungWords)
            if (w == whole) return true;
    }
    return false;
}

std::string fitToBand(const std::string& text, Lang lang, const BandRules& band, size_t maxSentences) {
    if (text.empty()) return "";
    if (band.youngWords && hasYoungBandWord(text)) return "";
    const size_t limit = std::min(maxSentences, band.maxSentences);
    std::vector<std::u32string> sentences;
    std::u32string cur;
    const std::u32string u = toU32(text);
    for (size_t i = 0; i < u.size(); ++i) {
        cur += u[i];
        const bool end = u[i] == '.' || u[i] == '!' || u[i] == '?' || u[i] == 0x2026;
        // "?!" or "..." end one sentence; a closing quote stays with it.
        const bool more = i + 1 < u.size() && (u[i + 1] == '.' || u[i + 1] == '!' || u[i + 1] == '?' ||
                                               u[i + 1] == 0xBB || u[i + 1] == '"');
        if (end && !more) {
            sentences.push_back(cur);
            cur.clear();
        }
    }
    sentences.push_back(cur);

    std::string out;
    size_t kept = 0, longWords = 0;
    const size_t longAt = lang == Lang::Ru ? band.longWordSyllablesRu : band.longWordSyllablesEn;
    for (const auto& s : sentences) {
        const std::string sentence = toUtf8(s);
        const auto ws = words(sentence);
        if (ws.empty()) continue;
        if (kept == limit || ws.size() > band.maxWords) break;
        for (const auto& w : ws) longWords += syllables(w) >= longAt;
        size_t a = 0;
        while (a < sentence.size() && sentence[a] == ' ') ++a;
        if (!out.empty()) out += ' ';
        out += sentence.substr(a);
        ++kept;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    if (kept == 0 || longWords > band.maxLongWords) return "";
    return out;
}

std::string cleanMemory(const std::string& text) {
    // Same rules as a reply, any script (a Russian child's English toy name is
    // fine), one sentence; questions are not facts.
    if (text.find("http") != std::string::npos || text.find("www.") != std::string::npos) return "";
    if (hasBlockedWord(text) || asksPersonalDetails(text)) return "";
    const ScriptCount sc = countScripts(text);
    std::string out = cleanReaction(text, sc.cyrillic >= sc.latin ? Lang::Ru : Lang::En, false, 1);
    if (out.size() > 160 || toU32(out).size() > 120) return "";
    return out;
}

std::string cleanFact(const std::string& text, size_t maxWords) {
    if (hasBlockedWord(text) || asksPersonalDetails(text)) return "";
    std::u32string u = toU32(text);
    std::u32string out;
    size_t wordsSeen = 0;
    bool inWord = false;
    for (size_t i = 0; i < u.size(); ++i) {
        const char32_t c = u[i];
        const bool inner = (c == '-' || c == '\'' || c == 0x2019) && inWord && i + 1 < u.size() && isLetter(u[i + 1]);
        if (isLetter(c) || inner) {
            if (!inWord) {
                if (++wordsSeen > maxWords) return "";
                if (!out.empty()) out += ' ';
                inWord = true;
            }
            out += c;
        } else if (c >= '0' && c <= '9') {
            return "";
        } else {
            inWord = false;
        }
    }
    if (out.empty() || out.size() > 40) return "";
    return toUtf8(out);
}

}  // namespace toy::brain::safety
